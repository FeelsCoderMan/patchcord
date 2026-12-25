// Two connected sockets on this device, for tests.
#pragma once

#include "check.h"
#include "platform/net.h"

typedef struct {
    NetSocket a;
    NetSocket b;
} TcpPair;

// Waits until a socket can be read, or written if for_write is set.
static inline void wait_ready(NetSocket socket, bool for_write)
{
    NetWaitItem item = {.socket = socket, .want_read = !for_write, .want_write = for_write};
    CHECK(net_wait(&item, 1, 5000));
}

static inline TcpPair tcp_pair(void)
{
    TcpPair pair;
    NetSocket listener;
    NetAddress address;
    CHECK(net_tcp_listen(0, &listener));
    CHECK(net_local_address(listener, &address));
    address.ip = NET_IP_LOOPBACK;
    CHECK(net_tcp_connect(address, &pair.a));
    wait_ready(pair.a, true);
    CHECK(net_tcp_connect_result(pair.a) == NET_OK);
    wait_ready(listener, false);
    CHECK(net_tcp_accept(listener, &pair.b, &address) == NET_OK);
    net_close(listener);
    return pair;
}
