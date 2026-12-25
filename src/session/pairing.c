#include "pairing.h"

#include <sodium.h>
#include <string.h>

typedef enum {
    REQUEST = 1,
    REFUSED,
    REJECTED,
} MessageKind;

// Sends one message. The parts are put together in order; the second may be empty.
static void send_parts(Pairing *pairing, MessageKind kind, CpaceBytes first, CpaceBytes second)
{
    ChannelMessage message = {.kind = (unsigned char)kind, .size = first.size + second.size};
    if (first.size > 0) {
        memcpy(message.data, first.data, first.size);
    }
    if (second.size > 0) {
        memcpy(message.data + first.size, second.data, second.size);
    }
    // Pairing sends little, so a full line also means that something is wrong.
    if (channel_send(&pairing->channel, &message) != NET_OK) {
        pairing->state = PAIRING_FAILED;
    }
}

// Requester: tells the responder why there is no connection.
static void refuse(Pairing *pairing, CodeState reason)
{
    unsigned char byte = (unsigned char)reason;
    pairing->state = reason == CODE_EXPIRED ? PAIRING_EXPIRED : PAIRING_NO_TRIES;
    send_parts(pairing, REFUSED, (CpaceBytes){&byte, 1}, (CpaceBytes){0});
}

// Responder: a request came. Shows who asks; the name is cleaned while reading.
static bool on_request(Pairing *pairing, const ChannelMessage *message)
{
    DiscoveryMessage request;
    pairing->request.size = message->size;
    memcpy(pairing->request.data, message->data, message->size);
    if (pairing->state != PAIRING_WAITING ||
        !discovery_message_read(&request, &pairing->request)) {
        return false;
    }
    pairing->other = request.device;
    pairing->state = PAIRING_ASKING;
    return true;
}

// Responder: the code no longer works.
static bool on_refused(Pairing *pairing, const ChannelMessage *message)
{
    if (message->size != 1) {
        return false;
    }
    switch (message->data[0]) {
    case CODE_EXPIRED:
        pairing->state = PAIRING_EXPIRED;
        return true;
    case CODE_NO_TRIES:
        pairing->state = PAIRING_NO_TRIES;
        return true;
    default:
        return false;
    }
}

// Gives a message to the function for its kind. False if this device should not get it now.
static bool handle(Pairing *pairing, const ChannelMessage *message)
{
    if (pairing->role == CPACE_REQUESTER) {
        switch (message->kind) {
        case REJECTED:
            pairing->state = PAIRING_REJECTED;
            return true;
        default:
            return false;
        }
    }
    switch (message->kind) {
    case REQUEST:
        return on_request(pairing, message);
    case REFUSED:
        return on_refused(pairing, message);
    default:
        return false;
    }
}

// Tells whether the pairing still goes on.
static bool is_running(const Pairing *pairing)
{
    return pairing->state <= PAIRING_ASKING;
}

// Fills in what both roles start with.
static void start(Pairing *out, const PairingLink *link, CpaceRole role)
{
    memset(out, 0, sizeof *out);
    out->state = PAIRING_WAITING;
    out->role = role;
    out->self = link->self;
    out->other = link->other;
    channel_open(&out->channel, link->socket);
}

bool pairing_request(Pairing *out, const PairingLink *link, const CodeRules *rules, int64_t now_ms)
{
    start(out, link, CPACE_REQUESTER);
    // The request says who we are in the same way as discovery does.
    DiscoveryMessage request = {DISCOVERY_ASK, DISCOVERY_RECEIVER, link->self};
    if (!code_create(&out->code, rules, now_ms) ||
        !discovery_message_write(&out->request, &request)) {
        return false;
    }
    send_parts(out, REQUEST, (CpaceBytes){out->request.data, out->request.size}, (CpaceBytes){0});
    return out->state != PAIRING_FAILED;
}

void pairing_respond(Pairing *out, const PairingLink *link)
{
    start(out, link, CPACE_RESPONDER);
}

void pairing_reject(Pairing *pairing)
{
    if (pairing->state == PAIRING_ASKING) {
        pairing->state = PAIRING_REJECTED;
        send_parts(pairing, REJECTED, (CpaceBytes){0}, (CpaceBytes){0});
    }
}

void pairing_update(Pairing *pairing, int64_t now_ms)
{
    ChannelMessage message;
    while (is_running(pairing)) {
        NetResult result = channel_receive(&pairing->channel, &message);
        if (result == NET_AGAIN) {
            break;
        }
        if (result != NET_OK || !handle(pairing, &message)) {
            pairing->state = PAIRING_FAILED;
        }
    }
    if (is_running(pairing) && pairing->role == CPACE_REQUESTER &&
        now_ms >= pairing->code.expires_ms) {
        refuse(pairing, CODE_EXPIRED);
    }
    if (channel_flush(&pairing->channel) != NET_OK && is_running(pairing)) {
        pairing->state = PAIRING_FAILED;
    }
}

void pairing_close(Pairing *pairing)
{
    channel_close(&pairing->channel);
    sodium_memzero(pairing, sizeof *pairing);
}
