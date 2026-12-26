#include "platform/clock.h"
#include "session/keep_alive.h"
#include "tcp_pair.h"

#include <pthread.h> // On Windows, nanosleep comes with it.
#include <time.h>

#define WORK_MS 400L

static Connection open_connection(NetSocket socket, CpaceRole role)
{
    Pairing pairing = {.state = PAIRING_APPROVED, .role = role};
    channel_open(&pairing.channel, socket);
    Connection connection;
    CHECK(connection_open(&connection, &pairing, clock_now_ms()));
    return connection;
}

static void work(void)
{
    nanosleep(&(struct timespec){.tv_nsec = WORK_MS * 1000000}, NULL);
}

int main(void)
{
    CHECK(net_start());
    TcpPair pair = tcp_pair();
    Connection a = open_connection(pair.a, CPACE_REQUESTER);
    Connection b = open_connection(pair.b, CPACE_RESPONDER);
    ChannelMessage message;

    // Without a helper, nothing happens.
    int64_t heard_ms = a.last_heard_ms;
    keep_alive_begin(&a);
    keep_alive_end(&a);
    CHECK(a.last_heard_ms == heard_ms);

    // The helper leaves the connection alone until work with files begins.
    a.keep_alive = keep_alive_start();
    CHECK(a.keep_alive != NULL);
    a.next_alive_ms = 0;
    work();
    CHECK(a.sending.count == 0);

    // During the work, the sign of life goes out once. The other device was not silent.
    keep_alive_begin(&a);
    work();
    keep_alive_end(&a);
    CHECK(a.sending.count == 1);
    CHECK(a.last_heard_ms >= heard_ms + WORK_MS - 1 && a.last_heard_ms <= clock_now_ms());
    wait_ready(b.channel.socket, false);
    CHECK(connection_receive(&b, &message, clock_now_ms()) == NET_AGAIN && b.receiving.count == 1);

    // After it, the helper stops again.
    a.next_alive_ms = 0;
    work();
    CHECK(a.sending.count == 1);

    keep_alive_stop(a.keep_alive);
    keep_alive_stop(NULL);
    connection_close(&a);
    connection_close(&b);
    net_stop();
    return 0;
}
