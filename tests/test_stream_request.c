#include "platform/clock.h"
#include "session/message_kind.h"
#include "session/stream_request.h"
#include "tcp_pair.h"

#include <string.h>

static const CodeRules RULES = {.ttl_seconds = 60, .max_attempts = 2};
static const VideoFrame FRAME = {.data = "a frame", .size = 8, .is_key = true};

typedef struct {
    Connection connection;
    StreamRequests streams;
    int frames; // How many arrived.
} Side;

typedef struct {
    Side a;
    Side b;
} Pair;

static void open_side(Side *out, NetSocket socket, CpaceRole role)
{
    Pairing pairing = {.state = PAIRING_APPROVED, .role = role};
    channel_open(&pairing.channel, socket);
    *out = (Side){0};
    CHECK(connection_open(&out->connection, &pairing, 0));
}

static Pair *start_pair(void)
{
    static Pair pair;
    TcpPair sockets = tcp_pair();
    open_side(&pair.a, sockets.a, CPACE_REQUESTER);
    open_side(&pair.b, sockets.b, CPACE_RESPONDER);
    return &pair;
}

static void stop_pair(Pair *pair)
{
    stream_requests_clear(&pair->a.streams);
    stream_requests_clear(&pair->b.streams);
    connection_close(&pair->a.connection);
    connection_close(&pair->b.connection);
}

static void update(Side *side, int64_t now_ms)
{
    stream_request_update(&side->streams.sending, &side->connection, now_ms);
    stream_request_update(&side->streams.receiving, &side->connection, now_ms);
    ChannelMessage message;
    while (connection_receive(&side->connection, &message, now_ms) == NET_OK) {
        VideoFrame frame;
        CHECK(stream_requests_is_message(&message));
        VideoReceiveResult result = stream_requests_receive(&side->streams, &message, now_ms,
                                                            &frame);
        CHECK(result != VIDEO_RECEIVE_INVALID);
        if (result == VIDEO_RECEIVE_FRAME) {
            CHECK(frame.size == FRAME.size && memcmp(frame.data, FRAME.data, frame.size) == 0);
            video_receiver_done(&side->streams.receiving.receiver, true);
            side->frames++;
        }
    }
    channel_flush(&side->connection.channel);
}

// Lets both sides work until a request has this state.
static void run_until(Pair *pair, const StreamRequest *request, StreamRequestState state)
{
    int64_t end = clock_now_ms() + 10000;
    while (request->state != state) {
        CHECK(clock_now_ms() < end);
        update(&pair->a, 0);
        update(&pair->b, 0);
    }
}

// Asks to share the screen of one side, until the other user can decide.
static void ask(Pair *pair, Side *from, Side *to)
{
    CHECK(stream_requests_start(&from->streams, &RULES, 0));
    CHECK(from->streams.sending.state == STREAM_REQUEST_SHOWING_CODE);
    run_until(pair, &to->streams.receiving, STREAM_REQUEST_ASKING);
    CHECK(to->streams.receiving.code.digits[0] == '\0');
}

static void approve(Pair *pair, Side *from, Side *to)
{
    CHECK(stream_request_try_code(&to->streams.receiving, from->streams.sending.code.digits));
    run_until(pair, &to->streams.receiving, STREAM_REQUEST_APPROVED);
    CHECK(from->streams.sending.state == STREAM_REQUEST_APPROVED);
}

static void type_wrong_code(Side *from, Side *to)
{
    char digits[CODE_LENGTH + 1];
    memcpy(digits, from->streams.sending.code.digits, sizeof digits);
    digits[0] = digits[0] == '9' ? '0' : (char)(digits[0] + 1);
    CHECK(stream_request_try_code(&to->streams.receiving, digits));
}

// Sends frames as fast as the other side takes them.
static void send_frames(Pair *pair, Side *from, Side *to, int count)
{
    int64_t end = clock_now_ms() + 10000;
    int before = to->frames;
    int sent = 0;
    while (to->frames < before + count) {
        CHECK(clock_now_ms() < end);
        VideoSender *sender = &from->streams.sending.sender;
        if (sent < count && video_sender_is_ready(sender)) {
            CHECK(video_sender_put(sender, &FRAME));
            CHECK(stream_request_wants_to_send(&from->streams.sending));
            sent++;
        }
        update(&pair->a, 0);
        update(&pair->b, 0);
    }
}

