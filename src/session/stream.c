#include "stream.h"

#include "pixel_convert.h"
#include "test_picture.h"

#define PICTURE_EVERY_MS (1000 / STREAM_FPS)
// Encoding the same picture again makes it sharper. After a second, that is done.
#define REPEATS          STREAM_FPS

// Makes the picture and the encoder, again if the size of the screen changed.
static bool prepare(StreamSource *source, int width, int height)
{
    if (source->encoder != NULL && source->picture.width == width &&
        source->picture.height == height) {
        return true;
    }
    video_encoder_destroy(source->encoder);
    video_picture_free(&source->picture);
    VideoFormat format = {width, height, STREAM_FPS, STREAM_KILOBITS};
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
    if (result != SCREEN_CAPTURE_NEW) {
        return result == SCREEN_CAPTURE_SAME;
    }
    int width = pixels.width;
    int height = pixels.height;
    pixel_fit(&width, &height, STREAM_WIDTH, STREAM_HEIGHT);
    source->repeats = REPEATS;
    return prepare(source, width, height) && pixel_convert(&source->picture, &pixels);
}

static bool draw_test_picture(StreamSource *source)
{
    if (!prepare(source, STREAM_WIDTH, STREAM_HEIGHT)) {
        return false;
    }
    test_picture_draw(&source->picture, source->step++);
    source->repeats = REPEATS;
    return true;
}

bool stream_source_update(StreamSource *source, VideoSender *sender, int64_t now_ms)
{
    if (now_ms < source->next_ms) {
        return true;
    }
    source->next_ms += PICTURE_EVERY_MS;
    if (source->next_ms <= now_ms) {
        source->next_ms = now_ms + PICTURE_EVERY_MS; // Too late to catch up.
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
