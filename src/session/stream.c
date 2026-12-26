#include "stream.h"

#include "pixel_convert.h"
#include "test_picture.h"

// Makes the picture and the encoder, again if the quality or the size of the screen changed.
static bool prepare(StreamSource *source, int width, int height)
{
    if (source->encoder != NULL && source->made_with == source->quality &&
        source->picture.width == width && source->picture.height == height) {
        return true;
    }
    video_encoder_destroy(source->encoder);
    video_picture_free(&source->picture);
    VideoFormat format = stream_quality_format(source->quality);
    format.width = width;
    format.height = height;
    source->made_with = source->quality;
    source->encoder = video_encoder_create(&format);
    return source->encoder != NULL && video_picture_create(&source->picture, width, height);
}

// Reads the screen into the picture, if it changed. False if that is not possible.
static bool read_screen(StreamSource *source)
{
    if (source->capture == NULL) {
        source->capture = screen_capture_open(&source->screen);
        if (source->capture == NULL) {
            return false;
        }
    }
    Pixels pixels;
    ScreenCaptureResult result = screen_capture_update(source->capture, &pixels);
    if (result == SCREEN_CAPTURE_FAILED) {
        return false;
    }
    // The viewer sees a new quality at once, even if nothing moves on the screen.
    if (result == SCREEN_CAPTURE_SAME &&
        (source->made_with == source->quality || !screen_capture_last(source->capture, &pixels))) {
        return true;
    }
    VideoFormat limits = stream_quality_format(source->quality);
    int width = pixels.width;
    int height = pixels.height;
    pixel_fit(&width, &height, limits.width, limits.height);
    source->repeats = limits.fps;
    return prepare(source, width, height) && pixel_convert(&source->picture, &pixels);
}

static bool draw_test_picture(StreamSource *source)
{
    VideoFormat format = stream_quality_format(source->quality);
    if (!prepare(source, format.width, format.height)) {
        return false;
    }
    test_picture_draw(&source->picture, source->step++);
    source->repeats = format.fps;
    return true;
}

bool stream_source_update(StreamSource *source, VideoSender *sender, int64_t now_ms)
{
    if (now_ms < source->next_ms) {
        return true;
    }
    int picture_every_ms = 1000 / stream_quality_format(source->quality).fps;
    source->next_ms += picture_every_ms;
    if (source->next_ms <= now_ms) {
        source->next_ms = now_ms + picture_every_ms; // Too late to catch up.
    }
    if (!video_sender_is_ready(sender)) {
        return true;
    }
    bool has_screen = source->screen.chosen || source->capture != NULL;
    if (!(has_screen ? read_screen(source) : draw_test_picture(source))) {
        return false;
    }
    if (source->encoder == NULL || (source->repeats == 0 && !sender->wants_key)) {
        return true; // Nothing to show yet, or nothing new.
    }
    source->repeats -= source->repeats > 0 ? 1 : 0;
    VideoFrame frame;
    if (video_encoder_encode(source->encoder, &source->picture, sender->wants_key, &frame)) {
        video_sender_put(sender, &frame);
    }
    return true;
}

int stream_source_wait_ms(const StreamSource *source, int64_t now_ms, int max_ms)
{
    int64_t left = source->next_ms - now_ms;
    if (left <= 0) {
        return 0;
    }
    return left < max_ms ? (int)left : max_ms;
}

void stream_source_clear(StreamSource *source)
{
    screen_capture_close(source->capture);
    screen_source_close(&source->screen);
    video_encoder_destroy(source->encoder);
    video_picture_free(&source->picture);
    *source = (StreamSource){0};
}

bool stream_view_decode(StreamView *view, const VideoFrame *frame, VideoPicture *out)
{
    if (view->decoder == NULL) {
        view->decoder = video_decoder_create();
    }
    return view->decoder != NULL && video_decoder_decode(view->decoder, frame, out);
}

void stream_view_clear(StreamView *view)
{
    video_decoder_destroy(view->decoder);
    *view = (StreamView){0};
}
