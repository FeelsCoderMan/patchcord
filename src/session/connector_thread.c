#include "connector_thread.h"

#include "platform/queue.h"

#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

// How long the thread sleeps at most before it looks at new commands or stops.
#define WAIT_MS      50
#define QUEUE_MAX    16
// Few, because each one is big and only the newest matters.
#define LISTS_MAX    2
#define PICTURES_MAX 2

typedef enum {
    REQUEST,
    TRY_CODE,
    END,
    SEND_FILES,
    TRY_FILE_CODE,
    END_SENDING,
    END_RECEIVING,
    SET_QUALITY,
    SHARE,
    TRY_STREAM_CODE,
    END_SHARING,
    END_VIEWING,
} CommandKind;

typedef struct {
    CommandKind kind;
    Device to;                    // Only for REQUEST.
    char digits[CODE_LENGTH + 1]; // Only for the three TRY commands.
    FileBatch files;              // Only for SEND_FILES, which owns the list.
    FileBatchDigest seen;         // Only for TRY_FILE_CODE, like the folder.
    Path folder;
    StreamQuality quality; // Only for SET_QUALITY.
    ScreenSource screen;   // Only for SHARE, which owns it.
} Command;

struct ConnectorThread {
    pthread_t thread;
    atomic_bool stopping;
    MessageQueue *commands; // Command, from the UI to the thread.
    MessageQueue *statuses; // ConnectorStatus, from the thread to the UI.
    MessageQueue *lists;    // FileBatch, from the thread to the UI, which then owns it.
    MessageQueue *pictures; // VideoPicture, from the thread to the UI, which then owns it.
    Connector connector;    // Only the thread uses it.
};

static void take_commands(ConnectorThread *thread)
{
    Command command;
    while (queue_try_pop(thread->commands, &command)) {
        switch (command.kind) {
        case REQUEST:
            connector_request(&thread->connector, &command.to);
            break;
        case TRY_CODE:
            connector_try_code(&thread->connector, command.digits);
            break;
        case END:
            connector_end(&thread->connector);
            break;
        case SEND_FILES:
            connector_send_files(&thread->connector, &command.files);
            file_batch_clear(&command.files); // Still full if it was not possible.
            break;
        case TRY_FILE_CODE:
            connector_try_file_code(&thread->connector, command.digits, &command.seen,
                                    &command.folder);
            break;
        case END_SENDING:
            connector_end_sending(&thread->connector);
            break;
        case END_RECEIVING:
            connector_end_receiving(&thread->connector);
            break;
        case SET_QUALITY:
            connector_set_quality(&thread->connector, command.quality);
            break;
        case SHARE:
            connector_share(&thread->connector, &command.screen);
            break;
        case TRY_STREAM_CODE:
            connector_try_stream_code(&thread->connector, command.digits);
            break;
        case END_SHARING:
            connector_end_sharing(&thread->connector);
            break;
        case END_VIEWING:
            connector_end_viewing(&thread->connector);
            break;
        }
    }
}

// Gives the UI its own copy of the list that arrived. False if that must wait.
static bool report_list(ConnectorThread *thread)
{
    Connector *connector = &thread->connector;
    if (connector->list_arrived) {
        FileBatch copy = {0};
        if (!file_batch_copy(&copy, &connector->files.receiving.batch)) {
            file_batch_clear(&copy);
            return false;
        }
        FileBatch old;
        if (queue_push_newest(thread->lists, &copy, &old)) {
            file_batch_clear(&old);
        }
        connector->list_arrived = false;
    }
    return true;
}

// Gives the UI its own copy of the newest picture. This one must not be left out, because the next
// one comes only when the shared screen changes again.
static void report_picture(ConnectorThread *thread)
{
    Connector *connector = &thread->connector;
    if (connector->picture_arrived) {
        VideoPicture copy;
        VideoPicture old;
        if (video_picture_copy(&copy, &connector->picture) &&
            queue_push_newest(thread->pictures, &copy, &old)) {
            video_picture_free(&old);
        }
        connector->picture_arrived = false;
    }
}

// Tells the UI what changed. If the queue is full, the newest status goes in later.
static void report(ConnectorThread *thread)
{
    Connector *connector = &thread->connector;
    if (connector->changed && report_list(thread) &&
        queue_push(thread->statuses, &connector->status)) {
        connector->changed = false;
    }
    report_picture(thread);
}

static void *run(void *argument)
{
    ConnectorThread *thread = argument;
    while (!atomic_load(&thread->stopping)) {
        take_commands(thread);
        report(thread);
        connector_update(&thread->connector, WAIT_MS);
        report(thread);
    }
    connector_close(&thread->connector);
    return NULL;
}

