// Moves the frames of a stream over the connection, and keeps the delay short.
//
// A frame only works after all frames before it, so none can be dropped once it is encoded.
// Instead, the sender skips pictures before encoding them while the receiver is behind.
#pragma once

#include "connection.h"
#include "video_codec.h"

// How many frames may be on their way. More would add delay, fewer would make it less smooth.
#define VIDEO_AHEAD_MAX 3

// The biggest frame. A key frame at 1080p has about 0.2 MB.
#define VIDEO_FRAME_MAX ((size_t)4 * 1024 * 1024)

// Room for one frame, which is kept for the next one.
typedef struct {
    unsigned char *bytes;
    size_t capacity;
    size_t size; // Of the whole frame.
    size_t done; // How much was sent or has arrived.
    bool is_key;
} VideoBuffer;

// Start with everything set to 0.
typedef struct {
    bool wants_key; // The next frame must be a key frame. Encode it with this.

    // The rest is only for video_transfer.c.
    VideoBuffer buffer;
    bool started; // The start of the frame was sent.
    int ahead;    // Frames that the receiver is not done with, also the one in the buffer.
} VideoSender;

// Tells whether to encode the next picture. If not, skip it: the receiver is behind.
bool video_sender_is_ready(const VideoSender *sender);

// Takes a copy of the next frame. Only call it when the sender is ready. False if the frame is
// too big or there is no memory. The next one must then be a key frame.
bool video_sender_put(VideoSender *sender, const VideoFrame *frame);

// Tells whether video_sender_update has something to send.
bool video_sender_has_data(const VideoSender *sender);

// Sends as much as fits in line now. Call it when the socket can write.
void video_sender_update(VideoSender *sender, Connection *connection);

// Handles MESSAGE_VIDEO_SEEN. False if the receiver does not follow the rules.
bool video_sender_receive(VideoSender *sender, const ChannelMessage *message);

// Frees the memory and sets everything to 0.
void video_sender_clear(VideoSender *sender);

// Start with everything set to 0.
typedef struct {
    // This is only for video_transfer.c.
    VideoBuffer buffer;
    bool started;   // A frame is arriving.
    bool wants_key; // The last frame could not be shown.
    int unreported; // Frames that the sender does not know we are done with.
} VideoReceiver;

typedef enum {
    VIDEO_RECEIVE_RUNNING,
    VIDEO_RECEIVE_FRAME,   // A whole frame is there. Decode it, then call video_receiver_done.
    VIDEO_RECEIVE_INVALID, // The sender does not follow the rules, or there is no memory.
} VideoReceiveResult;

// Handles MESSAGE_VIDEO_START and MESSAGE_VIDEO_DATA. The frame stays valid until the next call.
VideoReceiveResult video_receiver_receive(VideoReceiver *receiver, const ChannelMessage *message,
                                          VideoFrame *out);

// Remembers that we are done with a frame, and whether it could be shown.
void video_receiver_done(VideoReceiver *receiver, bool shown);

// Tells the sender about the frames that we are done with. Call it often.
void video_receiver_update(VideoReceiver *receiver, Connection *connection);

// Frees the memory and sets everything to 0.
void video_receiver_clear(VideoReceiver *receiver);
