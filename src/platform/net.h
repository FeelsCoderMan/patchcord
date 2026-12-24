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

// Prepares the system's network library. Call it once before anything else here.
bool net_start(void);

// Releases what net_start prepared.
void net_stop(void);

// Opens a UDP socket on all networks. Port 0 picks a free port.
bool net_udp_open(uint16_t port, NetSocket *out);

// Tells which address and port a socket uses, for example after opening it with port 0.
bool net_local_address(NetSocket socket, NetAddress *out);

// Closes any socket from this file.
void net_close(NetSocket socket);

// Sends one datagram to its address.
NetResult net_udp_send(NetSocket socket, const NetDatagram *datagram);

// Takes the next datagram that arrived. One that is too long is cut to NET_DATAGRAM_SIZE.
NetResult net_udp_receive(NetSocket socket, NetDatagram *out);

// One socket to watch with net_wait.
typedef struct {
    NetSocket socket;
    bool want_read;
    bool want_write;
    bool can_read;  // Set by net_wait. Also set on errors, so the next call reports them.
    bool can_write;
} NetWaitItem;

#define NET_WAIT_MAX 16

// Waits until a socket is ready or the time is over. False means nothing is ready.
bool net_wait(NetWaitItem *items, size_t count, int timeout_ms);