static void free_thread(ConnectorThread *thread)
{
    // What nobody took.
    Command command;
    while (thread->commands != NULL && queue_try_pop(thread->commands, &command)) {
        file_batch_clear(&command.files);
        screen_source_close(&command.screen);
    }
    FileBatch list;
    while (thread->lists != NULL && queue_try_pop(thread->lists, &list)) {
        file_batch_clear(&list);
    }
    VideoPicture picture;
    while (thread->pictures != NULL && queue_try_pop(thread->pictures, &picture)) {
        video_picture_free(&picture);
    }
    queue_destroy(thread->pictures);
    queue_destroy(thread->lists);
    queue_destroy(thread->commands);
    queue_destroy(thread->statuses);
    keep_alive_stop(thread->connector.keep_alive);
    free(thread);
}

ConnectorThread *connector_thread_start(NetSocket listener, const Device *self,
                                        const CodeRules *rules)
{
    ConnectorThread *thread = calloc(1, sizeof *thread);
    if (thread == NULL) {
        return NULL;
    }
    connector_open(&thread->connector, listener, self, rules);
    thread->connector.keep_alive = keep_alive_start();
    thread->commands = queue_create(sizeof(Command), QUEUE_MAX);
    thread->statuses = queue_create(sizeof(ConnectorStatus), QUEUE_MAX);
    thread->lists = queue_create(sizeof(FileBatch), LISTS_MAX);
    thread->pictures = queue_create(sizeof(VideoPicture), PICTURES_MAX);
    if (thread->connector.keep_alive == NULL || thread->commands == NULL ||
        thread->statuses == NULL || thread->lists == NULL || thread->pictures == NULL ||
        pthread_create(&thread->thread, NULL, run, thread) != 0) {
        free_thread(thread);
        return NULL;
    }
    return thread;
}

void connector_thread_stop(ConnectorThread *thread)
{
    if (thread == NULL) {
        return;
    }
    atomic_store(&thread->stopping, true);
    pthread_join(thread->thread, NULL);
    free_thread(thread);
}

bool connector_thread_next(ConnectorThread *thread, ConnectorStatus *out)
{
    return queue_try_pop(thread->statuses, out);
}

bool connector_thread_request(ConnectorThread *thread, const Device *to)
{
    return queue_push(thread->commands, &(Command){.kind = REQUEST, .to = *to});
}

// Adds the digits to a command and sends it. False if they do not have the length of a code.
static bool push_digits(ConnectorThread *thread, Command command, const char *digits)
{
    if (strlen(digits) != CODE_LENGTH) {
        return false;
    }
    memcpy(command.digits, digits, CODE_LENGTH);
    return queue_push(thread->commands, &command);
}

bool connector_thread_end(ConnectorThread *thread)
{
    return queue_push(thread->commands, &(Command){.kind = END});
}

bool connector_thread_try_code(ConnectorThread *thread, const char *digits)
{
    return push_digits(thread, (Command){.kind = TRY_CODE}, digits);
}

bool connector_thread_try_file_code(ConnectorThread *thread, const char *digits,
                                    const FileBatchDigest *seen, const Path *folder)
{
    return push_digits(thread, (Command){.kind = TRY_FILE_CODE, .seen = *seen, .folder = *folder},
                       digits);
}

bool connector_thread_try_stream_code(ConnectorThread *thread, const char *digits)
{
    return push_digits(thread, (Command){.kind = TRY_STREAM_CODE}, digits);
}

bool connector_thread_send_files(ConnectorThread *thread, FileBatch *batch)
{
    if (!queue_push(thread->commands, &(Command){.kind = SEND_FILES, .files = *batch})) {
        return false;
    }
    *batch = (FileBatch){0};
    return true;
}

bool connector_thread_next_list(ConnectorThread *thread, FileBatch *out)
{
    return queue_try_pop(thread->lists, out);
}

bool connector_thread_next_picture(ConnectorThread *thread, VideoPicture *out)
{
    return queue_try_pop(thread->pictures, out);
}

bool connector_thread_set_quality(ConnectorThread *thread, StreamQuality quality)
{
    return queue_push(thread->commands, &(Command){.kind = SET_QUALITY, .quality = quality});
}

bool connector_thread_share(ConnectorThread *thread, ScreenSource *screen)
{
    if (!queue_push(thread->commands, &(Command){.kind = SHARE, .screen = *screen})) {
        return false;
    }
    *screen = (ScreenSource){0};
    return true;
}

bool connector_thread_end_sharing(ConnectorThread *thread)
{
    return queue_push(thread->commands, &(Command){.kind = END_SHARING});
}

bool connector_thread_end_viewing(ConnectorThread *thread)
{
    return queue_push(thread->commands, &(Command){.kind = END_VIEWING});
}

bool connector_thread_end_sending(ConnectorThread *thread)
{
    return queue_push(thread->commands, &(Command){.kind = END_SENDING});
}

bool connector_thread_end_receiving(ConnectorThread *thread)
{
    return queue_push(thread->commands, &(Command){.kind = END_RECEIVING});
}
