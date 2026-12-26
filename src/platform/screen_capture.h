// Reads the pixels of the monitor that the user chose.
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

#ifdef _WIN32
// Tells whether this Windows can do it. It needs Windows 10 version 1903 or newer.
bool screen_capture_is_possible(void);
#endif

// Starts to read. Takes over the source, also if it returns NULL because that is not possible.
ScreenCapture *screen_capture_open(ScreenSource *source);

// Looks for new pixels, without waiting. They stay valid until the next call.
ScreenCaptureResult screen_capture_update(ScreenCapture *capture, Pixels *out);

// Gives the last pixels again, until the next update. Call it after SCREEN_CAPTURE_SAME. False if
// there are none.
bool screen_capture_last(ScreenCapture *capture, Pixels *out);

// NULL does nothing.
void screen_capture_close(ScreenCapture *capture);
