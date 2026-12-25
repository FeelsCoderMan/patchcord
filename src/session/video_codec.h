// Turns pictures into small VP8 frames and back.
#pragma once

#include <stdbool.h>
#include <stddef.h>

// The longest side of a picture. Frames from other devices that claim more are refused.
#define VIDEO_SIDE_MAX 4096

#define VIDEO_PLANES 3

// A picture as brightness and two color planes (I420). The color planes have half the width and
// height, rounded up. A stride is the distance from one row to the next in bytes.
typedef struct {
    int width;
    int height;
    unsigned char *planes[VIDEO_PLANES];
    int strides[VIDEO_PLANES];
} VideoPicture;

// Makes room for a picture of this size. False if there is no memory.
bool video_picture_create(VideoPicture *out, int width, int height);

// Makes a copy with its own memory. False if there is no memory.
bool video_picture_copy(VideoPicture *out, const VideoPicture *picture);

// Frees a picture from the two functions above and sets everything to 0.
void video_picture_free(VideoPicture *picture);

// One encoded picture. A key frame needs no frames before it, but is much bigger.
typedef struct {
    const void *data;
    size_t size;
    bool is_key;
} VideoFrame;

typedef struct {
    int width;
    int height;
    int fps;
    int kilobits; // How much to send per second.
} VideoFormat;

typedef struct VideoEncoder VideoEncoder;
typedef struct VideoDecoder VideoDecoder;

// NULL if the format is not possible or there is no memory.
VideoEncoder *video_encoder_create(const VideoFormat *format);
void video_encoder_destroy(VideoEncoder *encoder);

// Encodes the next picture, which must have the size of the format. The first frame is always
// a key frame. The frame stays valid until the next call.
bool video_encoder_encode(VideoEncoder *encoder, const VideoPicture *picture, bool want_key,
                          VideoFrame *out);

VideoDecoder *video_decoder_create(void);
void video_decoder_destroy(VideoDecoder *decoder);

// Decodes the next frame. The picture stays valid until the next call. False if the frame is
// broken. The decoder then needs a key frame.
bool video_decoder_decode(VideoDecoder *decoder, const VideoFrame *frame, VideoPicture *out);
