#include "check.h"
#include "platform/net.h"

#include <string.h>
#include <time.h>
#ifdef __linux__
#include <fcntl.h>
#endif

#define WAIT_MS         2000
// Windows tries a refused connection several times before it gives up.
#define REFUSED_WAIT_MS 5000

// Waits until the socket has something to read.
static bool wait_read(NetSocket socket, int timeout_ms)
{
    NetWaitItem item = {.socket = socket, .want_read = true};
    return net_wait(&item, 1, timeout_ms) && item.can_read;
}

// Waits until the socket can send, or until connecting is over.
static bool wait_write(NetSocket socket, int timeout_ms)
{
    NetWaitItem item = {.socket = socket, .want_write = true};
    return net_wait(&item, 1, timeout_ms) && item.can_write;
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

static void test_ip_text(void)
{
    uint32_t ip;
    CHECK(net_ip_from_text("192.168.1.20", &ip) && ip == 0xC0A80114);
    CHECK(strcmp(net_ip_to_hidden_text(ip).text, "192.168.•••.•••") == 0);
    CHECK(strcmp(net_ip_to_hidden_text(NET_IP_BROADCAST).text, "255.255.•••.•••") == 0);
    CHECK(!net_ip_from_text("", &ip));
    CHECK(!net_ip_from_text("192.168.1", &ip));
    CHECK(!net_ip_from_text("192.168.1.256", &ip));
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

// Two connected sockets on this device.
typedef struct {
    NetSocket listener;
    NetSocket a;
    NetSocket b;
} TcpPair;

static TcpPair connect_pair(void)
{
    TcpPair pair;
    NetAddress from;
    CHECK(net_tcp_listen(0, &pair.listener));
    CHECK(net_tcp_accept(pair.listener, &pair.b, &from) == NET_AGAIN);

    CHECK(net_tcp_connect(loopback_address(pair.listener), &pair.a));
    CHECK(wait_write(pair.a, WAIT_MS));
    CHECK(net_tcp_connect_result(pair.a) == NET_OK);
    CHECK(wait_read(pair.listener, WAIT_MS));
    CHECK(net_tcp_accept(pair.listener, &pair.b, &from) == NET_OK);
    CHECK(from.ip == NET_IP_LOOPBACK);
    return pair;
}

// More data than the system buffers hold, so it needs several sends and receives.
static void test_tcp_arrives(void)
{
    enum { SIZE = 16 * 1024 * 1024 };
    unsigned char *sent = malloc(SIZE);
    unsigned char *received = calloc(1, SIZE);
    CHECK(sent != NULL && received != NULL);
    for (size_t i = 0; i < SIZE; i++) {
        sent[i] = (unsigned char)(i * 31 >> 3);
    }

    TcpPair pair = connect_pair();
    NetOutput output = {.data = sent, .size = SIZE};
    NetInput input = {.data = received, .size = SIZE};
    CHECK(net_tcp_receive(pair.b, &input) == NET_AGAIN);
    while (input.received < input.size) {
        NetResult result = net_tcp_send(pair.a, &output);
        CHECK(result == NET_OK || result == NET_AGAIN);
        CHECK(wait_read(pair.b, WAIT_MS));
        CHECK(net_tcp_receive(pair.b, &input) == NET_OK);
    }
    CHECK(output.sent == output.size);
    CHECK(memcmp(sent, received, SIZE) == 0);

    // A full input is not a closed link.
    CHECK(net_tcp_receive(pair.b, &input) == NET_OK);

    net_close(pair.a);
    net_close(pair.b);
    net_close(pair.listener);
    free(sent);
    free(received);
}

// Both receiving and sending must report a closed link, not end the program.
static void test_tcp_closed(void)
{
    TcpPair pair = connect_pair();
    net_close(pair.a);

    char byte;
    NetInput input = {.data = &byte, .size = 1};
    CHECK(wait_read(pair.b, WAIT_MS));
    CHECK(net_tcp_receive(pair.b, &input) == NET_CLOSED);

    NetResult result = NET_OK;
    for (int i = 0; i < 100 && result == NET_OK; i++) {
        NetOutput output = {.data = "x", .size = 1};
        result = net_tcp_send(pair.b, &output);
        wait_read(pair.b, 10);
    }
    CHECK(result == NET_CLOSED);
    net_close(pair.b);
    net_close(pair.listener);
}

static void test_tcp_ports(void)
{
    NetSocket listener, other;
    CHECK(net_tcp_listen(0, &listener));
    NetAddress address = loopback_address(listener);
    CHECK(!net_tcp_listen(address.port, &other));

    // Nobody listens there any more.
    net_close(listener);
    CHECK(net_tcp_connect(address, &other));
    // Asking too early must not give NET_OK. Windows needs about two seconds to give up.
    NetResult result = NET_AGAIN;
    for (int i = 0; i < REFUSED_WAIT_MS && result == NET_AGAIN; i++) {
        result = net_tcp_connect_result(other);
        nanosleep(&(struct timespec){.tv_nsec = 1000000}, NULL);
    }
    CHECK(result == NET_ERROR);
    net_close(other);
}

#ifdef __linux__
static bool stays_here(NetSocket socket)
{
    return (fcntl((int)socket.handle, F_GETFD) & FD_CLOEXEC) != 0;
}

// A browser that we start must not get our sockets, because it would hold our port.
static void test_not_inherited(void)
{
    NetSocket udp;
    CHECK(net_udp_open(0, &udp) && stays_here(udp));
    net_close(udp);
    TcpPair pair = connect_pair();
    CHECK(stays_here(pair.listener) && stays_here(pair.a) && stays_here(pair.b));
    net_close(pair.a);
    net_close(pair.b);
    net_close(pair.listener);
}
#endif

int main(void)
{
    CHECK(net_start());
    test_ip_text();
    test_udp_arrives();
    test_udp_nobody_there();
    test_tcp_arrives();
    test_tcp_closed();
    test_tcp_ports();
#ifdef __linux__
    test_not_inherited();
#endif
    net_stop();
    return 0;
}
