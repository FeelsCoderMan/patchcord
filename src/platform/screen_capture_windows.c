#include "screen_capture.h"

#include <stddef.h>

// See docs/adr/0003-windows-does-not-share-its-screen-in-v1.md.
ScreenCapture *screen_capture_open(ScreenSource *source)
{
    screen_source_close(source);
    return NULL;
}

ScreenCaptureResult screen_capture_update(ScreenCapture *capture, Pixels *out)
{
    (void)capture;
    (void)out;
    return SCREEN_CAPTURE_FAILED;
}

void screen_capture_close(ScreenCapture *capture)
{
    (void)capture;
}
