#include "video_codec.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <vpx/vp8cx.h>
#include <vpx/vp8dx.h>
#include <vpx/vpx_decoder.h>
#include <vpx/vpx_encoder.h>

// More threads save a few milliseconds per picture, but use twice the processor time by waiting.
#define THREADS        1
// From 0 to 16. Higher is faster but looks worse.
#define ENCODER_SPEED  8
// From 0 (best) to 63. The limits keep text readable when much moves.
#define BEST_QUALITY   4
#define WORST_QUALITY  50
// How far the size may differ from the target, in percent.
#define SIZE_TOLERANCE 50
// The biggest key frame, in percent of an average frame.
#define KEY_FRAME_MAX  1000

struct VideoEncoder {
    vpx_codec_ctx_t codec;
    VideoFormat format;
    vpx_codec_pts_t next_time; // Counts frames.
};

struct VideoDecoder {
    vpx_codec_ctx_t codec;
    bool needs_key;
};

// The color planes have half the size, rounded up.
static int plane_side(int side, int plane)
{
    return plane == 0 ? side : (side + 1) / 2;
}

bool video_picture_create(VideoPicture *out, int width, int height)
{
    *out = (VideoPicture){.width = width, .height = height};
    size_t starts[VIDEO_PLANES];
    size_t size = 0;
    for (int i = 0; i < VIDEO_PLANES; i++) {
        starts[i] = size;
        out->strides[i] = plane_side(width, i);
        size += (size_t)out->strides[i] * (size_t)plane_side(height, i);
    }
    // One piece of memory for all planes, so the first plane is also what must be freed.
    unsigned char *bytes = malloc(size);
    if (bytes == NULL) {
        *out = (VideoPicture){0};
        return false;
    }
    for (int i = 0; i < VIDEO_PLANES; i++) {
        out->planes[i] = bytes + starts[i];
    }
    return true;
}

bool video_picture_copy(VideoPicture *out, const VideoPicture *picture)
{
    if (!video_picture_create(out, picture->width, picture->height)) {
        return false;
    }
    for (int i = 0; i < VIDEO_PLANES; i++) {
        size_t width = (size_t)plane_side(picture->width, i);
        for (int y = 0; y < plane_side(picture->height, i); y++) {
            memcpy(out->planes[i] + (ptrdiff_t)y * out->strides[i],
                   picture->planes[i] + (ptrdiff_t)y * picture->strides[i], width);
        }
    }
    return true;
}

void video_picture_free(VideoPicture *picture)
{
    free(picture->planes[0]);
    *picture = (VideoPicture){0};
}

static bool is_possible(const VideoFormat *format)
{
    return format->width > 0 && format->width <= VIDEO_SIDE_MAX && format->height > 0 &&
           format->height <= VIDEO_SIDE_MAX && format->fps > 0 && format->kilobits > 0;
}

// Settings for a live screen: no delay, and a steady size.
static bool make_config(vpx_codec_enc_cfg_t *out, const VideoFormat *format)
{
    if (vpx_codec_enc_config_default(vpx_codec_vp8_cx(), out, 0) != VPX_CODEC_OK) {
        return false;
    }
    out->g_w = (unsigned)format->width;
    out->g_h = (unsigned)format->height;
    out->g_timebase = (vpx_rational_t){1, format->fps};
    out->g_threads = THREADS;
    out->g_lag_in_frames = 0;
    out->rc_end_usage = VPX_CBR;
    out->rc_target_bitrate = (unsigned)format->kilobits;
    out->rc_min_quantizer = BEST_QUALITY;
    out->rc_max_quantizer = WORST_QUALITY;
    out->rc_undershoot_pct = SIZE_TOLERANCE;
    out->rc_overshoot_pct = SIZE_TOLERANCE;
    out->kf_mode = VPX_KF_DISABLED; // Only when the caller wants one.
    return true;
}

VideoEncoder *video_encoder_create(const VideoFormat *format)
{
    vpx_codec_enc_cfg_t config;
    if (!is_possible(format) || !make_config(&config, format)) {
        return NULL;
    }
    VideoEncoder *encoder = calloc(1, sizeof *encoder);
    if (encoder == NULL) {
        return NULL;
    }
    encoder->format = *format;
    if (vpx_codec_enc_init(&encoder->codec, vpx_codec_vp8_cx(), &config, 0) != VPX_CODEC_OK) {
        free(encoder);
        return NULL;
    }
    bool ok = vpx_codec_control(&encoder->codec, VP8E_SET_CPUUSED, -ENCODER_SPEED) ==
                  VPX_CODEC_OK &&
              vpx_codec_control(&encoder->codec, VP8E_SET_SCREEN_CONTENT_MODE, 1U) ==
                  VPX_CODEC_OK &&
              vpx_codec_control(&encoder->codec, VP8E_SET_MAX_INTRA_BITRATE_PCT,
                                (unsigned)KEY_FRAME_MAX) == VPX_CODEC_OK;
    if (!ok) {
        video_encoder_destroy(encoder);
        return NULL;
    }
    return encoder;
}

