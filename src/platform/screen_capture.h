// Reads the pixels of the monitor that the user chose. Only Linux can do it.
// Use it from one thread only, the same one that opened it.
#pragma once

#include "pixels.h"
#include "screen.h"

typedef enum {
    SCREEN_CAPTURE_SAME, // Nothing changed on the monitor since the last time.
    SCREEN_CAPTURE_NEW,
    SCREEN_CAPTURE_FAILED, // It does not work, or the desktop ended it.
} ScreenCaptureResult;

typedef struct ScreenCapture ScreenCapture;

// Starts to read. Takes over the source, also if it returns NULL because that is not possible.
ScreenCapture *screen_capture_open(ScreenSource *source);

// Looks for new pixels, without waiting. They stay valid until the next call.
ScreenCaptureResult screen_capture_update(ScreenCapture *capture, Pixels *out);

// NULL does nothing.
void screen_capture_close(ScreenCapture *capture);
