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
    pairing_respond(&pair.responder, &(PairingLink){.socket = sockets.b, .self = responder});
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

static void check_states(const Pair *pair, PairingState expected)
{
    CHECK(pair->requester.state == expected);
    CHECK(pair->responder.state == expected);
}

static void test_expired(void)
{
    Pair *pair = start(DESKTOP);
    run_while(pair, PAIRING_ASKING, 60000);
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

static void test_broken_link(void)
{
    // The requester goes away.
    Pair *pair = start(DESKTOP);
    pairing_close(&pair->requester);
    wait_ready(pair->responder.channel.socket, false);
    pairing_update(&pair->responder, 0);
    CHECK(pair->responder.state == PAIRING_FAILED);
    pairing_close(&pair->responder);

    // The requester gets a message that only a requester may send.
    pair = start(DESKTOP);
    static const ChannelMessage wrong = {.kind = 1};
    CHECK(channel_send(&pair->responder.channel, &wrong) == NET_OK);
    wait_ready(pair->requester.channel.socket, false);
    pairing_update(&pair->requester, 0);
    CHECK(pair->requester.state == PAIRING_FAILED);
    stop(pair);
}

int main(void)
{
    CHECK(net_start());
    test_expired();
    test_reject();
    test_broken_link();
    net_stop();
    return 0;
}
