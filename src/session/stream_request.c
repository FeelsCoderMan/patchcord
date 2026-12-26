#include "stream_request.h"

#include "message_kind.h"

#include <sodium.h>
#include <string.h>

// MESSAGE_STREAM_ASK: the number, and two bytes that tell how many seconds the code works.
#define ASK_SIZE    3
// MESSAGE_STREAM_TRY: the number and the digits.
#define TRY_SIZE    (1 + CODE_LENGTH)
// MESSAGE_STREAM_REJECT: the number. MESSAGE_STREAM_REFUSED: the reason, a CodeState.
#define SINGLE_SIZE 1

// Sends a message with the next update. It replaces one that still waits, which is then outdated.
static void send_later(StreamRequest *request, MessageKind kind, const void *data, size_t size)
{
    request->waiting = (ChannelMessage){.kind = (unsigned char)kind, .size = size};
    if (size > 0) {
        memcpy(request->waiting.data, data, size);
    }
    request->has_waiting = true;
}

// Ends a request and forgets the frame that was on its way.
static void finish(StreamRequest *request, StreamRequestState state)
{
    video_sender_clear(&request->sender);
    video_receiver_clear(&request->receiver);
    request->state = state;
}

bool stream_request_is_open(StreamRequestState state)
{
    return state >= STREAM_REQUEST_SHOWING_CODE && state <= STREAM_REQUEST_APPROVED;
}

static bool is_open(const StreamRequest *request)
{
    return stream_request_is_open(request->state);
}

bool stream_requests_start(StreamRequests *requests, const CodeRules *rules, int64_t now_ms)
{
    StreamRequest *request = &requests->sending;
    Code code;
    // Without the end of the last request, the other device would not accept a new one.
    if (is_open(request) || is_open(&requests->receiving) || request->has_waiting ||
        !code_create(&code, rules, now_ms)) {
        return false;
    }
    request->code = code;
    request->is_requester = true;
    request->number++;
    unsigned char data[ASK_SIZE] = {request->number, (unsigned char)(rules->ttl_seconds >> 8),
                                    (unsigned char)(rules->ttl_seconds & 0xFF)};
    send_later(request, MESSAGE_STREAM_ASK, data, sizeof data);
    request->state = STREAM_REQUEST_SHOWING_CODE;
    return true;
}

bool stream_request_try_code(StreamRequest *request, const char *digits)
{
    if (request->state != STREAM_REQUEST_ASKING || strlen(digits) != CODE_LENGTH ||
        strspn(digits, "0123456789") != CODE_LENGTH) {
        return false;
    }
    unsigned char data[TRY_SIZE] = {request->number};
    memcpy(data + 1, digits, CODE_LENGTH);
    send_later(request, MESSAGE_STREAM_TRY, data, sizeof data);
    request->wrong_code = false;
    request->state = STREAM_REQUEST_CHECKING;
    return true;
}

// Tells how a request ends when the user of the responder says no.
static StreamRequestState state_after_no(const StreamRequest *request)
{
    return request->state == STREAM_REQUEST_APPROVED ? STREAM_REQUEST_STOPPED
                                                     : STREAM_REQUEST_REJECTED;
}

void stream_request_end(StreamRequest *request)
{
    if (!is_open(request)) {
        return;
    }
    if (request->is_requester) {
        send_later(request, MESSAGE_STREAM_CANCEL, NULL, 0);
        finish(request, STREAM_REQUEST_CANCELLED);
    } else {
        send_later(request, MESSAGE_STREAM_REJECT, &request->number, SINGLE_SIZE);
        finish(request, state_after_no(request));
    }
}

// Tells how a request ends when its code no longer works.
static StreamRequestState state_after(CodeState reason)
{
    return reason == CODE_EXPIRED ? STREAM_REQUEST_EXPIRED : STREAM_REQUEST_NO_TRIES;
}

// Requester: tells why the stream is not approved, or that the user may try again.
static void refuse(StreamRequest *request, CodeState reason)
{
    unsigned char byte = (unsigned char)reason;
    send_later(request, MESSAGE_STREAM_REFUSED, &byte, SINGLE_SIZE);
    if (reason != CODE_OPEN) {
        request->state = state_after(reason);
    }
}

// Requester: checks the digits that the other user typed.
static bool on_try(StreamRequest *request, const ChannelMessage *message, int64_t now_ms)
{
    if (message->size != TRY_SIZE) {
        return false;
    }
    if (message->data[0] != request->number || request->state != STREAM_REQUEST_SHOWING_CODE) {
        return true; // It came too late.
    }
    if (!code_start_try(&request->code, now_ms)) {
        refuse(request, code_state(&request->code, now_ms));
        return true;
    }
    bool right = sodium_memcmp(message->data + 1, request->code.digits, CODE_LENGTH) == 0;
    CodeState state = code_finish_try(&request->code, right, now_ms);
    if (state != CODE_APPROVED) {
        refuse(request, state);
        return true;
    }
    send_later(request, MESSAGE_STREAM_APPROVED, NULL, 0);
    request->state = STREAM_REQUEST_APPROVED;
    return true;
}

// Requester: the other user said no, or stopped the stream.
static bool on_reject(StreamRequest *request, const ChannelMessage *message)
{
    if (message->size != SINGLE_SIZE) {
        return false;
    }
    if (is_open(request) && message->data[0] == request->number) {
        finish(request, state_after_no(request));
    }
    return true;
}

