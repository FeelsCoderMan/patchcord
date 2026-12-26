#include "session/pixel_convert.h"

#include "check.h"

#include <stddef.h>
#include <string.h>

// A small screen, with unused bytes at the end of each row.
#define WIDTH    64
#define HEIGHT   48
#define ROW_SIZE ((size_t)WIDTH * PIXEL_BYTES)
#define STRIDE   (WIDTH * PIXEL_BYTES + 16)

static unsigned char data[STRIDE * HEIGHT];
static const Pixels screen = {data, WIDTH, HEIGHT, STRIDE};

// Fills some columns with a color, and the unused bytes with noise.
static void fill(int left, int right, int red, int green, int blue)
{
    for (int y = 0; y < HEIGHT; y++) {
        unsigned char *row = data + (ptrdiff_t)y * STRIDE;
        memset(row + ROW_SIZE, y, STRIDE - ROW_SIZE);
        for (int x = left; x < right; x++) {
            unsigned char *pixel = row + (ptrdiff_t)x * PIXEL_BYTES;
            pixel[0] = (unsigned char)blue;
            pixel[1] = (unsigned char)green;
            pixel[2] = (unsigned char)red;
            pixel[3] = (unsigned char)x;
        }
    }
}

// Checks brightness, blue and red at a place, with a difference of up to 1.
static void check_at(const VideoPicture *picture, int x, int y, const int expected[VIDEO_PLANES])
{
    for (int i = 0; i < VIDEO_PLANES; i++) {
        int scale = i == 0 ? 1 : 2;
        int value = picture->planes[i][y / scale * picture->strides[i] + x / scale];
        CHECK(abs(value - expected[i]) <= 1);
    }
}

static void test_colors(int width, int height)
{
    // The values that every program uses for these colors.
    static const struct {
        int rgb[3];
        int expected[VIDEO_PLANES];
    } COLORS[] = {
        {{255, 255, 255}, {235, 128, 128}}, {{0, 0, 0}, {16, 128, 128}},
        {{255, 0, 0}, {82, 90, 240}},       {{0, 255, 0}, {145, 54, 34}},
        {{0, 0, 255}, {41, 240, 110}},
    };
    VideoPicture picture;
    CHECK(video_picture_create(&picture, width, height));
    for (size_t i = 0; i < sizeof COLORS / sizeof COLORS[0]; i++) {
        const int *rgb = COLORS[i].rgb;
        fill(0, WIDTH, rgb[0], rgb[1], rgb[2]);
        CHECK(pixel_convert(&picture, &screen));
        check_at(&picture, 0, 0, COLORS[i].expected);
        check_at(&picture, width / 2, height / 2, COLORS[i].expected);
        check_at(&picture, width - 1, height - 1, COLORS[i].expected);
    }
    video_picture_free(&picture);
}

// The left half is white and the right half black, also after scaling.
static void test_places(int width, int height)
{
    static const int WHITE[] = {235, 128, 128};
    static const int BLACK[] = {16, 128, 128};
    fill(0, WIDTH / 2, 255, 255, 255);
    fill(WIDTH / 2, WIDTH, 0, 0, 0);
    VideoPicture picture;
    CHECK(video_picture_create(&picture, width, height));
    CHECK(pixel_convert(&picture, &screen));
    for (int y = 0; y < height; y++) {
        check_at(&picture, 0, y, WHITE);
        check_at(&picture, width / 2 - 3, y, WHITE);
        check_at(&picture, width / 2 + 3, y, BLACK);
        check_at(&picture, width - 1, y, BLACK);
    }
    video_picture_free(&picture);
}

static void check_fit(int width, int height, int expected_width, int expected_height)
{
    pixel_fit(&width, &height, 1920, 1080);
    CHECK(width == expected_width && height == expected_height);
}

static void test_fit(void)
{
    check_fit(1920, 1080, 1920, 1080);
    check_fit(1366, 768, 1366, 768); // Never bigger.
    check_fit(1367, 769, 1366, 768);
    check_fit(3840, 2160, 1920, 1080);
    check_fit(1920, 1200, 1728, 1080);
    check_fit(3440, 1440, 1920, 802);
    check_fit(1080, 1920, 606, 1080); // Turned on its side.
    check_fit(1, 1, 2, 2);
    check_fit(100000, 1, 1920, 2);
}

int main(void)
{
    test_colors(WIDTH, HEIGHT);
    test_colors(WIDTH / 2, HEIGHT / 2);
    test_colors(50, 38);
    test_places(WIDTH, HEIGHT);
    test_places(WIDTH / 2, HEIGHT / 2);
    test_places(50, 38);
    test_fit();
    return 0;
}
