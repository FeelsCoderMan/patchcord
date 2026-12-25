#include "check.h"
#include "session/video_codec.h"

#include <stdlib.h>
#include <string.h>

// Odd on purpose: the color planes are then rounded up.
#define WIDTH       321
#define HEIGHT      181
#define HALF_WIDTH  ((WIDTH + 1) / 2)
#define HALF_HEIGHT ((HEIGHT + 1) / 2)

// The start of a key frame, which holds its size.
#define FRAME_HEADER_SIZE 10

static const VideoFormat FORMAT = {.width = WIDTH, .height = HEIGHT, .fps = 30, .kilobits = 2000};

static unsigned char brightness[WIDTH * HEIGHT];
static unsigned char blue[HALF_WIDTH * HALF_HEIGHT];
static unsigned char red[HALF_WIDTH * HALF_HEIGHT];

// Draws a bright box on a dark ground. It moves with each step.
static VideoPicture draw(int step)
{
    memset(brightness, 40, sizeof brightness);
    memset(blue, 90, sizeof blue);
    memset(red, 160, sizeof red);
    for (int y = 40; y < 100; y++) {
        memset(brightness + (ptrdiff_t)y * WIDTH + 20 + (ptrdiff_t)step * 4, 200, 60);
    }
    return (VideoPicture){
        .width = WIDTH,
        .height = HEIGHT,
        .planes = {brightness, blue, red},
        .strides = {WIDTH, HALF_WIDTH, HALF_WIDTH},
    };
}

// Returns how much two planes differ per pixel, on average.
static double difference(const VideoPicture *a, const VideoPicture *b, int plane)
{
    int width = plane == 0 ? WIDTH : HALF_WIDTH;
    int height = plane == 0 ? HEIGHT : HALF_HEIGHT;
    long sum = 0;
    for (int y = 0; y < height; y++) {
        const unsigned char *row_a = a->planes[plane] + (ptrdiff_t)y * a->strides[plane];
        const unsigned char *row_b = b->planes[plane] + (ptrdiff_t)y * b->strides[plane];
        for (int x = 0; x < width; x++) {
            sum += abs(row_a[x] - row_b[x]);
        }
    }
    return (double)sum / (width * height);
}

static void test_stream(void)
{
    VideoEncoder *encoder = video_encoder_create(&FORMAT);
    VideoDecoder *decoder = video_decoder_create();
    CHECK(encoder != NULL && decoder != NULL);
    for (int step = 0; step < 30; step++) {
        VideoPicture sent = draw(step);
        VideoFrame frame;
        VideoPicture received;
        bool want_key = step == 20;
        CHECK(video_encoder_encode(encoder, &sent, want_key, &frame));
        CHECK(frame.is_key == (step == 0 || want_key));
        CHECK(frame.size > 0 && frame.size < sizeof brightness / 4);
        CHECK(video_decoder_decode(decoder, &frame, &received));
        CHECK(received.width == WIDTH && received.height == HEIGHT);
        for (int plane = 0; plane < VIDEO_PLANES; plane++) {
            CHECK(difference(&sent, &received, plane) < 3);
        }
    }
    video_encoder_destroy(encoder);
    video_decoder_destroy(decoder);
}

static void test_bad_format(void)
{
    CHECK(video_encoder_create(&(VideoFormat){0, HEIGHT, 30, 2000}) == NULL);
    CHECK(video_encoder_create(&(VideoFormat){WIDTH, VIDEO_SIDE_MAX + 1, 30, 2000}) == NULL);
    CHECK(video_encoder_create(&(VideoFormat){WIDTH, HEIGHT, 0, 2000}) == NULL);

    VideoEncoder *encoder = video_encoder_create(&FORMAT);
    VideoPicture picture = draw(0);
    VideoFrame frame;
    picture.width--;
    CHECK(!video_encoder_encode(encoder, &picture, false, &frame));
    video_encoder_destroy(encoder);
}

// Other devices can send anything.
static void test_broken_frames(void)
{
    VideoEncoder *encoder = video_encoder_create(&FORMAT);
    VideoDecoder *decoder = video_decoder_create();
    CHECK(encoder != NULL && decoder != NULL);
    VideoPicture picture = draw(0);
    VideoPicture received;
    VideoFrame frame;
    CHECK(video_encoder_encode(encoder, &picture, false, &frame));
    static unsigned char bytes[WIDTH * HEIGHT];
    CHECK(frame.size <= sizeof bytes);
    memcpy(bytes, frame.data, frame.size);
    VideoFrame copy = {.data = bytes, .size = frame.size};

    CHECK(!video_decoder_decode(decoder, &(VideoFrame){.data = bytes, .size = 0}, &received));
    CHECK(!video_decoder_decode(decoder, &(VideoFrame){.data = bytes, .size = 5}, &received));

    // Bytes 6 to 9 hold the width and the height. This one claims to be 16383 wide.
    unsigned char width[] = {bytes[6], bytes[7]};
    bytes[6] = 0xFF;
    bytes[7] = 0x3F;
    CHECK(!video_decoder_decode(decoder, &copy, &received));
    memcpy(bytes + 6, width, sizeof width);

    // A frame that needs others before it, but there are none.
    picture = draw(1);
    CHECK(video_encoder_encode(encoder, &picture, false, &frame) && !frame.is_key);
    CHECK(!video_decoder_decode(decoder, &frame, &received));

    // Damage may give a wrong picture, but must not break anything.
    for (size_t i = FRAME_HEADER_SIZE; i < copy.size; i++) {
        unsigned char before = bytes[i];
        bytes[i] ^= (unsigned char)(i | 1); // Always changes the byte.
        video_decoder_decode(decoder, &copy, &received);
        bytes[i] = before;
    }
    CHECK(video_decoder_decode(decoder, &copy, &received)); // It works again after all that.
    video_encoder_destroy(encoder);
    video_decoder_destroy(decoder);
}

int main(void)
{
    test_stream();
    test_bad_format();
    test_broken_frames();
    return 0;
}
