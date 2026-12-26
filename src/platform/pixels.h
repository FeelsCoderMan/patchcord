// Pixels as a screen has them: blue, green, red and one unused byte for each.
#pragma once

#define PIXEL_BYTES 4

// Points to memory of somebody else.
typedef struct {
    const unsigned char *data;
    int width;
    int height;
    int stride; // The distance from one row to the next in bytes.
} Pixels;
