#include "session/connection.h"
#include "tcp_pair.h"

#include <sodium.h>
#include <string.h>

static const ChannelMessage HELLO = {.kind = 7, .size = 12, .data = "hello laptop"};

// Two connections with an attacker between them, who can read and change everything.
typedef struct {
    Connection requester;
    Connection responder;
    Channel to_requester;
    Channel to_responder;
} Attack;

// Opens a connection as if the right code was typed. The key only depends on the number.
static Connection open_connection(NetSocket socket, CpaceRole role, int key)
{
    Pairing pairing = {.state = PAIRING_APPROVED, .role = role, .other = {.id = 5}};
    channel_open(&pairing.channel, socket);
    memset(pairing.key.bytes, key, sizeof pairing.key.bytes);
    Connection connection;
    CHECK(connection_open(&connection, &pairing, 0));
    CHECK(connection.other.id == 5);
    CHECK(sodium_is_zero((const unsigned char *)&pairing.key, sizeof pairing.key));
    return connection;
}

static Attack *start_attack(void)
{
    static Attack attack;
    TcpPair left = tcp_pair();
    TcpPair right = tcp_pair();
    attack.requester = open_connection(left.a, CPACE_REQUESTER, 1);
    attack.responder = open_connection(right.a, CPACE_RESPONDER, 1);
    channel_open(&attack.to_requester, left.b);
    channel_open(&attack.to_responder, right.b);
    return &attack;
}

static void stop_attack(Attack *attack)
{
    connection_close(&attack->requester);
    connection_close(&attack->responder);
    channel_close(&attack->to_requester);
    channel_close(&attack->to_responder);
}

// Lets the requester send HELLO and catches it before the responder gets it.
static ChannelMessage catch_hello(Attack *attack)
{
    ChannelMessage caught;
    CHECK(connection_send(&attack->requester, &HELLO) == NET_OK);
    wait_ready(attack->to_requester.socket, false);
    CHECK(channel_receive(&attack->to_requester, &caught) == NET_OK);
    return caught;
}

static NetResult receive(Connection *connection, ChannelMessage *out)
{
    NetResult result = connection_receive(connection, out, 0);
    while (result == NET_AGAIN) {
        wait_ready(connection->channel.socket, false);
        result = connection_receive(connection, out, 0);
    }
    return result;
}

// Gives a caught message to a device and tells what the device makes of it.
static NetResult deliver(Channel *channel, const ChannelMessage *caught, Connection *to)
{
    ChannelMessage message;
    CHECK(channel_send(channel, caught) == NET_OK);
    return receive(to, &message);
}

// Sends one message and checks that it arrives unchanged.
static void check_arrives(Connection *from, Connection *to, const ChannelMessage *message)
{
    ChannelMessage received;
    CHECK(connection_send(from, message) == NET_OK);
    CHECK(receive(to, &received) == NET_OK);
    CHECK(received.kind == message->kind && received.size == message->size);
    CHECK(memcmp(received.data, message->data, message->size) == 0);
}

static void test_both_ways(void)
{
    TcpPair pair = tcp_pair();
    Connection a = open_connection(pair.a, CPACE_REQUESTER, 1);
    Connection b = open_connection(pair.b, CPACE_RESPONDER, 1);
    for (size_t size = 0; size <= CONNECTION_DATA_SIZE; size++) {
        size_t kind = CONNECTION_FIRST_KIND + size % 200;
        ChannelMessage message = {.kind = (unsigned char)kind, .size = size};
        memset(message.data, (int)(size & 0xFF), size);
        check_arrives(&a, &b, &message);
        check_arrives(&b, &a, &message);
    }
    ChannelMessage too_big = {.kind = HELLO.kind, .size = CONNECTION_DATA_SIZE + 1};
    CHECK(connection_send(&a, &too_big) == NET_ERROR);
    ChannelMessage taken_kind = {.kind = CONNECTION_FIRST_KIND - 1};
    CHECK(connection_send(&a, &taken_kind) == NET_ERROR);
    check_arrives(&a, &b, &HELLO);
    connection_close(&a);
    connection_close(&b);
}

// Fills the line until a message is not taken, then checks that no message is lost.
static void test_full_line(void)
{
    TcpPair pair = tcp_pair();
    Connection a = open_connection(pair.a, CPACE_REQUESTER, 1);
    Connection b = open_connection(pair.b, CPACE_RESPONDER, 1);
    ChannelMessage message = {.kind = HELLO.kind, .size = CONNECTION_DATA_SIZE};
    int sent = 0;
    while (connection_send(&a, &message) == NET_OK) {
        message.data[0] = (unsigned char)++sent;
    }
    for (int i = 0; i < sent; i++) {
        CHECK(channel_flush(&a.channel) == NET_OK);
        CHECK(receive(&b, &message) == NET_OK);
        CHECK(message.data[0] == (unsigned char)i);
    }
    check_arrives(&a, &b, &HELLO);
    connection_close(&a);
    connection_close(&b);
}

