#include "session/pairing.h"
#include "tcp_pair.h"

#include <string.h>

static const CodeRules RULES = {.ttl_seconds = 60, .max_attempts = 3};
static const Device LAPTOP = {.id = 1, .name = "laptop"};
static const Device DESKTOP = {.id = 2, .name = "desktop"};

typedef struct {
    Pairing requester;
    Pairing responder;
} Pair;

// Lets both sides work until the responder no longer has this state.
static void run_while(Pair *pair, PairingState state, int64_t now_ms)
{
    for (int i = 0; i < 1000 && pair->responder.state == state; i++) {
        pairing_update(&pair->requester, now_ms);
        pairing_update(&pair->responder, now_ms);
        NetWaitItem item = {.socket = pair->responder.channel.socket, .want_read = true};
        net_wait(&item, 1, 5);
    }
    CHECK(pair->responder.state != state);
    pairing_update(&pair->requester, now_ms);
}

// Starts a request from the laptop to a device, up to the moment where the user must type.
static Pair *start(Device responder)
{
    static Pair pair;
    TcpPair sockets = tcp_pair();
    CHECK(pairing_request(&pair.requester, &(PairingLink){sockets.a, LAPTOP, DESKTOP}, &RULES, 0));
    pairing_respond(&pair.responder, &(PairingLink){.socket = sockets.b, .self = responder}, 0);
    run_while(&pair, PAIRING_WAITING, 0);
    CHECK(pair.responder.state == PAIRING_ASKING);
    CHECK(pair.responder.other.id == LAPTOP.id);
    CHECK(strcmp(pair.responder.other.name, "laptop") == 0);
    return &pair;
}

static void stop(Pair *pair)
{
    pairing_close(&pair->requester);
    pairing_close(&pair->responder);
}

// Types a code and waits for the result on the responder.
static void type_code(Pair *pair, const char *digits)
{
    CHECK(pairing_try_code(&pair->responder, digits, 0));
    run_while(pair, PAIRING_CHECKING, 0);
}

// Types a code that is wrong by one digit.
static void type_wrong_code(Pair *pair)
{
    char digits[CODE_LENGTH + 1];
    memcpy(digits, pair->requester.code.digits, sizeof digits);
    digits[5] = digits[5] == '9' ? '0' : (char)(digits[5] + 1);
    type_code(pair, digits);
}

static void check_states(const Pair *pair, PairingState expected)
{
    CHECK(pair->requester.state == expected);
    CHECK(pair->responder.state == expected);
}

static void test_right_code(void)
{
    Pair *pair = start(DESKTOP);
    CHECK(!pairing_try_code(&pair->responder, "12345", 0));
    CHECK(!pairing_try_code(&pair->responder, "12345a", 0));
    CHECK(!pairing_try_code(&pair->responder, "1234567", 0));

    type_wrong_code(pair);
    CHECK(pair->responder.state == PAIRING_ASKING && pair->responder.wrong_code);
    CHECK(pair->requester.state == PAIRING_WAITING);

    type_code(pair, pair->requester.code.digits);
    check_states(pair, PAIRING_APPROVED);
    CHECK(memcmp(&pair->requester.key, &pair->responder.key, sizeof(CpaceKey)) == 0);
    stop(pair);
}

// The user typed an address, so the requester does not know which device is there.
static void test_unknown_device(void)
{
    static Pair pair;
    TcpPair sockets = tcp_pair();
    PairingLink link = {.socket = sockets.a, .self = LAPTOP};
    CHECK(pairing_request(&pair.requester, &link, &RULES, 0));
    pairing_respond(&pair.responder, &(PairingLink){.socket = sockets.b, .self = DESKTOP}, 0);
    run_while(&pair, PAIRING_WAITING, 0);
    type_wrong_code(&pair);
    CHECK(pair.responder.state == PAIRING_ASKING && pair.responder.wrong_code);
    type_code(&pair, pair.requester.code.digits);
    check_states(&pair, PAIRING_APPROVED);
    CHECK(pair.requester.other.id == DESKTOP.id);
    CHECK(strcmp(pair.requester.other.name, "desktop") == 0);
    stop(&pair);

    // It does not say who it is.
    Pair *silent = start(DESKTOP);
    static const ChannelMessage nameless = {.kind = 2, .size = PAIRING_RANDOM_SIZE};
    CHECK(channel_send(&silent->responder.channel, &nameless) == NET_OK);
    wait_ready(silent->requester.channel.socket, false);
    pairing_update(&silent->requester, 0);
    CHECK(silent->requester.state == PAIRING_FAILED);
    stop(silent);
}

static void test_no_tries(void)
{
    Pair *pair = start(DESKTOP);
    for (int i = 0; i < RULES.max_attempts; i++) {
        CHECK(pair->responder.state == PAIRING_ASKING);
        type_wrong_code(pair);
    }
    check_states(pair, PAIRING_NO_TRIES);
    CHECK(!pairing_try_code(&pair->responder, pair->requester.code.digits, 0));
    stop(pair);
}

static void test_expired(void)
{
    Pair *pair = start(DESKTOP);
    run_while(pair, PAIRING_ASKING, 60000);
    check_states(pair, PAIRING_EXPIRED);
    stop(pair);

    // The right code, but too late.
    pair = start(DESKTOP);
    CHECK(pairing_try_code(&pair->responder, pair->requester.code.digits, 59999));
    run_while(pair, PAIRING_CHECKING, 60000);
    check_states(pair, PAIRING_EXPIRED);
    stop(pair);
}