// Responder: the other user wants to share a screen, so our user can decide.
static bool on_ask(StreamRequests *requests, const ChannelMessage *message, int64_t now_ms)
{
    StreamRequest *request = &requests->receiving;
    if (message->size != ASK_SIZE || is_open(request)) {
        return false;
    }
    int seconds = message->data[1] << 8 | message->data[2];
    if (seconds == 0 || seconds > CODE_TTL_MAX_SECONDS) {
        return false;
    }
    request->number = message->data[0];
    if (is_open(&requests->sending)) {
        // Both users asked at the same moment, before either device knew of the other request.
        if (requests->goes_first || requests->sending.state == STREAM_REQUEST_APPROVED) {
            send_later(request, MESSAGE_STREAM_REJECT, &request->number, SINGLE_SIZE);
            return true;
        }
        stream_request_end(&requests->sending);
    }
    request->code = (Code){.expires_ms = now_ms + (int64_t)seconds * 1000};
    request->wrong_code = false;
    request->state = STREAM_REQUEST_ASKING;
    return true;
}

// Responder: the code was wrong, or it no longer works.
static bool on_refused(StreamRequest *request, const ChannelMessage *message)
{
    if (message->size != SINGLE_SIZE || message->data[0] == CODE_APPROVED ||
        message->data[0] > CODE_NO_TRIES || request->state == STREAM_REQUEST_APPROVED) {
        return false;
    }
    if (message->data[0] != CODE_OPEN) {
        if (is_open(request)) {
            request->state = state_after((CodeState)message->data[0]);
        }
    } else if (request->state == STREAM_REQUEST_CHECKING) {
        request->wrong_code = true;
        request->state = STREAM_REQUEST_ASKING;
    }
    return true;
}

// Responder: the code was right. A stream may only start after our user typed a code.
static bool on_approved(StreamRequest *request)
{
    if (request->state == STREAM_REQUEST_ASKING || request->state == STREAM_REQUEST_APPROVED) {
        return false;
    }
    if (request->state == STREAM_REQUEST_CHECKING) {
        request->state = STREAM_REQUEST_APPROVED;
    }
    return true;
}

// Responder: a part of a frame.
static VideoReceiveResult on_video(StreamRequest *request, const ChannelMessage *message,
                                   VideoFrame *out)
{
    if (request->state == STREAM_REQUEST_APPROVED) {
        return video_receiver_receive(&request->receiver, message, out);
    }
    // After our user stopped it, some frames may still arrive. Before a code, it is forbidden.
    return is_open(request) ? VIDEO_RECEIVE_INVALID : VIDEO_RECEIVE_RUNNING;
}

bool stream_requests_is_message(const ChannelMessage *message)
{
    return message->kind >= MESSAGE_STREAM_ASK && message->kind <= MESSAGE_VIDEO_SEEN;
}

VideoReceiveResult stream_requests_receive(StreamRequests *requests, const ChannelMessage *message,
                                           int64_t now_ms, VideoFrame *out)
{
    StreamRequest *sending = &requests->sending;
    StreamRequest *receiving = &requests->receiving;
    bool valid = false;
    switch (message->kind) {
    case MESSAGE_VIDEO_START:
    case MESSAGE_VIDEO_DATA:
        return on_video(receiving, message, out);
    case MESSAGE_STREAM_ASK:
        valid = on_ask(requests, message, now_ms);
        break;
    case MESSAGE_STREAM_APPROVED:
        valid = on_approved(receiving);
        break;
    case MESSAGE_STREAM_REFUSED:
        valid = on_refused(receiving, message);
        break;
    case MESSAGE_STREAM_CANCEL:
        if (is_open(receiving)) {
            finish(receiving, STREAM_REQUEST_CANCELLED);
        }
        valid = true;
        break;
    case MESSAGE_STREAM_TRY:
        valid = on_try(sending, message, now_ms);
        break;
    case MESSAGE_STREAM_REJECT:
        valid = on_reject(sending, message);
        break;
    case MESSAGE_VIDEO_SEEN:
        // After our user cancelled, it is about a frame that no longer matters.
        valid = sending->state != STREAM_REQUEST_APPROVED ||
                video_sender_receive(&sending->sender, message);
        break;
    default:
        break;
    }
    return valid ? VIDEO_RECEIVE_RUNNING : VIDEO_RECEIVE_INVALID;
}

// Sends the message that waits. False if there is no room yet.
static bool send_waiting(StreamRequest *request, Connection *connection)
{
    if (request->has_waiting) {
        request->has_waiting = connection_send(connection, &request->waiting) != NET_OK;
    }
    return !request->has_waiting;
}

void stream_request_update(StreamRequest *request, Connection *connection, int64_t now_ms)
{
    if (now_ms >= request->code.expires_ms) {
        if (request->state == STREAM_REQUEST_SHOWING_CODE) {
            refuse(request, CODE_EXPIRED);
        } else if (request->state == STREAM_REQUEST_ASKING) {
            request->state = STREAM_REQUEST_EXPIRED;
        }
    }
    // The approval must arrive before the first frame.
    if (!send_waiting(request, connection) || request->state != STREAM_REQUEST_APPROVED) {
        return;
    }
    if (request->is_requester) {
        video_sender_update(&request->sender, connection);
    } else {
        video_receiver_update(&request->receiver, connection);
    }
}

bool stream_request_wants_to_send(const StreamRequest *request)
{
    return request->state == STREAM_REQUEST_APPROVED && video_sender_has_data(&request->sender);
}

void stream_requests_clear(StreamRequests *requests)
{
    finish(&requests->sending, STREAM_REQUEST_NONE);
    finish(&requests->receiving, STREAM_REQUEST_NONE);
    sodium_memzero(requests, sizeof *requests);
}