// Checks that a message ends the connection for the requester or the responder.
static void check_refused(Attack *attack, CpaceRole role, const ChannelMessage *message)
{
    bool requester = role == CPACE_REQUESTER;
    Connection *to = requester ? &attack->requester : &attack->responder;
    CHECK(deliver(requester ? &attack->to_requester : &attack->to_responder, message, to) ==
          NET_ERROR);
    CHECK(to->state == CONNECTION_LOST);
    CHECK(connection_send(to, &HELLO) == NET_CLOSED);
    stop_attack(attack);
}

static void test_attacks(void)
{
    // The attacker cannot see the text or the kind, or that two messages are the same.
    Attack *attack = start_attack();
    ChannelMessage first = catch_hello(attack);
    ChannelMessage second = catch_hello(attack);
    CHECK(first.kind != HELLO.kind);
    CHECK(memcmp(first.data + 1, HELLO.data, HELLO.size) != 0);
    CHECK(memcmp(first.data, second.data, first.size) != 0);

    // Repeating a message. The keys are the same in every attack here, so first stays valid.
    CHECK(deliver(&attack->to_responder, &first, &attack->responder) == NET_OK);
    check_refused(attack, CPACE_RESPONDER, &first);
    // Leaving out the first message, and sending one back.
    check_refused(start_attack(), CPACE_RESPONDER, &second);
    check_refused(start_attack(), CPACE_REQUESTER, &first);
    // Changing any byte.
    for (size_t i = 0; i < first.size; i++) {
        ChannelMessage changed = first;
        changed.data[i] ^= 1;
        check_refused(start_attack(), CPACE_RESPONDER, &changed);
    }
    // Messages that are too short, or not encrypted at all.
    check_refused(start_attack(), CPACE_RESPONDER, &(ChannelMessage){.kind = first.kind});
    check_refused(start_attack(), CPACE_RESPONDER, &HELLO);
}

// The other device closes the connection, or its link breaks without a goodbye.
static void test_disconnects(void)
{
    ChannelMessage message;
    TcpPair pair = tcp_pair();
    Connection a = open_connection(pair.a, CPACE_REQUESTER, 1);
    Connection b = open_connection(pair.b, CPACE_RESPONDER, 1);
    CHECK(connection_send(&a, &HELLO) == NET_OK);
    connection_close(&a);
    CHECK(receive(&b, &message) == NET_OK); // What came before the goodbye still arrives.
    CHECK(receive(&b, &message) == NET_CLOSED);
    CHECK(b.state == CONNECTION_ENDED);
    connection_close(&b);
    connection_close(&b); // Closing twice must not close a socket that someone else uses.
    CHECK(b.state == CONNECTION_CLOSED);
    CHECK(connection_send(&b, &HELLO) == NET_CLOSED);

    pair = tcp_pair();
    b = open_connection(pair.b, CPACE_RESPONDER, 1);
    net_close(pair.a);
    CHECK(receive(&b, &message) == NET_CLOSED);
    CHECK(b.state == CONNECTION_LOST);
    connection_close(&b);
}

// Ends a connection while its line is full and it has not read everything. Nothing may be lost.
static void test_end(void)
{
    TcpPair pair = tcp_pair();
    Connection a = open_connection(pair.a, CPACE_REQUESTER, 1);
    Connection b = open_connection(pair.b, CPACE_RESPONDER, 1);
    CHECK(connection_send(&b, &HELLO) == NET_OK);
    ChannelMessage message = {.kind = HELLO.kind, .size = CONNECTION_DATA_SIZE};
    int sent = 0;
    while (connection_send(&a, &message) == NET_OK) {
        sent++;
    }
    connection_end(&a);
    CHECK(connection_send(&a, &HELLO) == NET_CLOSED);
    int received = 0;
    while (b.state == CONNECTION_OPEN) {
        connection_update(&a, 0);
        CHECK(a.state == CONNECTION_ENDING);
        received += connection_receive(&b, &message, 0) == NET_OK;
    }
    CHECK(received == sent && b.state == CONNECTION_ENDED);
    connection_close(&b);
    wait_ready(a.channel.socket, false);
    connection_update(&a, 0);
    CHECK(a.state == CONNECTION_ENDED);
    connection_close(&a);
}

