// Sends whole messages over TCP, which by itself only knows a stream of bytes.
#pragma once

#include "platform/net.h"

#define CHANNEL_DATA_SIZE   1024
#define CHANNEL_HEADER_SIZE 3 // Two bytes for the data size, one for the kind.
#define CHANNEL_FRAME_SIZE  (CHANNEL_HEADER_SIZE + CHANNEL_DATA_SIZE)

// One message. The layer above decides what each kind means.
typedef struct {
    unsigned char kind;
    size_t size; // How many bytes of data are used.
    unsigned char data[CHANNEL_DATA_SIZE];
} ChannelMessage;

typedef struct {
    NetSocket socket;
    unsigned char incoming[CHANNEL_FRAME_SIZE];
    size_t incoming_size;
    unsigned char outgoing[4 * CHANNEL_FRAME_SIZE];
    size_t outgoing_size;
} Channel;

// Uses a connected socket from now on. channel_close also closes the socket.
void channel_open(Channel *out, NetSocket socket);
void channel_close(Channel *channel);

// Puts a message in line and sends what fits right now. NET_AGAIN means there is no room yet
// and the message was not taken.
NetResult channel_send(Channel *channel, const ChannelMessage *message);

// Sends what is still in line. Call it when the socket can write and outgoing_size is not 0.
NetResult channel_flush(Channel *channel);

// Takes the next whole message. NET_AGAIN means it has not fully arrived.
NetResult channel_receive(Channel *channel, ChannelMessage *out);
