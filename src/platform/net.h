// IPv4 sockets. No call here waits, except net_wait.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    uintptr_t handle;
} NetSocket;

// Both fields are in host byte order: 127.0.0.1 is 0x7F000001.
typedef struct {
    uint32_t ip;
    uint16_t port;
} NetAddress;

#define NET_IP_LOOPBACK  0x7F000001u
#define NET_IP_BROADCAST 0xFFFFFFFFu

typedef enum {
    NET_OK,
    NET_AGAIN,  // Nothing to do right now. Try again after net_wait.
    NET_CLOSED, // The other device closed or lost the link.
    NET_ERROR,
} NetResult;

// The most bytes that fit in one Ethernet packet after the IP and UDP headers.
#define NET_DATAGRAM_SIZE 1472

// One UDP message.
typedef struct {
    NetAddress address; // Where it goes to, or where it came from.
    size_t size;        // How many bytes of data are used.
    unsigned char data[NET_DATAGRAM_SIZE];
} NetDatagram;

// Bytes to send over TCP. Set sent to 0; each net_tcp_send continues from there.
typedef struct {
    const void *data;
    size_t size;
    size_t sent;
} NetOutput;

// Room for bytes from TCP. Set received to 0; each net_tcp_receive adds after the last byte.
typedef struct {
    void *data;
    size_t size;
    size_t received;
} NetInput;

// The size of the longest address as text, "255.255.255.255", with the zero at the end.
#define NET_IP_TEXT_SIZE 16

typedef struct {
    char text[NET_IP_TEXT_SIZE];
} NetIpText;

// Longer, because a dot that hides a digit takes three bytes.
typedef struct {
    char text[32];
} NetHiddenIpText;

// Reads an address: "127.0.0.1" gives 0x7F000001. False if the text is not a full address.
bool net_ip_from_text(const char *text, uint32_t *out);

// Writes an address without its second half: 0x7F000001 gives "127.0.•••.•••". The window never
// shows a full one, because others may see it in a call.
NetHiddenIpText net_ip_to_hidden_text(uint32_t ip);

// Gets the name of this computer, for example "fedora". False if it does not fit.
bool net_computer_name(char *out, size_t size);

// Lists the broadcast address of each network this computer is on: "192.168.1.255". Sending to
// NET_IP_BROADCAST uses only one network on Windows, which can be a VPN. Returns the count.
size_t net_broadcast_ips(uint32_t *out, size_t max);

// Prepares the system's network library. Call it once before anything else here.
bool net_start(void);

// Releases what net_start prepared.
void net_stop(void);

// Opens a UDP socket on all networks. Port 0 picks a free port.
bool net_udp_open(uint16_t port, NetSocket *out);

// Opens a TCP socket that other devices can connect to. Port 0 picks a free port.
bool net_tcp_listen(uint16_t port, NetSocket *out);

// Tells which address and port a socket uses, for example after opening it with port 0.
bool net_local_address(NetSocket socket, NetAddress *out);

// Closes any socket from this file.
void net_close(NetSocket socket);

// Sends one datagram to its address.
NetResult net_udp_send(NetSocket socket, const NetDatagram *datagram);

// Takes the next datagram that arrived. One that is too long is cut to NET_DATAGRAM_SIZE.
NetResult net_udp_receive(NetSocket socket, NetDatagram *out);

// Takes the next device that connected to a listening socket, and tells its address.
NetResult net_tcp_accept(NetSocket listener, NetSocket *out, NetAddress *from);

// Starts connecting to a device. Wait until the socket can write, then ask for the result.
bool net_tcp_connect(NetAddress to, NetSocket *out);

// Tells whether connecting worked: NET_OK, NET_ERROR, or NET_AGAIN if it is still going on.
NetResult net_tcp_connect_result(NetSocket socket);

// Sends as much of the rest as fits right now. Everything is sent once sent equals size.
NetResult net_tcp_send(NetSocket socket, NetOutput *output);

// Receives what has arrived, up to the free room. The input is full once received equals size.
NetResult net_tcp_receive(NetSocket socket, NetInput *input);

// One socket to watch with net_wait.
typedef struct {
    NetSocket socket;
    bool want_read;
    bool want_write;
    bool can_read; // Set by net_wait. Also set on errors, so the next call reports them.
    bool can_write;
} NetWaitItem;

#define NET_WAIT_MAX 16

// Waits until a socket is ready or the time is over. False means nothing is ready.
bool net_wait(NetWaitItem *items, size_t count, int timeout_ms);