// Both users end the connection at the same moment, or the other device no longer answers.
static void test_end_together(void)
{
    TcpPair pair = tcp_pair();
    Connection a = open_connection(pair.a, CPACE_REQUESTER, 1);
    Connection b = open_connection(pair.b, CPACE_RESPONDER, 1);
    connection_end(&a);
    connection_end(&b);
    connection_update(&a, 0);
    wait_ready(b.channel.socket, false);
    connection_update(&b, 0);
    wait_ready(a.channel.socket, false);
    connection_update(&a, 0);
    CHECK(a.state == CONNECTION_ENDED && b.state == CONNECTION_ENDED);
    connection_close(&a);
    connection_close(&b);

    pair = tcp_pair();
    a = open_connection(pair.a, CPACE_REQUESTER, 1);
    connection_end(&a);
    connection_update(&a, CONNECTION_TIMEOUT_MS - 1);
    CHECK(a.state == CONNECTION_ENDING);
    connection_update(&a, CONNECTION_TIMEOUT_MS);
    CHECK(a.state == CONNECTION_LOST);
    connection_close(&a);
    net_close(pair.b);
}

// The other device keeps talking, but never says goodbye.
static void test_end_ignored(void)
{
    TcpPair pair = tcp_pair();
    Connection a = open_connection(pair.a, CPACE_REQUESTER, 1);
    Connection b = open_connection(pair.b, CPACE_RESPONDER, 1);
    connection_end(&a);
    for (int64_t now_ms = 0; now_ms < CONNECTION_TIMEOUT_MS; now_ms += 1000) {
        CHECK(connection_send(&b, &HELLO) == NET_OK);
        wait_ready(a.channel.socket, false);
        connection_update(&a, now_ms);
        CHECK(a.state == CONNECTION_ENDING);
    }
    connection_update(&a, CONNECTION_TIMEOUT_MS);
    CHECK(a.state == CONNECTION_LOST);
    connection_close(&a);
    connection_close(&b);
}

// The other device goes silent, for example because its cable was pulled out.
static void test_silence(void)
{
    ChannelMessage message;
    TcpPair pair = tcp_pair();
    Connection a = open_connection(pair.a, CPACE_REQUESTER, 1);
    Connection b = open_connection(pair.b, CPACE_RESPONDER, 1);
    // Nothing is sent early, and one sign of life when it is time.
    connection_update(&a, CONNECTION_ALIVE_EVERY_MS - 1);
    CHECK(a.sending.count == 0);
    connection_update(&a, CONNECTION_ALIVE_EVERY_MS);
    connection_update(&a, CONNECTION_ALIVE_EVERY_MS);
    CHECK(a.sending.count == 1);

    // It arrives without showing up as a message, and the time starts again.
    wait_ready(b.channel.socket, false);
    CHECK(connection_receive(&b, &message, CONNECTION_ALIVE_EVERY_MS) == NET_AGAIN);
    connection_update(&b, CONNECTION_ALIVE_EVERY_MS + CONNECTION_TIMEOUT_MS - 1);
    CHECK(b.state == CONNECTION_OPEN);
    connection_update(&b, CONNECTION_ALIVE_EVERY_MS + CONNECTION_TIMEOUT_MS);
    CHECK(b.state == CONNECTION_LOST);

    // A device that only receives shows that it is there, even if it never gets to update.
    CHECK(connection_receive(&a, &message, (int64_t)2 * CONNECTION_ALIVE_EVERY_MS) == NET_AGAIN);
    CHECK(a.sending.count == 2);
    connection_close(&a);
    connection_close(&b);
}

// The other device sends signs of life without a pause. They must not keep this one from the rest
// of its work.
static void test_flood(void)
{
    static const int flood = 1000;
    ChannelMessage message;
    TcpPair pair = tcp_pair();
    Connection a = open_connection(pair.a, CPACE_REQUESTER, 1);
    Connection b = open_connection(pair.b, CPACE_RESPONDER, 1);
    for (int i = 0; i < flood; i++) {
        a.next_alive_ms = 0;
        connection_update(&a, 0);
    }
    wait_ready(b.channel.socket, false);
    CHECK(connection_receive(&b, &message, 0) == NET_AGAIN);
    CHECK(b.receiving.count > 0 && b.receiving.count < (uint64_t)flood);

    // The rest is not lost.
    CHECK(connection_send(&a, &HELLO) == NET_OK);
    CHECK(receive(&b, &message) == NET_OK && message.kind == HELLO.kind);
    connection_close(&a);
    connection_close(&b);
}

static void test_wrong_key(void)
{
    TcpPair pair = tcp_pair();
    Connection a = open_connection(pair.a, CPACE_REQUESTER, 1);
    Connection b = open_connection(pair.b, CPACE_RESPONDER, 2);
    ChannelMessage message;
    CHECK(connection_send(&a, &HELLO) == NET_OK);
    CHECK(receive(&b, &message) == NET_ERROR);
    connection_close(&a);
    connection_close(&b);

    // No approval, no connection.
    Pairing pairing = {.state = PAIRING_CHECKING};
    CHECK(!connection_open(&a, &pairing, 0));
}

int main(void)
{
    CHECK(net_start());
    test_both_ways();
    test_full_line();
    test_attacks();
    test_wrong_key();
    test_disconnects();
    test_end();
    test_end_together();
    test_end_ignored();
    test_silence();
    test_flood();
    net_stop();
    return 0;
}
