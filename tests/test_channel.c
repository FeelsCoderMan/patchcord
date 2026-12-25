#include "tcp_pair.h"
#include "transport/channel.h"

#include <string.h>

// Waits for the next whole message.
static NetResult receive(Channel *channel, ChannelMessage *out)
{
    NetResult result = channel_receive(channel, out);
    while (result == NET_AGAIN) {
        wait_ready(channel->socket, false);
        result = channel_receive(channel, out);
    }
    return result;
}

// Makes a message whose size and bytes depend on the number.
static ChannelMessage numbered(int number)
{
    ChannelMessage message = {.kind = (unsigned char)number};
    message.size = (size_t)(number * 37) % (CHANNEL_DATA_SIZE + 1);
    memset(message.data, number & 0xFF, message.size);
    return message;
}

static void check_same(const ChannelMessage *a, const ChannelMessage *b)
{
    CHECK(a->kind == b->kind && a->size == b->size);
    CHECK(memcmp(a->data, b->data, a->size) == 0);
}

// Sends far more than fits at once, so that messages wait in line and arrive in parts.
static void test_many(void)
{
    enum { COUNT = 20000 };
    TcpPair pair = tcp_pair();
    static Channel a, b;
    channel_open(&a, pair.a);
    channel_open(&b, pair.b);
    bool waited = false;
    int sent = 0;
    for (int received = 0; received < COUNT;) {
        while (sent < COUNT) {
            ChannelMessage message = numbered(sent);
            NetResult result = channel_send(&a, &message);
            if (result == NET_AGAIN) {
                waited = true;
                break;
            }
            CHECK(result == NET_OK);
            sent++;
        }
        CHECK(channel_flush(&a) == NET_OK);
        ChannelMessage message;
        CHECK(receive(&b, &message) == NET_OK);
        ChannelMessage expected = numbered(received++);
        check_same(&message, &expected);
    }
    CHECK(waited);
    channel_close(&a);
    ChannelMessage message;
    CHECK(receive(&b, &message) == NET_CLOSED);
    channel_close(&b);
}

static void test_too_big(void)
{
    TcpPair pair = tcp_pair();
    static Channel b;
    channel_open(&b, pair.b);
    static ChannelMessage message = {.size = CHANNEL_DATA_SIZE + 1};
    CHECK(channel_send(&b, &message) == NET_ERROR);

    // Another program claims to send 65535 bytes.
    NetOutput output = {.data = "\xFF\xFF\x01", .size = 3};
    CHECK(net_tcp_send(pair.a, &output) == NET_OK && output.sent == 3);
    CHECK(receive(&b, &message) == NET_ERROR);
    net_close(pair.a);
    channel_close(&b);
}

int main(void)
{
    CHECK(net_start());
    test_many();
    test_too_big();
    net_stop();
    return 0;
}