static void test_approve(void)
{
    Pair *pair = start_pair();
    ask(pair, &pair->a, &pair->b);
    CHECK(!stream_requests_start(&pair->b.streams, &RULES, 0)); // Only one device at a time.
    CHECK(!stream_requests_start(&pair->a.streams, &RULES, 0));
    CHECK(!stream_request_try_code(&pair->b.streams.receiving, "12345"));
    CHECK(!stream_request_try_code(&pair->b.streams.receiving, "12345a"));
    type_wrong_code(&pair->a, &pair->b);
    run_until(pair, &pair->b.streams.receiving, STREAM_REQUEST_ASKING);
    CHECK(pair->b.streams.receiving.wrong_code);
    approve(pair, &pair->a, &pair->b);
    send_frames(pair, &pair->a, &pair->b, 20);
    CHECK(!stream_requests_start(&pair->a.streams, &RULES, 0));
    CHECK(!stream_requests_start(&pair->b.streams, &RULES, 0));

    // After it, the other direction works.
    stream_request_end(&pair->a.streams.sending);
    run_until(pair, &pair->b.streams.receiving, STREAM_REQUEST_CANCELLED);
    ask(pair, &pair->b, &pair->a);
    approve(pair, &pair->b, &pair->a);
    send_frames(pair, &pair->b, &pair->a, 20);
    stop_pair(pair);
}

// Each way to end, and that a new stream works after it.
static void test_endings(void)
{
    Pair *pair = start_pair();
    StreamRequest *sending = &pair->a.streams.sending;
    StreamRequest *receiving = &pair->b.streams.receiving;

    ask(pair, &pair->a, &pair->b);
    stream_request_end(receiving);
    CHECK(receiving->state == STREAM_REQUEST_REJECTED);
    run_until(pair, sending, STREAM_REQUEST_REJECTED);

    ask(pair, &pair->a, &pair->b);
    stream_request_end(sending);
    CHECK(sending->state == STREAM_REQUEST_CANCELLED);
    run_until(pair, receiving, STREAM_REQUEST_CANCELLED);

    ask(pair, &pair->a, &pair->b);
    type_wrong_code(&pair->a, &pair->b);
    run_until(pair, receiving, STREAM_REQUEST_ASKING);
    type_wrong_code(&pair->a, &pair->b);
    run_until(pair, receiving, STREAM_REQUEST_NO_TRIES);
    CHECK(sending->state == STREAM_REQUEST_NO_TRIES);

    // The viewer stops while frames are still on their way.
    ask(pair, &pair->a, &pair->b);
    approve(pair, &pair->a, &pair->b);
    send_frames(pair, &pair->a, &pair->b, 5);
    CHECK(video_sender_put(&sending->sender, &FRAME));
    stream_request_end(receiving);
    CHECK(receiving->state == STREAM_REQUEST_STOPPED);
    run_until(pair, sending, STREAM_REQUEST_STOPPED);

    // The sharing side stops in the middle of a frame.
    ask(pair, &pair->a, &pair->b);
    approve(pair, &pair->a, &pair->b);
    CHECK(video_sender_put(&sending->sender, &FRAME));
    stream_request_update(sending, &pair->a.connection, 0);
    stream_request_end(sending);
    run_until(pair, receiving, STREAM_REQUEST_CANCELLED);

    ask(pair, &pair->a, &pair->b);
    approve(pair, &pair->a, &pair->b);
    send_frames(pair, &pair->a, &pair->b, 5);
    stop_pair(pair);
}

