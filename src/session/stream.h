// The two ends of a running stream: where its pictures come from, and where they are decoded.
#pragma once

#include "platform/screen_capture.h"
#include "stream_quality.h"
#include "video_transfer.h"

#include <stdint.h>

// Makes and encodes the pictures that we share. Start with everything set to 0, and set the screen
// to share before the first update. Without one, it makes a test picture.
typedef struct {
    ScreenSource screen;
    StreamQuality quality;  // It can change at any time.
    ScreenCapture *capture; // NULL until the first update.
    VideoEncoder *encoder;
    VideoPicture picture;
    StreamQuality made_with; // The quality of the encoder and the picture.
    int64_t next_ms;         // When it is time for the next picture.
    int step;                // Only for the test picture.
    // How often to still send the last picture, if the screen does not change. That makes it
    // sharper for a second.
    int repeats;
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