void video_encoder_destroy(VideoEncoder *encoder)
{
    if (encoder != NULL) {
        vpx_codec_destroy(&encoder->codec);
        free(encoder);
    }
}

// Describes our picture in the way of the library. Nothing is copied.
static vpx_image_t to_image(const VideoPicture *picture)
{
    vpx_image_t image;
    vpx_img_wrap(&image, VPX_IMG_FMT_I420, (unsigned)picture->width, (unsigned)picture->height, 1,
                 picture->planes[0]);
    for (int i = 0; i < VIDEO_PLANES; i++) {
        image.planes[i] = picture->planes[i];
        image.stride[i] = picture->strides[i];
    }
    return image;
}

bool video_encoder_encode(VideoEncoder *encoder, const VideoPicture *picture, bool want_key,
                          VideoFrame *out)
{
    if (picture->width != encoder->format.width || picture->height != encoder->format.height) {
        return false;
    }
    vpx_image_t image = to_image(picture);
    vpx_enc_frame_flags_t flags = want_key ? VPX_EFLAG_FORCE_KF : 0;
    if (vpx_codec_encode(&encoder->codec, &image, encoder->next_time, 1, flags, VPX_DL_REALTIME) !=
        VPX_CODEC_OK) {
        return false;
    }
    encoder->next_time++;
    vpx_codec_iter_t position = NULL;
    const vpx_codec_cx_pkt_t *packet;
    while ((packet = vpx_codec_get_cx_data(&encoder->codec, &position)) != NULL) {
        if (packet->kind == VPX_CODEC_CX_FRAME_PKT) {
            *out = (VideoFrame){
                .data = packet->data.frame.buf,
                .size = packet->data.frame.sz,
                .is_key = (packet->data.frame.flags & VPX_FRAME_IS_KEY) != 0,
            };
            return true;
        }
    }
    return false;
}

VideoDecoder *video_decoder_create(void)
{
    VideoDecoder *decoder = calloc(1, sizeof *decoder);
    if (decoder == NULL) {
        return NULL;
    }
    vpx_codec_dec_cfg_t config = {.threads = THREADS};
    if (vpx_codec_dec_init(&decoder->codec, vpx_codec_vp8_dx(), &config, 0) != VPX_CODEC_OK) {
        free(decoder);
        return NULL;
    }
    decoder->needs_key = true;
    return decoder;
}

void video_decoder_destroy(VideoDecoder *decoder)
{
    if (decoder != NULL) {
        vpx_codec_destroy(&decoder->codec);
        free(decoder);
    }
}

// Checks what the frame says about itself before the decoder makes room for it.
static bool is_acceptable(const VideoDecoder *decoder, const VideoFrame *frame)
{
    if (frame->size == 0 || frame->size > UINT_MAX) {
        return false; // The decoder takes an empty frame as a lost one.
    }
    vpx_codec_stream_info_t info = {.sz = sizeof info};
    vpx_codec_err_t result = vpx_codec_peek_stream_info(vpx_codec_vp8_dx(), frame->data,
                                                        (unsigned)frame->size, &info);
    if (result == VPX_CODEC_OK && info.is_kf) {
        return info.w > 0 && info.w <= VIDEO_SIDE_MAX && info.h > 0 && info.h <= VIDEO_SIDE_MAX;
    }
    // Only key frames tell their size, so the others give an error here.
    return !info.is_kf && !decoder->needs_key;
}

bool video_decoder_decode(VideoDecoder *decoder, const VideoFrame *frame, VideoPicture *out)
{
    vpx_codec_iter_t position = NULL;
    const vpx_image_t *image = NULL;
    if (is_acceptable(decoder, frame) &&
        vpx_codec_decode(&decoder->codec, frame->data, (unsigned)frame->size, NULL, 0) ==
            VPX_CODEC_OK) {
        image = vpx_codec_get_frame(&decoder->codec, &position);
    }
    decoder->needs_key = image == NULL;
    if (image == NULL) {
        return false;
    }
    out->width = (int)image->d_w;
    out->height = (int)image->d_h;
    for (int i = 0; i < VIDEO_PLANES; i++) {
        out->planes[i] = image->planes[i];
        out->strides[i] = image->stride[i];
    }
    return true;
}
