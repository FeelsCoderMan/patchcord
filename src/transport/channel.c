#include "channel.h"

#include <string.h>

void channel_open(Channel *out, NetSocket socket)
{
    out->socket = socket;
    out->incoming_size = 0;
    out->outgoing_size = 0;
}

void channel_close(Channel *channel)
{
    net_close(channel->socket);
}

NetResult channel_flush(Channel *channel)
{
    NetOutput output = {.data = channel->outgoing, .size = channel->outgoing_size};
    NetResult result = NET_OK;
    while (result == NET_OK && output.sent < output.size) {
        result = net_tcp_send(channel->socket, &output);
    }
    channel->outgoing_size -= output.sent;
    memmove(channel->outgoing, channel->outgoing + output.sent, channel->outgoing_size);
    // What did not fit now stays in line, so that is no failure.
    return result == NET_AGAIN ? NET_OK : result;
}

// Adds the header and the data to the end of the line.
static void append(Channel *channel, const ChannelMessage *message)
{
    unsigned char *frame = channel->outgoing + channel->outgoing_size;
    frame[0] = (unsigned char)(message->size >> 8);
    frame[1] = (unsigned char)(message->size & 0xFF);
    frame[2] = message->kind;
    memcpy(frame + CHANNEL_HEADER_SIZE, message->data, message->size);
    channel->outgoing_size += CHANNEL_HEADER_SIZE + message->size;
}

NetResult channel_send(Channel *channel, const ChannelMessage *message)
{
    if (message->size > CHANNEL_DATA_SIZE) {
        return NET_ERROR;
    }
    NetResult result = channel_flush(channel);
    if (result != NET_OK) {
        return result;
    }
    size_t room = sizeof channel->outgoing - channel->outgoing_size;
    if (room < CHANNEL_HEADER_SIZE + message->size) {
        return NET_AGAIN;
    }
    append(channel, message);
    return channel_flush(channel);
}

// Receives until incoming holds this many bytes, and never more, so messages do not mix.
static NetResult receive_until(Channel *channel, size_t size)
{
    NetInput input = {channel->incoming, size, channel->incoming_size};
    NetResult result = NET_OK;
    while (result == NET_OK && input.received < input.size) {
        result = net_tcp_receive(channel->socket, &input);
    }
    channel->incoming_size = input.received;
    return result;
}

NetResult channel_receive(Channel *channel, ChannelMessage *out)
{
    if (channel->incoming_size < CHANNEL_HEADER_SIZE) {
        NetResult result = receive_until(channel, CHANNEL_HEADER_SIZE);
        if (result != NET_OK) {
            return result;
        }
    }
    size_t size = (size_t)channel->incoming[0] << 8 | channel->incoming[1];
    if (size > CHANNEL_DATA_SIZE) {
        return NET_ERROR;
    }
    NetResult result = receive_until(channel, CHANNEL_HEADER_SIZE + size);
    if (result != NET_OK) {
        return result;
    }
    out->kind = channel->incoming[2];
    out->size = size;
    memcpy(out->data, channel->incoming + CHANNEL_HEADER_SIZE, size);
    channel->incoming_size = 0;
    return NET_OK;
}
