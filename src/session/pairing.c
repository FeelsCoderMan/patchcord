#include "pairing.h"

#include <sodium.h>
#include <string.h>

typedef enum {
    REQUEST = 1,
    TRY,
    SHARE,
    PROOF,
    APPROVED,
    REFUSED,
    REJECTED,
} MessageKind;

// How many bytes at the end of a request tell how long the code works.
#define TTL_SIZE 2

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

static CpaceBytes session_id(const Pairing *pairing)
{
    return (CpaceBytes){pairing->session_id, sizeof pairing->session_id};
}

// Makes this device's CPace share. It ties the code to both devices and to this one try.
static bool make_share(Pairing *pairing, CpaceMessage *own)
{
    // The request holds the requester's id and name. The responder's id comes after it.
    unsigned char channel[sizeof pairing->request.data + sizeof(uint64_t)];
    size_t size = pairing->request.size;
    memcpy(channel, pairing->request.data, size);
    uint64_t id = pairing->role == CPACE_REQUESTER ? pairing->other.id : pairing->self.id;
    for (size_t i = sizeof id; i > 0; i--) {
        channel[size++] = (unsigned char)(id >> (8 * (i - 1)));
    }
    CpaceInputs inputs = {
        .code = {pairing->code.digits, CODE_LENGTH},
        .channel = {channel, size},
        .session_id = session_id(pairing),
    };
    return cpace_make_secret(&pairing->secret) && cpace_make_share(own, &pairing->secret, &inputs);
}

// Makes the key from both shares.
static bool make_key(Pairing *pairing)
{
    CpaceSide side = {pairing->role, pairing->secret, session_id(pairing)};
    bool ok = cpace_make_key(&pairing->key, &side, &pairing->messages);
    sodium_memzero(&side, sizeof side);
    sodium_memzero(&pairing->secret, sizeof pairing->secret);
    return ok;
}

// Checks the other device's proof that it has the same key.
static bool check_tag(const Pairing *pairing, const CpaceMessage *message, const void *received)
{
    CpaceTag tag;
    memcpy(tag.bytes, received, sizeof tag.bytes);
    CpaceTag expected = cpace_make_tag(&pairing->key, session_id(pairing), message);
    return cpace_same_tag(&tag, &expected);
}

// Tells what the requester does after a refusal: CODE_OPEN gives PAIRING_WAITING.
static PairingState state_after(CodeState reason)
{
    if (reason == CODE_OPEN) {
        return PAIRING_WAITING;
    }
    return reason == CODE_EXPIRED ? PAIRING_EXPIRED : PAIRING_NO_TRIES;
}

// Requester: tells the responder why there is no connection, or that it may try again.
static void refuse(Pairing *pairing, CodeState reason)
{
    unsigned char byte = (unsigned char)reason;
    pairing->state = state_after(reason);
    send_parts(pairing, REFUSED, (CpaceBytes){&byte, 1}, (CpaceBytes){0});
}

// Requester: reads who the responder is, if only its address was known. Someone who lies here
// gains nothing without the code.
static bool learn_other(Pairing *pairing, const ChannelMessage *message)
{
    NetDatagram announcement = {.address = pairing->other.address,
                                .size = message->size - PAIRING_RANDOM_SIZE};
    memcpy(announcement.data, message->data + PAIRING_RANDOM_SIZE, announcement.size);
    DiscoveryMessage responder;
    if (!discovery_message_read(&responder, &announcement)) {
        return false;
    }
    if (pairing->other.id == 0) {
        pairing->other = responder.device;
    }
    return true;
}

// Requester: a try starts. Uses up one try and answers with a share.
static bool on_try(Pairing *pairing, const ChannelMessage *message, int64_t now_ms)
{
    if (pairing->state != PAIRING_WAITING || message->size < PAIRING_RANDOM_SIZE ||
        !learn_other(pairing, message)) {
        return false;
    }
    if (!code_start_try(&pairing->code, now_ms)) {
        refuse(pairing, code_state(&pairing->code, now_ms));
        return true;
    }
    unsigned char *own_random = pairing->session_id + PAIRING_RANDOM_SIZE;
    memcpy(pairing->session_id, message->data, PAIRING_RANDOM_SIZE);
    randombytes_buf(own_random, PAIRING_RANDOM_SIZE);
    CpaceMessage *own = &pairing->messages.requester;
    if (!make_share(pairing, own)) {
        return false;
    }
    pairing->state = PAIRING_CHECKING;
    send_parts(pairing, SHARE, (CpaceBytes){own_random, PAIRING_RANDOM_SIZE},
               (CpaceBytes){own->share, sizeof own->share});
    return true;
}