static void test_reject(void)
{
    Pair *pair = start(DESKTOP);
    pairing_reject(&pair->responder);
    wait_ready(pair->requester.channel.socket, false);
    pairing_update(&pair->requester, 0);
    check_states(pair, PAIRING_REJECTED);
    stop(pair);
}

// The right code does not help a device that is not the one the user chose.
static void test_other_device(void)
{
    Pair *pair = start((Device){.id = 3, .name = "desktop"});
    type_code(pair, pair->requester.code.digits);
    CHECK(pair->responder.state == PAIRING_ASKING && pair->responder.wrong_code);
    stop(pair);
}

static void test_broken_link(void)
{
    // The requester goes away.
    Pair *pair = start(DESKTOP);
    pairing_close(&pair->requester);
    wait_ready(pair->responder.channel.socket, false);
    pairing_update(&pair->responder, 0);
    CHECK(pair->responder.state == PAIRING_FAILED);
    pairing_close(&pair->responder);

    // The responder claims to have proof before it started a try.
    pair = start(DESKTOP);
    static const ChannelMessage early = {.kind = 4, .size = CPACE_SHARE_SIZE + CPACE_TAG_SIZE};
    CHECK(channel_send(&pair->responder.channel, &early) == NET_OK);
    wait_ready(pair->requester.channel.socket, false);
    pairing_update(&pair->requester, 0);
    CHECK(pair->requester.state == PAIRING_FAILED);
    stop(pair);
}

// Sends one message as a requester that does not follow the rules.
static void send_as_requester(Pair *pair, const ChannelMessage *message)
{
    CHECK(channel_send(&pair->requester.channel, message) == NET_OK);
    wait_ready(pair->responder.channel.socket, false);
    pairing_update(&pair->responder, 0);
}

// The first part of a request: who asks.
static ChannelMessage request_without_ttl(void)
{
    NetDatagram datagram;
    CHECK(discovery_message_write(&datagram,
                                  &(DiscoveryMessage){DISCOVERY_ASK, DISCOVERY_RECEIVER, LAPTOP}));
    ChannelMessage request = {.kind = 1, .size = datagram.size};
    memcpy(request.data, datagram.data, datagram.size);
    return request;
}

// REFUSED with CODE_OPEN means "wrong code, try again". It must not replace the request, and it
// must not come before the user typed a code.
static void test_bad_messages(void)
{
    static const ChannelMessage try_again = {.kind = 6, .size = 1, .data = {CODE_OPEN}};
    static Pair pair;
    TcpPair sockets = tcp_pair();
    channel_open(&pair.requester.channel, sockets.a);
    pairing_respond(&pair.responder, &(PairingLink){.socket = sockets.b, .self = DESKTOP}, 0);
    send_as_requester(&pair, &try_again);
    CHECK(pair.responder.state == PAIRING_FAILED);
    pairing_close(&pair.responder);
    net_close(sockets.a);

    // A request that does not say how long the code works, or too long.
    static const unsigned char too_long[] = {(CODE_TTL_MAX_SECONDS + 1) >> 8,
                                             (CODE_TTL_MAX_SECONDS + 1) & 0xFF};
    for (size_t size = 0; size <= sizeof too_long; size += sizeof too_long) {
        sockets = tcp_pair();
        channel_open(&pair.requester.channel, sockets.a);
        pairing_respond(&pair.responder, &(PairingLink){.socket = sockets.b, .self = DESKTOP}, 0);
        ChannelMessage request = request_without_ttl();
        memcpy(request.data + request.size, too_long, size);
        request.size += size;
        send_as_requester(&pair, &request);
        CHECK(pair.responder.state == PAIRING_FAILED);
        pairing_close(&pair.responder);
        net_close(sockets.a);
    }

    Pair *asked = start(DESKTOP);
    send_as_requester(asked, &try_again);
    CHECK(asked->responder.state == PAIRING_FAILED);
    stop(asked);
}

// Checks that a silent requester ends the pairing at this time and not before.
static void check_ends(Pairing *responder, int64_t end_ms, PairingState expected)
{
    PairingState before = responder->state;
    pairing_update(responder, end_ms - 1);
    CHECK(responder->state == before);
    pairing_update(responder, end_ms);
    CHECK(responder->state == expected);
}

static void test_silent_requester(void)
{
    // It connects and never says anything.
    TcpPair sockets = tcp_pair();
    Pairing responder;
    pairing_respond(&responder, &(PairingLink){.socket = sockets.b, .self = DESKTOP}, 0);
    check_ends(&responder, PAIRING_ANSWER_MS, PAIRING_FAILED);
    pairing_close(&responder);
    pairing_close(&responder); // Closing twice must not close a socket that someone else uses.
    CHECK(responder.state == PAIRING_CLOSED);
    net_close(sockets.a);

    // It disappears while the user looks at the prompt.
    Pair *pair = start(DESKTOP);
    check_ends(&pair->responder, (int64_t)RULES.ttl_seconds * 1000, PAIRING_EXPIRED);
    stop(pair);

    // It disappears after the user typed the code.
    pair = start(DESKTOP);
    CHECK(pairing_try_code(&pair->responder, "123456", 5000));
    check_ends(&pair->responder, 5000 + PAIRING_ANSWER_MS, PAIRING_FAILED);
    stop(pair);
}

int main(void)
{
    CHECK(net_start());
    test_right_code();
    test_unknown_device();
    test_no_tries();
    test_expired();
    test_reject();
    test_other_device();
    test_broken_link();
    test_bad_messages();
    test_silent_requester();
    net_stop();
    return 0;
}
