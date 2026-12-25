#include "video_transfer.h"

#include "message_kind.h"

#include <stdlib.h>
#include <string.h>

// MESSAGE_VIDEO_START: four bytes for the size, the biggest part first, and one for the key.
#define SIZE_BYTES 4
#define START_SIZE (SIZE_BYTES + 1)

// The most messages to send at once, so that receiving does not have to wait.
#define SEND_MAX 256

// Makes room for a frame of this size and starts with none of it done.
static bool prepare(VideoBuffer *buffer, size_t size, bool is_key)
{
    if (size == 0 || size > VIDEO_FRAME_MAX) {
        return false;
    }
    if (size > buffer->capacity) {
        unsigned char *bytes = realloc(buffer->bytes, size);
        if (bytes == NULL) {
            return false;
        }
        buffer->bytes = bytes;
        buffer->capacity = size;
    }
    buffer->size = size;
    buffer->done = 0;
    buffer->is_key = is_key;
    return true;
}

bool video_sender_has_data(const VideoSender *sender)
{
    return sender->buffer.done < sender->buffer.size;
}

bool video_sender_is_ready(const VideoSender *sender)
{
    return !video_sender_has_data(sender) && sender->ahead < VIDEO_AHEAD_MAX;
}

bool video_sender_put(VideoSender *sender, const VideoFrame *frame)
{
    if (!video_sender_is_ready(sender) || !prepare(&sender->buffer, frame->size, frame->is_key)) {
        sender->wants_key = true; // The encoder thinks that this frame was sent.
        return false;
    }
    memcpy(sender->buffer.bytes, frame->data, frame->size);
    sender->wants_key = sender->wants_key && !frame->is_key;
    sender->started = false;
    sender->ahead++;
    return true;
}

static ChannelMessage start_message(const VideoBuffer *buffer)
{
    ChannelMessage message = {.kind = MESSAGE_VIDEO_START, .size = START_SIZE};
    size_t size = buffer->size;
    for (size_t i = SIZE_BYTES; i > 0; i--) {
        message.data[i - 1] = (unsigned char)(size & 0xFF);
        size >>= 8;
    }
    message.data[SIZE_BYTES] = buffer->is_key ? 1 : 0;
    return message;
}

// The next part of the frame.
static ChannelMessage data_message(const VideoBuffer *buffer)
{
    size_t left = buffer->size - buffer->done;
    ChannelMessage message = {
        .kind = MESSAGE_VIDEO_DATA,
        .size = left < CONNECTION_DATA_SIZE ? left : CONNECTION_DATA_SIZE,
    };
    memcpy(message.data, buffer->bytes + buffer->done, message.size);
    return message;
}

void video_sender_update(VideoSender *sender, Connection *connection)
{
    VideoBuffer *buffer = &sender->buffer;
    for (int i = 0; i < SEND_MAX && video_sender_has_data(sender); i++) {
        ChannelMessage message = sender->started ? data_message(buffer) : start_message(buffer);
        if (connection_send(connection, &message) != NET_OK) {
            return;
        }
        buffer->done += sender->started ? message.size : 0;
        sender->started = true;
    }
}

bool video_sender_receive(VideoSender *sender, const ChannelMessage *message)
{
    // A frame that is still being sent cannot be seen yet.
    int sent = sender->ahead - (video_sender_has_data(sender) ? 1 : 0);
    if (message->kind != MESSAGE_VIDEO_SEEN || message->size != 1 || sent <= 0) {
        return false;
    }
    sender->ahead--;
    sender->wants_key |= message->data[0] != 0;
    return true;
}

void video_sender_clear(VideoSender *sender)
{
    free(sender->buffer.bytes);
    *sender = (VideoSender){0};
}

// Reads the size and the kind of the next frame.
static bool on_start(VideoReceiver *receiver, const ChannelMessage *message)
{
    if (receiver->started || message->size != START_SIZE || message->data[SIZE_BYTES] > 1) {
        return false;
    }
    size_t size = 0;
    for (size_t i = 0; i < SIZE_BYTES; i++) {
        size = size << 8 | message->data[i];
    }
    receiver->started = prepare(&receiver->buffer, size, message->data[SIZE_BYTES] == 1);
    return receiver->started;
}

VideoReceiveResult video_receiver_receive(VideoReceiver *receiver, const ChannelMessage *message,
                                          VideoFrame *out)
{
    VideoBuffer *buffer = &receiver->buffer;
    if (message->kind == MESSAGE_VIDEO_START) {
        return on_start(receiver, message) ? VIDEO_RECEIVE_RUNNING : VIDEO_RECEIVE_INVALID;
    }
    if (message->kind != MESSAGE_VIDEO_DATA || !receiver->started || message->size == 0 ||
        message->size > buffer->size - buffer->done) {
        return VIDEO_RECEIVE_INVALID;
    }
    memcpy(buffer->bytes + buffer->done, message->data, message->size);
    buffer->done += message->size;
    if (buffer->done < buffer->size) {
        return VIDEO_RECEIVE_RUNNING;
    }
    receiver->started = false;
    *out = (VideoFrame){.data = buffer->bytes, .size = buffer->size, .is_key = buffer->is_key};
    return VIDEO_RECEIVE_FRAME;
}

void video_receiver_done(VideoReceiver *receiver, bool shown)
{
    receiver->unreported++;
    receiver->wants_key = !shown;
}

void video_receiver_update(VideoReceiver *receiver, Connection *connection)
{
    while (receiver->unreported > 0) {
        ChannelMessage message = {
            .kind = MESSAGE_VIDEO_SEEN,
            .size = 1,
            .data = {receiver->wants_key ? 1 : 0},
        };
        if (connection_send(connection, &message) != NET_OK) {
            return;
        }
        receiver->unreported--;
    }
}

void video_receiver_clear(VideoReceiver *receiver)
{
    free(receiver->buffer.bytes);
    *receiver = (VideoReceiver){0};
}
