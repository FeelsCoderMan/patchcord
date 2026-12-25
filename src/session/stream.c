#include "stream.h"

#include "test_picture.h"

#define PICTURE_EVERY_MS (1000 / STREAM_FPS)

// Makes the encoder and the picture when the stream starts.
static bool open_source(StreamSource *source, int64_t now_ms)
{
    if (source->encoder != NULL) {
        return true;
    }
    VideoFormat format = {STREAM_WIDTH, STREAM_HEIGHT, STREAM_FPS, STREAM_KILOBITS};
    if (!video_picture_create(&source->picture, format.width, format.height)) {
        return false;
    }
    source->encoder = video_encoder_create(&format);
    source->next_ms = now_ms;
    if (source->encoder == NULL) {
        stream_source_clear(source);
        return false;
    }
    return true;
}

void stream_source_update(StreamSource *source, VideoSender *sender, int64_t now_ms)
{
    if (!open_source(source, now_ms) || now_ms < source->next_ms) {
        return;
    }
    source->step++;
    source->next_ms += PICTURE_EVERY_MS;
    if (source->next_ms <= now_ms) {
        source->next_ms = now_ms + PICTURE_EVERY_MS; // Too late to catch up.
    }
    if (!video_sender_is_ready(sender)) {
        return;
    }
    VideoFrame frame;
    test_picture_draw(&source->picture, source->step);
    if (video_encoder_encode(source->encoder, &source->picture, sender->wants_key, &frame)) {
        video_sender_put(sender, &frame);
    }
}

int stream_source_wait_ms(const StreamSource *source, int64_t now_ms, int max_ms)
{
    if (source->encoder == NULL) {
        return max_ms; // It could not start. Trying again and again would keep us busy.
    }
    int64_t left = source->next_ms - now_ms;
    if (left <= 0) {
        return 0;
    }
    return left < max_ms ? (int)left : max_ms;
}

void stream_source_clear(StreamSource *source)
{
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
