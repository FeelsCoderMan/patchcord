// Asks for the approval of one stream, with a new code, and then moves its frames.
// The device that wants to share its screen is the requester and shows the code.
#pragma once

#include "code.h"
#include "connection.h"
#include "video_transfer.h"

typedef enum {
    STREAM_REQUEST_NONE,
    STREAM_REQUEST_SHOWING_CODE, // Requester: the other user must type the code.
    STREAM_REQUEST_ASKING,       // Responder: our user must type the code or reject.
    STREAM_REQUEST_CHECKING,     // Responder: the typed code is being checked.
    STREAM_REQUEST_APPROVED,     // The stream is running.

    // It is over, and why.
    STREAM_REQUEST_REJECTED,
    STREAM_REQUEST_STOPPED,   // The responder ended a running stream.
    STREAM_REQUEST_CANCELLED, // The requester ended it, before or after the approval.
    STREAM_REQUEST_EXPIRED,
    STREAM_REQUEST_NO_TRIES,
} StreamRequestState;

// One direction. Start with everything set to 0.
typedef struct {
    StreamRequestState state;
    Code code;              // Requester: the code to show. Responder: only the time.
    bool wrong_code;        // Responder: the last code was wrong. The user may try again.
    VideoSender sender;     // Requester: give it frames in STREAM_REQUEST_APPROVED.
    VideoReceiver receiver; // Responder: tell it when a frame was shown.

    // The rest is only for stream_request.c.
    unsigned char number; // Differs from the request before. Late answers are told apart by it.
    bool is_requester;
    int ttl_seconds;
    ChannelMessage waiting;
    bool has_waiting; // The message in waiting must still be sent.
} StreamRequest;

// Both directions of one connection. Only one of them can be open at a time.
typedef struct {
    StreamRequest sending;
    StreamRequest receiving;
    // Decides which request stays if both users ask at the same moment. True on the device that
    // asked for the connection, so it differs between the two.
    bool goes_first;
} StreamRequests;

// Tells whether a request waits for one of the users, or its stream is running.
bool stream_request_is_open(StreamRequestState state);

// Requester: asks to share the screen. False, and nothing changes, if another request goes on in
// one of the directions.
bool stream_requests_start(StreamRequests *requests, const CodeRules *rules, int64_t now_ms);

// Responder: tries the digits that the user typed. False if they are not six digits or this is
// not the moment.
bool stream_request_try_code(StreamRequest *request, const char *digits);

// Requester: cancels. Responder: rejects. Also stops a running stream.
// Does nothing if there is nothing to end.
void stream_request_end(StreamRequest *request);

// Tells whether a message is for stream_requests_receive.
bool stream_requests_is_message(const ChannelMessage *message);

// Handles a message about streams. VIDEO_RECEIVE_FRAME puts a frame of the receiving stream in
// out. VIDEO_RECEIVE_INVALID means that it breaks the rules, so close the connection.
VideoReceiveResult stream_requests_receive(StreamRequests *requests, const ChannelMessage *message,
                                           int64_t now_ms, VideoFrame *out);

// Sends what is ready and checks the time. Call it often.
void stream_request_update(StreamRequest *request, Connection *connection, int64_t now_ms);

// Tells whether a part of a frame can be sent as soon as there is room in line.
bool stream_request_wants_to_send(const StreamRequest *request);

// Frees the frames and wipes the codes, when the connection is over.
void stream_requests_clear(StreamRequests *requests);
