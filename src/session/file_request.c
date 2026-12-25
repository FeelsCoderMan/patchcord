#include "file_request.h"

#include "message_kind.h"

#include <sodium.h>
#include <string.h>

// MESSAGE_FILE_ASK: the number, and two bytes that tell how many seconds the code works.
#define ASK_SIZE    3
// MESSAGE_FILE_TRY: the number, the digits, and the digest of the list that the user saw.
#define TRY_SIZE    (1 + CODE_LENGTH + FILE_BATCH_DIGEST_SIZE)
// MESSAGE_FILE_REJECT: the number. MESSAGE_FILE_REFUSED: the reason, a CodeState.
#define SINGLE_SIZE 1

// Sends a message with the next update. It replaces one that still waits, which is then outdated.
static void send_later(FileRequest *request, MessageKind kind, const void *data, size_t size)
{
    request->waiting = (ChannelMessage){.kind = (unsigned char)kind, .size = size};
    if (size > 0) {
        memcpy(request->waiting.data, data, size);
    }
    request->has_waiting = true;
}

static bool is_running(const FileRequest *request)
{
    return request->state >= FILE_REQUEST_LISTING && request->state <= FILE_REQUEST_CHECKING;
}

bool file_request_start(FileRequest *request, FileBatch *batch, const CodeRules *rules)
{
    if (batch->count == 0 || is_running(request) || request->state == FILE_REQUEST_APPROVED) {
        return false;
    }
    file_batch_clear(&request->batch);
    request->batch = *batch;
    *batch = (FileBatch){0};
    request->is_requester = true;
    request->rules = *rules;
    request->number++;
    request->listed = 0;
    request->state = FILE_REQUEST_LISTING;
    return true;
}

bool file_request_try_code(FileRequest *request, const char *digits, const FileBatchDigest *seen)
{
    if (request->state != FILE_REQUEST_ASKING || strlen(digits) != CODE_LENGTH ||
        strspn(digits, "0123456789") != CODE_LENGTH) {
        return false;
    }
    FileBatchDigest digest = file_batch_digest(&request->batch);
    if (sodium_memcmp(digest.bytes, seen->bytes, sizeof digest.bytes) != 0) {
        return false;
    }
    unsigned char data[TRY_SIZE] = {request->number};
    memcpy(data + 1, digits, CODE_LENGTH);
    memcpy(data + 1 + CODE_LENGTH, digest.bytes, sizeof digest.bytes);
    send_later(request, MESSAGE_FILE_TRY, data, sizeof data);
    request->wrong_code = false;
    request->state = FILE_REQUEST_CHECKING;
    return true;
}

void file_request_end(FileRequest *request)
{
    switch (request->state) {
    case FILE_REQUEST_ASKING:
    case FILE_REQUEST_CHECKING:
        send_later(request, MESSAGE_FILE_REJECT, &request->number, SINGLE_SIZE);
        request->state = FILE_REQUEST_REJECTED;
        break;
    case FILE_REQUEST_LISTING:
    case FILE_REQUEST_SHOWING_CODE:
        // The user of a responder does not see a list that is not complete.
        if (request->is_requester) {
            send_later(request, MESSAGE_FILE_CANCEL, NULL, 0);
            request->state = FILE_REQUEST_CANCELLED;
        }
        break;
    default:
        break;
    }
}

// Tells how a request ends when its code no longer works.
static FileRequestState state_after(CodeState reason)
{
    return reason == CODE_EXPIRED ? FILE_REQUEST_EXPIRED : FILE_REQUEST_NO_TRIES;
}

// Requester: tells why the files are not approved, or that the user may try again.
static void refuse(FileRequest *request, CodeState reason)
{
    unsigned char byte = (unsigned char)reason;
    send_later(request, MESSAGE_FILE_REFUSED, &byte, SINGLE_SIZE);
    if (reason != CODE_OPEN) {
        request->state = state_after(reason);
    }
}

// Requester: checks the digits, and that the other user saw exactly this list.
static bool on_try(FileRequest *request, const ChannelMessage *message, int64_t now_ms)
{
    if (message->size != TRY_SIZE) {
        return false;
    }
    if (message->data[0] != request->number || request->state != FILE_REQUEST_SHOWING_CODE) {
        return true; // It came too late.
    }
    if (!code_start_try(&request->code, now_ms)) {
        refuse(request, code_state(&request->code, now_ms));
        return true;
    }
    FileBatchDigest digest = file_batch_digest(&request->batch);
    const unsigned char *digits = message->data + 1;
    bool right = sodium_memcmp(digits, request->code.digits, CODE_LENGTH) == 0 &&
                 sodium_memcmp(digits + CODE_LENGTH, digest.bytes, sizeof digest.bytes) == 0;
    CodeState state = code_finish_try(&request->code, right, now_ms);
    if (state != CODE_APPROVED) {
        refuse(request, state);
        return true;
    }
    send_later(request, MESSAGE_FILE_APPROVED, NULL, 0);
    request->state = FILE_REQUEST_APPROVED;
    return true;
}

// Requester: the other user said no, maybe just after typing the right code.
static bool on_reject(FileRequest *request, const ChannelMessage *message)
{
    if (message->size != SINGLE_SIZE) {
        return false;
    }
    bool open = request->state == FILE_REQUEST_SHOWING_CODE ||
                request->state == FILE_REQUEST_APPROVED;
    if (open && message->data[0] == request->number) {
        request->state = FILE_REQUEST_REJECTED;
    }
    return true;
}