// Responder: the requester's share came. Answers with our share and the proof.
static bool on_share(Pairing *pairing, const ChannelMessage *message)
{
    if (pairing->state != PAIRING_CHECKING || pairing->proof_sent ||
        message->size != PAIRING_RANDOM_SIZE + CPACE_SHARE_SIZE) {
        return false;
    }
    CpaceMessage *own = &pairing->messages.responder;
    memcpy(pairing->session_id + PAIRING_RANDOM_SIZE, message->data, PAIRING_RANDOM_SIZE);
    memcpy(pairing->messages.requester.share, message->data + PAIRING_RANDOM_SIZE,
           CPACE_SHARE_SIZE);
    if (!make_share(pairing, own) || !make_key(pairing)) {
        return false;
    }
    CpaceTag tag = cpace_make_tag(&pairing->key, session_id(pairing), own);
    pairing->proof_sent = true;
    send_parts(pairing, PROOF, (CpaceBytes){own->share, sizeof own->share},
               (CpaceBytes){tag.bytes, sizeof tag.bytes});
    return true;
}

// Requester: decides whether the typed code was right.
static bool on_proof(Pairing *pairing, const ChannelMessage *message, int64_t now_ms)
{
    if (pairing->state != PAIRING_CHECKING || message->size != CPACE_SHARE_SIZE + CPACE_TAG_SIZE) {
        return false;
    }
    CpaceMessage *other = &pairing->messages.responder;
    memcpy(other->share, message->data, CPACE_SHARE_SIZE);
    bool right = make_key(pairing) && check_tag(pairing, other, message->data + CPACE_SHARE_SIZE);
    CodeState state = code_finish_try(&pairing->code, right, now_ms);
    if (state != CODE_APPROVED) {
        refuse(pairing, state);
        return true;
    }
    CpaceTag tag = cpace_make_tag(&pairing->key, session_id(pairing), &pairing->messages.requester);
    pairing->state = PAIRING_APPROVED;
    send_parts(pairing, APPROVED, (CpaceBytes){tag.bytes, sizeof tag.bytes}, (CpaceBytes){0});
    return true;
}

// Adds how many seconds the code works to the end of the request.
static void add_ttl(NetDatagram *request, int seconds)
{
    request->data[request->size++] = (unsigned char)(seconds >> 8);
    request->data[request->size++] = (unsigned char)(seconds & 0xFF);
}

// Reads what add_ttl added. 0 if it is missing or longer than any code may work.
static int read_ttl(const NetDatagram *request)
{
    if (request->size < TTL_SIZE) {
        return 0;
    }
    const unsigned char *end = request->data + request->size;
    int seconds = end[-2] << 8 | end[-1];
    return seconds <= CODE_TTL_MAX_SECONDS ? seconds : 0;
}

// Responder: a request came. Shows who asks; the name is cleaned while reading.
static bool on_request(Pairing *pairing, const ChannelMessage *message, int64_t now_ms)
{
    pairing->request.size = message->size;
    memcpy(pairing->request.data, message->data, message->size);
    int ttl_seconds = read_ttl(&pairing->request);
    if (pairing->state != PAIRING_WAITING || ttl_seconds == 0) {
        return false;
    }
    NetDatagram without_ttl = pairing->request;
    without_ttl.size -= TTL_SIZE;
    DiscoveryMessage request;
    if (!discovery_message_read(&request, &without_ttl)) {
        return false;
    }
    pairing->other = request.device;
    // The requester also says when its code expires. This is for when it disappears.
    pairing->code.expires_ms = now_ms + (int64_t)ttl_seconds * 1000;
    pairing->state = PAIRING_ASKING;
    return true;
}

// Responder: the requester says that the code was right, and must prove it too.
static bool on_approved(Pairing *pairing, const ChannelMessage *message)
{
    if (pairing->state != PAIRING_CHECKING || !pairing->proof_sent ||
        message->size != CPACE_TAG_SIZE ||
        !check_tag(pairing, &pairing->messages.requester, message->data)) {
        return false;
    }
    pairing->state = PAIRING_APPROVED;
    return true;
}

