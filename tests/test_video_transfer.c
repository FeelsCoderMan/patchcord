#include "session/message_kind.h"
#include "session/video_transfer.h"
#include "tcp_pair.h"

#include <string.h>

#define WIDTH  320
#define HEIGHT 180

static const VideoFormat FORMAT = {.width = WIDTH, .height = HEIGHT, .fps = 30, .kilobits = 2000};

// A stream from one device to the other.
typedef struct {
    Connection from;
    Connection to;
    VideoSender sender;
    VideoReceiver receiver;
} Stream;

// Opens a connection as if the right code was typed.
static Connection open_connection(NetSocket socket, CpaceRole role)
{
    Pairing pairing = {.state = PAIRING_APPROVED, .role = role};
    channel_open(&pairing.channel, socket);
    Connection connection;
    CHECK(connection_open(&connection, &pairing, 0));
    return connection;
}

static Stream *start(void)
{
    static Stream stream;
    TcpPair sockets = tcp_pair();
    stream.from = open_connection(sockets.a, CPACE_REQUESTER);
    stream.to = open_connection(sockets.b, CPACE_RESPONDER);
    return &stream;
}

static void stop(Stream *stream)
{
    video_sender_clear(&stream->sender);
    video_receiver_clear(&stream->receiver);
    connection_close(&stream->from);
    connection_close(&stream->to);
}

// Sends what is ready and waits until the whole frame arrived.
static VideoFrame move_frame(Stream *stream)
{
    VideoFrame frame;
    VideoReceiveResult result = VIDEO_RECEIVE_RUNNING;
    while (result == VIDEO_RECEIVE_RUNNING) {
        video_sender_update(&stream->sender, &stream->from);
        connection_update(&stream->from, 0);
        ChannelMessage message;
        NetResult received = connection_receive(&stream->to, &message, 0);
        if (received == NET_OK) {
            result = video_receiver_receive(&stream->receiver, &message, &frame);
        } else {
            CHECK(received == NET_AGAIN);
            wait_ready(stream->to.channel.socket, false);
        }
    }
    CHECK(result == VIDEO_RECEIVE_FRAME);
    return frame;
}

// Tells the sender about the last frame.
static void report(Stream *stream, bool shown)
{
    ChannelMessage message;
    video_receiver_done(&stream->receiver, shown);
    video_receiver_update(&stream->receiver, &stream->to);
    wait_ready(stream->from.channel.socket, false);
    CHECK(connection_receive(&stream->from, &message, 0) == NET_OK);
    CHECK(video_sender_receive(&stream->sender, &message));
}

// Encodes, sends and decodes moving pictures. One of them gets lost at the receiver.
static void test_pictures(void)
{
    static unsigned char planes[VIDEO_PLANES][WIDTH * HEIGHT];
    VideoPicture picture = {
        .width = WIDTH,
        .height = HEIGHT,
        .planes = {planes[0], planes[1], planes[2]},
        .strides = {WIDTH, WIDTH / 2, WIDTH / 2},
    };
    Stream *stream = start();
    VideoEncoder *encoder = video_encoder_create(&FORMAT);
    VideoDecoder *decoder = video_decoder_create();
    CHECK(encoder != NULL && decoder != NULL);
    for (int i = 0; i < 20; i++) {
        memset(planes[0], 10 * i, sizeof planes[0]);
        VideoFrame frame;
        CHECK(video_sender_is_ready(&stream->sender));
        CHECK(video_encoder_encode(encoder, &picture, stream->sender.wants_key, &frame));
        CHECK(video_sender_put(&stream->sender, &frame));
        frame = move_frame(stream);
        bool lost = i == 10;
        CHECK(frame.is_key == (i == 0 || i == 11));
        VideoPicture shown;
        CHECK(lost || video_decoder_decode(decoder, &frame, &shown));
        CHECK(lost || (shown.planes[0][0] >= 10 * i - 5 && shown.planes[0][0] <= 10 * i + 5));
        report(stream, !lost);
    }
    video_encoder_destroy(encoder);
    video_decoder_destroy(decoder);
    stop(stream);
}

