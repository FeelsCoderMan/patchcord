// Turns the pixels of a screen into pictures that can be encoded.
#pragma once

#include "platform/pixels.h"
#include "video_codec.h"

// Makes a size smaller, with the same shape, until it fits into the limits. Never makes it bigger.
// Both sides become even.
void pixel_fit(int *width, int *height, int max_width, int max_height);

// Fills a picture with the pixels, scaled to its size. False if there is no memory.
bool pixel_convert(VideoPicture *out, const Pixels *pixels);
