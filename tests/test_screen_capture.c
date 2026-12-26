#include "check.h"
#include "platform/clock.h"
#include "platform/screen_capture.h"

#ifdef _WIN32
#include <pthread.h> // nanosleep comes with it.
#include <time.h>

#define STREAMS 20

static void test_capture(void)
{
    Screen *screen = screen_open();
    if (screen == NULL) {
        puts("test_screen_capture: skipped, this Windows cannot share a screen (Wine cannot)");
        return;
    }
    const ScreenMonitors *monitors = screen_monitors(screen);
    CHECK(monitors->count > 0 && monitors->items[0].main);
    for (int i = 0; i < monitors->count; i++) {
        CHECK(monitors->items[i].width > 0 && monitors->items[i].height > 0);
    }
    CHECK((screen_update(screen) == SCREEN_CHOSEN) == (monitors->count == 1));
    screen_choose(screen, -1); // These two are not in the list.
    screen_choose(screen, monitors->count);
    CHECK((screen_update(screen) == SCREEN_CHOSEN) == (monitors->count == 1));
    screen_choose(screen, 0);
    CHECK(screen_update(screen) == SCREEN_CHOSEN);
    // Often, because Windows once crashed after some streams that ended.
    for (int i = 0; i < STREAMS; i++) {
        ScreenSource source = *screen_source(screen);
        CHECK(source.chosen);
        ScreenCapture *capture = screen_capture_open(&source);
        CHECK(capture != NULL && !source.chosen);
        Pixels pixels = {0};
        ScreenCaptureResult result = SCREEN_CAPTURE_SAME;
        int64_t end = clock_now_ms() + 10000;
        while (result == SCREEN_CAPTURE_SAME) {
            CHECK(clock_now_ms() < end);
            nanosleep(&(struct timespec){.tv_nsec = 1000000}, NULL);
            result = screen_capture_update(capture, &pixels);
        }
        CHECK(result == SCREEN_CAPTURE_NEW);
        CHECK(pixels.width > 0 && pixels.height > 0);
        CHECK(pixels.stride >= pixels.width * PIXEL_BYTES);
        long sum = 0; // Reads everything, so memory that is too small shows up.
        for (int y = 0; y < pixels.height; y++) {
            for (int x = 0; x < pixels.width * PIXEL_BYTES; x++) {
                sum += pixels.data[(ptrdiff_t)y * pixels.stride + x];
            }
        }
        printf("test_screen_capture: %d x %d, sum %ld\n", pixels.width, pixels.height, sum);
        CHECK(screen_capture_update(capture, &pixels) != SCREEN_CAPTURE_FAILED);
        Pixels last = {0};
        CHECK(screen_capture_last(capture, &last));
        CHECK(last.width == pixels.width && last.height == pixels.height);
        screen_capture_close(capture);
    }
    screen_close(screen);
}
#else
// On Linux, the desktop asks the user first, so only the real app can test it.
static void test_capture(void)
{
}
#endif

int main(void)
{
    test_capture();
    screen_capture_close(NULL);
    return 0;
}
