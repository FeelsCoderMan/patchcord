#include "connector_thread.h"

#include "platform/queue.h"

#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

// How long the thread sleeps at most before it looks at new commands or stops.
#define WAIT_MS   50
#define QUEUE_MAX 16

typedef enum {
    REQUEST,
    TRY_CODE,
    END,
} CommandKind;

typedef struct {
    CommandKind kind;
    Device to;                    // Only for REQUEST.
    char digits[CODE_LENGTH + 1]; // Only for TRY_CODE.
} Command;

struct ConnectorThread {
    pthread_t thread;
    atomic_bool stopping;
    MessageQueue *commands; // Command, from the UI to the thread.
    MessageQueue *statuses; // ConnectorStatus, from the thread to the UI.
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
        }
    }
}

// Tells the UI what changed. If the queue is full, the newest status goes in later.
static void report(ConnectorThread *thread)
{
    Connector *connector = &thread->connector;
    if (connector->changed && queue_push(thread->statuses, &connector->status)) {
        connector->changed = false;
    }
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
    queue_destroy(thread->commands);
    queue_destroy(thread->statuses);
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
    thread->commands = queue_create(sizeof(Command), QUEUE_MAX);
    thread->statuses = queue_create(sizeof(ConnectorStatus), QUEUE_MAX);
    if (thread->commands == NULL || thread->statuses == NULL ||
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

bool connector_thread_try_code(ConnectorThread *thread, const char *digits)
{
    Command command = {.kind = TRY_CODE};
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