static void test_big_frame(void)
{
    static unsigned char bytes[VIDEO_FRAME_MAX + 1];
    for (size_t i = 0; i < sizeof bytes; i++) {
        bytes[i] = (unsigned char)(i * 7 + i / 1000);
    }
    Stream *stream = start();
    VideoFrame frame = {.data = bytes, .size = VIDEO_FRAME_MAX, .is_key = true};
    CHECK(video_sender_put(&stream->sender, &frame));
    VideoFrame arrived = move_frame(stream);
    CHECK(arrived.is_key && arrived.size == frame.size);
    CHECK(memcmp(arrived.data, bytes, arrived.size) == 0);
    report(stream, true);

    frame.size++;
    CHECK(!video_sender_put(&stream->sender, &frame));
    CHECK(stream->sender.wants_key && video_sender_is_ready(&stream->sender));
    stop(stream);
}

// The receiver is slow. The sender must stop instead of filling the line.
static void test_behind(void)
{
    Stream *stream = start();
    VideoFrame frame = {.data = "frame", .size = 5};
    for (int i = 0; i < VIDEO_AHEAD_MAX; i++) {
        CHECK(video_sender_is_ready(&stream->sender));
        CHECK(video_sender_put(&stream->sender, &frame));
        CHECK(!video_sender_is_ready(&stream->sender)); // This one was not sent yet.
        move_frame(stream);
    }
    CHECK(!video_sender_has_data(&stream->sender) && !video_sender_is_ready(&stream->sender));
    report(stream, true);
    CHECK(video_sender_is_ready(&stream->sender));
    stop(stream);
}

static VideoReceiveResult receive(VideoReceiver *receiver, ChannelMessage message)
{
    VideoFrame frame;
    return video_receiver_receive(receiver, &message, &frame);
}

// Messages from a device that does not follow the rules.
static void test_bad_messages(void)
{
    static const ChannelMessage data = {.kind = MESSAGE_VIDEO_DATA, .size = 4};
    static const ChannelMessage start = {.kind = MESSAGE_VIDEO_START, .size = 5, .data = {[3] = 3}};
    VideoReceiver receiver = {0};
    CHECK(receive(&receiver, data) == VIDEO_RECEIVE_INVALID); // Nothing has started.
    ChannelMessage bad = start;
    bad.data[3] = 0; // An empty frame.
    CHECK(receive(&receiver, bad) == VIDEO_RECEIVE_INVALID);
    bad.data[0] = 0xFF; // Almost 4 GB.
    CHECK(receive(&receiver, bad) == VIDEO_RECEIVE_INVALID);
    bad = start;
    bad.size = 4;
    CHECK(receive(&receiver, bad) == VIDEO_RECEIVE_INVALID);

    CHECK(receive(&receiver, start) == VIDEO_RECEIVE_RUNNING);
    CHECK(receive(&receiver, start) == VIDEO_RECEIVE_INVALID); // Two at once.
    CHECK(receive(&receiver, data) == VIDEO_RECEIVE_INVALID);  // More than it said.
    bad = data;
    bad.size = 0;
    CHECK(receive(&receiver, bad) == VIDEO_RECEIVE_INVALID);
    video_receiver_clear(&receiver);

    // It cannot have seen a frame that was not sent completely.
    static const ChannelMessage seen = {.kind = MESSAGE_VIDEO_SEEN, .size = 1};
    VideoSender sender = {0};
    CHECK(!video_sender_receive(&sender, &seen));
    CHECK(video_sender_put(&sender, &(VideoFrame){.data = "frame", .size = 5}));
    CHECK(!video_sender_receive(&sender, &seen));
    video_sender_clear(&sender);
}

int main(void)
{
    CHECK(net_start());
    test_pictures();
    test_big_frame();
    test_behind();
    test_bad_messages();
    net_stop();
    return 0;
}