// Both users ask before their devices know of each other. The one that goes first stays.
static void test_same_moment(void)
{
    Pair *pair = start_pair();
    pair->a.streams.goes_first = true;
    CHECK(stream_requests_start(&pair->a.streams, &RULES, 0));
    CHECK(stream_requests_start(&pair->b.streams, &RULES, 0));
    stream_request_update(&pair->a.streams.sending, &pair->a.connection, 0);
    stream_request_update(&pair->b.streams.sending, &pair->b.connection, 0);
    run_until(pair, &pair->b.streams.receiving, STREAM_REQUEST_ASKING);
    for (int i = 0; i < 100; i++) { // What was on its way changes nothing.
        update(&pair->a, 0);
        update(&pair->b, 0);
    }
    CHECK(pair->a.streams.sending.state == STREAM_REQUEST_SHOWING_CODE);
    CHECK(pair->a.streams.receiving.state == STREAM_REQUEST_NONE);
    CHECK(pair->b.streams.sending.state == STREAM_REQUEST_CANCELLED);
    approve(pair, &pair->a, &pair->b);
    send_frames(pair, &pair->a, &pair->b, 5);

    // A device that asks although it views our screen is turned away, and the stream goes on.
    ChannelMessage ask = {.kind = MESSAGE_STREAM_ASK, .size = 3, .data = {9, 0, 60}};
    pair->a.streams.goes_first = false;
    CHECK(connection_send(&pair->b.connection, &ask) == NET_OK);
    send_frames(pair, &pair->a, &pair->b, 5);
    CHECK(pair->a.streams.receiving.state == STREAM_REQUEST_NONE);
    stop_pair(pair);
}

static void test_expired(void)
{
    Pair *pair = start_pair();
    ask(pair, &pair->a, &pair->b);
    update(&pair->a, 59999);
    CHECK(pair->a.streams.sending.state == STREAM_REQUEST_SHOWING_CODE);
    update(&pair->a, 60000);
    CHECK(pair->a.streams.sending.state == STREAM_REQUEST_EXPIRED);
    run_until(pair, &pair->b.streams.receiving, STREAM_REQUEST_EXPIRED);
    stop_pair(pair);
}

// Gives one message to a device that has a receiving stream in this state.
static bool accepts(StreamRequestState state, ChannelMessage message)
{
    StreamRequests streams = {.receiving = {.state = state}};
    VideoFrame frame;
    bool valid = stream_requests_receive(&streams, &message, 0, &frame) != VIDEO_RECEIVE_INVALID;
    stream_requests_clear(&streams);
    return valid;
}

// Messages from a device that does not follow the rules.
static void test_bad_messages(void)
{
    // Nobody can show a picture before our user typed the code.
    ChannelMessage start = {.kind = MESSAGE_VIDEO_START, .size = 5, .data = {[3] = 1}};
    CHECK(!accepts(STREAM_REQUEST_ASKING, start));
    CHECK(!accepts(STREAM_REQUEST_CHECKING, start));
    CHECK(accepts(STREAM_REQUEST_APPROVED, start));
    CHECK(accepts(STREAM_REQUEST_STOPPED, start)); // It was on its way, and is ignored.

    ChannelMessage approved = {.kind = MESSAGE_STREAM_APPROVED};
    CHECK(!accepts(STREAM_REQUEST_ASKING, approved));
    StreamRequests streams = {0};
    VideoFrame frame;
    CHECK(stream_requests_receive(&streams, &approved, 0, &frame) == VIDEO_RECEIVE_RUNNING);
    CHECK(streams.receiving.state == STREAM_REQUEST_NONE);

    ChannelMessage ask = {.kind = MESSAGE_STREAM_ASK, .size = 3, .data = {1, 0, 60}};
    CHECK(accepts(STREAM_REQUEST_NONE, ask));
    CHECK(!accepts(STREAM_REQUEST_ASKING, ask));
    CHECK(!accepts(STREAM_REQUEST_APPROVED, ask));
    ask.data[1] = 0xFF; // Longer than any code may work.
    CHECK(!accepts(STREAM_REQUEST_NONE, ask));
    CHECK(!accepts(STREAM_REQUEST_CHECKING, (ChannelMessage){.kind = MESSAGE_STREAM_REFUSED}));
    CHECK(!accepts(STREAM_REQUEST_NONE, (ChannelMessage){.kind = MESSAGE_STREAM_TRY}));
}

int main(void)
{
    CHECK(net_start());
    test_approve();
    test_endings();
    test_same_moment();
    test_expired();
    test_bad_messages();
    net_stop();
    return 0;
}
