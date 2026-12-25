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
    CHECK(connection_open(&connection, &pairing));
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
    NetResult result = connection_receive(connection, out);
    while (result == NET_AGAIN) {
        wait_ready(connection->channel.socket, false);
        result = connection_receive(connection, out);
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
        ChannelMessage message = {.kind = (unsigned char)size, .size = size};
        memset(message.data, (int)(size & 0xFF), size);
        check_arrives(&a, &b, &message);
        check_arrives(&b, &a, &message);
    }
    ChannelMessage too_big = {.size = CONNECTION_DATA_SIZE + 1};
    CHECK(connection_send(&a, &too_big) == NET_ERROR);
    check_arrives(&a, &b, &HELLO);
    connection_close(&a);
    ChannelMessage message;
    CHECK(receive(&b, &message) == NET_CLOSED);
    connection_close(&b);
}

// Fills the line until a message is not taken, then checks that no message is lost.
static void test_full_line(void)
{
    TcpPair pair = tcp_pair();
    Connection a = open_connection(pair.a, CPACE_REQUESTER, 1);
    Connection b = open_connection(pair.b, CPACE_RESPONDER, 1);
    ChannelMessage message = {.size = CONNECTION_DATA_SIZE};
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

static void test_attacks(void)
{
    // The attacker cannot see the text or the kind, or that two messages are the same.
    Attack *attack = start_attack();
    ChannelMessage first = catch_hello(attack);
    ChannelMessage second = catch_hello(attack);
    CHECK(first.kind != HELLO.kind);
    CHECK(memcmp(first.data + 1, HELLO.data, HELLO.size) != 0);
    CHECK(memcmp(first.data, second.data, first.size) != 0);

    // Leaving out the first message, sending one back, and repeating one.
    CHECK(deliver(&attack->to_responder, &second, &attack->responder) == NET_ERROR);
    CHECK(deliver(&attack->to_requester, &first, &attack->requester) == NET_ERROR);
    CHECK(deliver(&attack->to_responder, &first, &attack->responder) == NET_OK);
    CHECK(deliver(&attack->to_responder, &first, &attack->responder) == NET_ERROR);
    stop_attack(attack);

    // Changing any byte.
    attack = start_attack();
    first = catch_hello(attack);
    for (size_t i = 0; i < first.size; i++) {
        ChannelMessage changed = first;
        changed.data[i] ^= 1;
        CHECK(deliver(&attack->to_responder, &changed, &attack->responder) == NET_ERROR);
    }
    // Messages that are too short, or not encrypted at all.
    ChannelMessage empty = {.kind = first.kind};
    CHECK(deliver(&attack->to_responder, &empty, &attack->responder) == NET_ERROR);
    CHECK(deliver(&attack->to_responder, &HELLO, &attack->responder) == NET_ERROR);
    stop_attack(attack);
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
    CHECK(!connection_open(&a, &pairing));
}

int main(void)
{
    CHECK(net_start());
    test_both_ways();
    test_full_line();
    test_attacks();
    test_wrong_key();
    net_stop();
    return 0;
}
