// The two ends of a running stream: where its pictures come from, and where they are decoded.
#pragma once

#include "platform/screen_capture.h"
#include "video_transfer.h"

#include <stdint.h>

// A bigger monitor is made smaller.
#define STREAM_WIDTH    1920
#define STREAM_HEIGHT   1080
#define STREAM_FPS      30
#define STREAM_KILOBITS 8000

// Makes and encodes the pictures that we share. Start with everything set to 0, and set the screen
// to share before the first update. Without one, it makes a test picture.
typedef struct {
    ScreenSource screen;
    ScreenCapture *capture; // NULL until the first update.
    VideoEncoder *encoder;
    VideoPicture picture;
    int64_t next_ms; // When it is time for the next picture.
    int step;        // Only for the test picture.
    int repeats;     // How often to still send the last picture, if the screen does not change.
} StreamSource;

// Gives the sender the next frame if it is time for one. Skips the picture if the other device is
// behind. False if the screen cannot be read any more.
bool stream_source_update(StreamSource *source, VideoSender *sender, int64_t now_ms);

// Tells how long to wait for the next picture, but never longer than max_ms.
int stream_source_wait_ms(const StreamSource *source, int64_t now_ms, int max_ms);

// Frees everything, also the screen, and sets it to 0. Doing it twice does nothing.
void stream_source_clear(StreamSource *source);

// Decodes the pictures that we view. Start with everything set to 0.
typedef struct {
    VideoDecoder *decoder;
} StreamView;

// Decodes a frame. The picture stays valid until the next call. False if it cannot be shown.
bool stream_view_decode(StreamView *view, const VideoFrame *frame, VideoPicture *out);
void stream_view_clear(StreamView *view);
