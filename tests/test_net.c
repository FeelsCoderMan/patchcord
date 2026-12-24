#include "check.h"
#include "platform/net.h"

#include <string.h>

#define WAIT_MS 2000

// Waits until the socket has something to read.
static bool wait_read(NetSocket socket, int timeout_ms)
{
    NetWaitItem item = {.socket = socket, .want_read = true};
    return net_wait(&item, 1, timeout_ms) && item.can_read;
}

// The address that reaches this socket from the same device, for example 127.0.0.1:40000.
static NetAddress loopback_address(NetSocket socket)
{
    NetAddress address;
    CHECK(net_local_address(socket, &address));
    CHECK(address.port != 0);
    address.ip = NET_IP_LOOPBACK;
    return address;
}

// Sends size bytes, all with the value 'x', from one socket to the other.
static void send_datagram(NetSocket from, NetAddress to, size_t size)
{
    NetDatagram datagram = {.address = to, .size = size};
    memset(datagram.data, 'x', sizeof datagram.data);
    CHECK(net_udp_send(from, &datagram) == NET_OK);
}

static void test_udp_arrives(void)
{
    NetSocket a, b;
    CHECK(net_udp_open(0, &a));
    CHECK(net_udp_open(0, &b));

    NetDatagram received;
    CHECK(net_udp_receive(b, &received) == NET_AGAIN);
    CHECK(!wait_read(b, 10));

    static const size_t sizes[] = {5, 0, NET_DATAGRAM_SIZE};
    for (size_t i = 0; i < sizeof sizes / sizeof sizes[0]; i++) {
        send_datagram(a, loopback_address(b), sizes[i]);
        CHECK(wait_read(b, WAIT_MS));
        CHECK(net_udp_receive(b, &received) == NET_OK);
        CHECK(received.size == sizes[i]);
        CHECK(received.size == 0 || received.data[received.size - 1] == 'x');
        CHECK(received.address.ip == NET_IP_LOOPBACK);
        CHECK(received.address.port == loopback_address(a).port);
    }

    received.size = NET_DATAGRAM_SIZE + 1;
    CHECK(net_udp_send(a, &received) == NET_ERROR);
    net_close(a);
    net_close(b);
}

// Sending to a closed port must not break the socket.
static void test_udp_nobody_there(void)
{
    NetSocket a, b;
    CHECK(net_udp_open(0, &a));
    CHECK(net_udp_open(0, &b));
    NetAddress gone = loopback_address(b);
    net_close(b);

    NetDatagram received;
    send_datagram(a, gone, 1);
    wait_read(a, 50);
    CHECK(net_udp_receive(a, &received) == NET_AGAIN);
    net_close(a);
}

int main(void)
{
    CHECK(net_start());
    test_udp_arrives();
    test_udp_nobody_there();
    net_stop();
    return 0;
}