// Responder: one more file of the list. The first one starts a new request.
static bool on_entry(FileRequest *request, const ChannelMessage *message)
{
    if (request->state != FILE_REQUEST_LISTING) {
        if (is_running(request) || request->state == FILE_REQUEST_APPROVED) {
            return false;
        }
        file_batch_clear(&request->batch);
        request->wrong_code = false;
        request->state = FILE_REQUEST_LISTING;
    }
    FileEntry file;
    return file_entry_read(&file, message) && file_batch_add(&request->batch, &file);
}

// Responder: the list is complete, so our user can decide.
static bool on_ask(FileRequest *request, const ChannelMessage *message, int64_t now_ms)
{
    if (message->size != ASK_SIZE || request->state != FILE_REQUEST_LISTING) {
        return false;
    }
    int seconds = message->data[1] << 8 | message->data[2];
    if (seconds == 0 || seconds > CODE_TTL_MAX_SECONDS) {
        return false;
    }
    request->number = message->data[0];
    request->code = (Code){.expires_ms = now_ms + (int64_t)seconds * 1000};
    request->state = FILE_REQUEST_ASKING;
    return true;
}

// Responder: the code was wrong, or it no longer works.
static bool on_refused(FileRequest *request, const ChannelMessage *message)
{
    if (message->size != SINGLE_SIZE || message->data[0] == CODE_APPROVED ||
        message->data[0] > CODE_NO_TRIES) {
        return false;
    }
    if (message->data[0] != CODE_OPEN) {
        if (is_running(request)) {
            request->state = state_after((CodeState)message->data[0]);
        }
    } else if (request->state == FILE_REQUEST_CHECKING) {
        request->wrong_code = true;
        request->state = FILE_REQUEST_ASKING;
    }
    return true;
}

// Responder: the code was right. Files may only come after our user typed a code.
static bool on_approved(FileRequest *request)
{
    if (request->state == FILE_REQUEST_LISTING || request->state == FILE_REQUEST_ASKING) {
        return false;
    }
    if (request->state == FILE_REQUEST_CHECKING) {
        request->state = FILE_REQUEST_APPROVED;
    }
    return true;
}

bool file_requests_receive(FileRequests *requests, const ChannelMessage *message, int64_t now_ms)
{
    FileRequest *receiving = &requests->receiving;
    switch (message->kind) {
    case MESSAGE_FILE_ENTRY:
        return on_entry(receiving, message);
    case MESSAGE_FILE_ASK:
        return on_ask(receiving, message, now_ms);
    case MESSAGE_FILE_APPROVED:
        return on_approved(receiving);
    case MESSAGE_FILE_REFUSED:
        return on_refused(receiving, message);
    case MESSAGE_FILE_CANCEL:
        if (is_running(receiving)) {
            receiving->state = FILE_REQUEST_CANCELLED;
        }
        return true;
    case MESSAGE_FILE_TRY:
        return on_try(&requests->sending, message, now_ms);
    case MESSAGE_FILE_REJECT:
        return on_reject(&requests->sending, message);
    default:
        return false;
    }
}

// Sends the message that waits. False if there is no room yet.
static bool send_waiting(FileRequest *request, Connection *connection)
{
    if (request->has_waiting) {
        request->has_waiting = connection_send(connection, &request->waiting) != NET_OK;
    }
    return !request->has_waiting;
}

// Requester: sends the next files of the list. True once the other device knows all of them.
static bool send_list(FileRequest *request, Connection *connection)
{
    while (request->listed < request->batch.count) {
        ChannelMessage message = {.kind = MESSAGE_FILE_ENTRY};
        file_entry_write(&message, &request->batch.files[request->listed]);
        if (connection_send(connection, &message) != NET_OK) {
            return false;
        }
        request->listed++;
    }
    return true;
}

// Requester: makes the code and tells the other device that it can decide now.
static void ask(FileRequest *request, int64_t now_ms)
{
    if (!code_create(&request->code, &request->rules, now_ms)) {
        file_request_end(request);
        return;
    }
    int seconds = request->rules.ttl_seconds;
    unsigned char data[ASK_SIZE] = {request->number, (unsigned char)(seconds >> 8),
                                    (unsigned char)(seconds & 0xFF)};
    send_later(request, MESSAGE_FILE_ASK, data, sizeof data);
    request->state = FILE_REQUEST_SHOWING_CODE;
}

void file_request_update(FileRequest *request, Connection *connection, int64_t now_ms)
{
    // What waits belongs before a new list, for example the end of the last request.
    if (!send_waiting(request, connection)) {
        return;
    }
    if (request->is_requester && request->state == FILE_REQUEST_LISTING &&
        send_list(request, connection)) {
        ask(request, now_ms);
    }
    if (now_ms >= request->code.expires_ms) {
        if (request->state == FILE_REQUEST_SHOWING_CODE) {
            refuse(request, CODE_EXPIRED);
        } else if (request->state == FILE_REQUEST_ASKING) {
            request->state = FILE_REQUEST_EXPIRED;
        }
    }
    send_waiting(request, connection);
}

void file_requests_clear(FileRequests *requests)
{
    file_batch_clear(&requests->sending.batch);
    file_batch_clear(&requests->receiving.batch);
    sodium_memzero(requests, sizeof *requests);
}