// Responder: the code was wrong, or it no longer works.
static bool on_refused(Pairing *pairing, const ChannelMessage *message)
{
    // Without a request before it, the user would not see who asks.
    bool checking = pairing->state == PAIRING_CHECKING;
    if (message->size != 1 || (!checking && pairing->state != PAIRING_ASKING)) {
        return false;
    }
    switch (message->data[0]) {
    case CODE_OPEN:
        if (!checking) {
            return false;
        }
        pairing->wrong_code = true;
        pairing->state = PAIRING_ASKING;
        return true;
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
static bool handle(Pairing *pairing, const ChannelMessage *message, int64_t now_ms)
{
    if (pairing->role == CPACE_REQUESTER) {
        switch (message->kind) {
        case TRY:
            return on_try(pairing, message, now_ms);
        case PROOF:
            return on_proof(pairing, message, now_ms);
        case REJECTED:
            pairing->state = PAIRING_REJECTED;
            return true;
        default:
            return false;
        }
    }
    switch (message->kind) {
    case REQUEST:
        return on_request(pairing, message, now_ms);
    case SHARE:
        return on_share(pairing, message);
    case APPROVED:
        return on_approved(pairing, message);
    case REFUSED:
        return on_refused(pairing, message);
    default:
        return false;
    }
}

// Tells whether the pairing still goes on.
static bool is_running(const Pairing *pairing)
{
    return pairing->state >= PAIRING_WAITING && pairing->state <= PAIRING_CHECKING;
}

// Ends the pairing if its time is over.
static void check_time(Pairing *pairing, int64_t now_ms)
{
    bool expired = now_ms >= pairing->code.expires_ms;
    if (pairing->role == CPACE_REQUESTER) {
        if (expired) {
            refuse(pairing, CODE_EXPIRED);
        }
        return;
    }
    // The responder's user may take as long as the code works. The requester must answer sooner.
    if (pairing->state == PAIRING_ASKING) {
        pairing->state = expired ? PAIRING_EXPIRED : PAIRING_ASKING;
    } else if (now_ms >= pairing->answer_by_ms) {
        pairing->state = PAIRING_FAILED;
    }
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
    add_ttl(&out->request, rules->ttl_seconds);
    send_parts(out, REQUEST, (CpaceBytes){out->request.data, out->request.size}, (CpaceBytes){0});
    return out->state != PAIRING_FAILED;
}

void pairing_respond(Pairing *out, const PairingLink *link, int64_t now_ms)
{
    start(out, link, CPACE_RESPONDER);
    out->answer_by_ms = now_ms + PAIRING_ANSWER_MS;
}

bool pairing_try_code(Pairing *pairing, const char *digits, int64_t now_ms)
{
    // Says who we are in the same way as the request does.
    DiscoveryMessage self = {DISCOVERY_ANSWER, DISCOVERY_RECEIVER, pairing->self};
    NetDatagram announcement;
    if (pairing->state != PAIRING_ASKING || strlen(digits) != CODE_LENGTH ||
        strspn(digits, "0123456789") != CODE_LENGTH || sodium_init() < 0 ||
        !discovery_message_write(&announcement, &self)) {
        return false;
    }
    memcpy(pairing->code.digits, digits, CODE_LENGTH + 1);
    randombytes_buf(pairing->session_id, PAIRING_RANDOM_SIZE);
    pairing->wrong_code = false;
    pairing->proof_sent = false;
    pairing->state = PAIRING_CHECKING;
    pairing->answer_by_ms = now_ms + PAIRING_ANSWER_MS;
    send_parts(pairing, TRY, (CpaceBytes){pairing->session_id, PAIRING_RANDOM_SIZE},
               (CpaceBytes){announcement.data, announcement.size});
    return true;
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
        if (result != NET_OK || !handle(pairing, &message, now_ms)) {
            pairing->state = PAIRING_FAILED;
        }
    }
    if (is_running(pairing)) {
        check_time(pairing, now_ms);
    }
    if (channel_flush(&pairing->channel) != NET_OK && is_running(pairing)) {
        pairing->state = PAIRING_FAILED;
    }
}

void pairing_close(Pairing *pairing)
{
    if (pairing->state == PAIRING_CLOSED) {
        return;
    }
    channel_close(&pairing->channel);
    sodium_memzero(pairing, sizeof *pairing);
}
