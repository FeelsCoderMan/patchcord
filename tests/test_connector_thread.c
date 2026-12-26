#include "check.h"
#include "platform/clock.h"
#include "session/connector_thread.h"

#include <pthread.h> // On Windows, nanosleep comes with it.
#include <time.h>

static const CodeRules RULES = {.ttl_seconds = 60, .max_attempts = 3};

// More than any queue holds.
#define LISTS 40

// Starts a thread and fills in the address where the other device finds it.
static ConnectorThread *start(Device *self)
{
    NetSocket listener;
    CHECK(net_tcp_listen(0, &listener));
    CHECK(net_local_address(listener, &self->address));
    self->address.ip = NET_IP_LOOPBACK;
    ConnectorThread *thread = connector_thread_start(listener, self, &RULES);
    CHECK(thread != NULL);
    return thread;
}

// Takes the next change and checks that it is this state, so no change may be missing.
static ConnectorStatus next(ConnectorThread *thread, ConnectorState expected)
{
    ConnectorStatus status;
    int64_t end = clock_now_ms() + 10000;
    while (!connector_thread_next(thread, &status)) {
        CHECK(clock_now_ms() < end);
        nanosleep(&(struct timespec){.tv_nsec = 1000000}, NULL);
    }
    CHECK(status.state == expected);
    return status;
}

// Waits until the files in one direction have this state, and skips the ones before it.
static FileStatus next_files(ConnectorThread *thread, bool sending, FileRequestState expected)
{
    FileStatus files = {0};
    int64_t end = clock_now_ms() + 10000;
    while (files.state != expected) {
        CHECK(clock_now_ms() < end);
        ConnectorStatus status;
        if (connector_thread_next(thread, &status)) {
            CHECK(status.state == CONNECTOR_CONNECTED);
            files = sending ? status.sending : status.receiving;
        } else {
            nanosleep(&(struct timespec){.tv_nsec = 1000000}, NULL);
        }
    }
    return files;
}

// Shares a screen until some pictures arrived. Leaves the stream running.
static void check_stream(ConnectorThread *from, ConnectorThread *to)
{
    VideoFormat format = stream_quality_format(STREAM_QUALITY_720P);
    CHECK(connector_thread_set_quality(from, STREAM_QUALITY_720P));
    CHECK(connector_thread_share(from, &(ScreenSource){0}));
    StreamStatus sharing = {0};
    StreamStatus viewing = {0};
    bool typed = false;
    int64_t end = clock_now_ms() + 10000;
    for (int pictures = 0; pictures < 5;) {
        CHECK(clock_now_ms() < end);
        ConnectorStatus status;
        VideoPicture picture;
        sharing = connector_thread_next(from, &status) ? status.sharing : sharing;
        viewing = connector_thread_next(to, &status) ? status.viewing : viewing;
        if (!typed && viewing.state == STREAM_REQUEST_ASKING &&
            sharing.state == STREAM_REQUEST_SHOWING_CODE) {
            typed = connector_thread_try_stream_code(to, sharing.code.digits);
        }
        if (connector_thread_next_picture(to, &picture)) {
            CHECK(typed && picture.width == format.width && picture.height == format.height);
            video_picture_free(&picture);
            pictures++;
        }
        nanosleep(&(struct timespec){.tv_nsec = 1000000}, NULL);
    }
    CHECK(sharing.state == STREAM_REQUEST_APPROVED && viewing.state == STREAM_REQUEST_APPROVED);
}

static void test_connect_and_stop(void)
{
    Device laptop = {.id = 1, .name = "laptop"};
    Device desktop = {.id = 2, .name = "desktop"};
    ConnectorThread *requester = start(&laptop);
    ConnectorThread *responder = start(&desktop);

    CHECK(connector_thread_request(requester, &desktop));
    next(requester, CONNECTOR_REACHING);
    Code code = next(requester, CONNECTOR_SHOWING_CODE).code;
    next(responder, CONNECTOR_ASKING);
    CHECK(!connector_thread_try_code(responder, "12345"));
    CHECK(!connector_thread_try_code(responder, "1234567"));
    CHECK(connector_thread_try_code(responder, code.digits));
    next(responder, CONNECTOR_CHECKING);
    next(responder, CONNECTOR_CONNECTED);
    next(requester, CONNECTOR_CONNECTED);

    // One device wants to send files. The list comes before the status that asks for the code.
    FileBatch files = {0};
    FileBatch shown = {0};
    CHECK(file_batch_add(&files, &(FileEntry){.name = "a.txt", .size = 5}));
    CHECK(connector_thread_send_files(requester, &files) && files.count == 0);
    CHECK(next_files(responder, false, FILE_REQUEST_ASKING).total_size == 5);
    CHECK(connector_thread_next_list(responder, &shown) && shown.count == 1);
    code = next_files(requester, true, FILE_REQUEST_SHOWING_CODE).code;
    FileBatchDigest seen = file_batch_digest(&shown);
    CHECK(connector_thread_try_file_code(responder, code.digits, &seen, &(Path){"."}));
    // There is no such file, so it fails and nothing is saved.
    CHECK(next_files(responder, false, FILE_REQUEST_DONE).failed == 1);
    CHECK(next_files(requester, true, FILE_REQUEST_DONE).failed == 1);
    file_batch_clear(&shown);

    // While nobody takes the lists, for example in the viewer, every status still arrives.
    for (uint64_t size = 1; size <= LISTS; size++) {
        CHECK(file_batch_add(&files, &(FileEntry){.name = "c.txt", .size = size}));
        CHECK(connector_thread_send_files(requester, &files));
        CHECK(next_files(responder, false, FILE_REQUEST_ASKING).total_size == size);
        CHECK(connector_thread_end_receiving(responder));
        next_files(requester, true, FILE_REQUEST_REJECTED);
    }
    while (connector_thread_next_list(responder, &files)) {
        file_batch_clear(&shown);
        shown = files;
    }
    CHECK(file_batch_total(&shown) == LISTS); // The newest one is not left out.
    file_batch_clear(&shown);
    files = (FileBatch){0};

    // In the other direction, rejected. Nobody takes this list, so stopping must free it.
    CHECK(file_batch_add(&files, &(FileEntry){.name = "b.txt", .size = 7}));
    CHECK(connector_thread_send_files(responder, &files));
    next_files(requester, false, FILE_REQUEST_ASKING);
    CHECK(connector_thread_end_receiving(requester));
    next_files(responder, true, FILE_REQUEST_REJECTED);

    check_stream(requester, responder);

    // Stopping one tells the other.
    connector_thread_stop(requester);
    next(responder, CONNECTOR_ENDED);

    requester = start(&laptop);
    CHECK(connector_thread_request(requester, &desktop));
    next(requester, CONNECTOR_REACHING);
    next(requester, CONNECTOR_SHOWING_CODE);
    CHECK(next(responder, CONNECTOR_ASKING).other.id == laptop.id);
    CHECK(connector_thread_end(responder));
    next(responder, CONNECTOR_IDLE);
    next(requester, CONNECTOR_REJECTED);
    connector_thread_stop(requester);
    connector_thread_stop(responder);
}

int main(void)
{
    CHECK(net_start());
    test_connect_and_stop();
    connector_thread_stop(NULL);
    net_stop();
    return 0;
}
