#include "check.h"
#include "platform/clock.h"
#include "session/connector_thread.h"

#include <pthread.h> // On Windows, nanosleep comes with it.
#include <time.h>

static const CodeRules RULES = {.ttl_seconds = 60, .max_attempts = 3};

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
