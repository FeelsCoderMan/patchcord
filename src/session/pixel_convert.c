#include "pixel_convert.h"

#include <stdint.h>
#include <stdlib.h>

// Positions between two pixels have 8 bits after the point.
#define POINT_BITS 8
#define ONE        (1 << POINT_BITS)

// Turns red, green and blue into brightness and two colors (BT.601, from 16 to 235), as the viewer
// expects it. All factors are multiplied by 256.
enum {
    Y_RED = 66,
    Y_GREEN = 129,
    Y_BLUE = 25,
    U_RED = -38,
    U_GREEN = -74,
    U_BLUE = 112,
    V_RED = 112,
    V_GREEN = -94,
    V_BLUE = -18,
    Y_START = 16,
    COLOR_MIDDLE = 128,
    HALF = 128,
    // Colors are the sum of four pixels.
    COLOR_BITS = 10,
};

// Where a row or column of the picture lies in the pixels: between "first" and "second".
typedef struct {
    int first;
    int second;
    int part; // How much of the second one to take, from 0 to ONE.
} Place;

static Place place_of(int position, int count, int source_count)
{
    // The middle of the new pixel, seen from the middle of the first old one.
    int64_t twice = ((int64_t)(2 * position + 1) * source_count * ONE) / count - ONE;
    int64_t at = twice > 0 ? twice / 2 : 0;
    Place place = {.first = (int)(at >> POINT_BITS), .part = (int)(at & (ONE - 1))};
    place.second = place.first + 1 < source_count ? place.first + 1 : place.first;
    return place;
}

static int mix(int first, int second, int part)
{
    return (first * (ONE - part) + second * part) >> POINT_BITS;
}

static const unsigned char *source_row(const Pixels *pixels, int y)
{
    return pixels->data + (ptrdiff_t)y * pixels->stride;
}

// Makes one row with the width of the picture.
static void scale_row(unsigned char *out, const Pixels *pixels, Place row, const Place *columns,
                      int width)
{
    const unsigned char *top = source_row(pixels, row.first);
    const unsigned char *bottom = source_row(pixels, row.second);
    for (int x = 0; x < width; x++) {
        ptrdiff_t left = (ptrdiff_t)columns[x].first * PIXEL_BYTES;
        ptrdiff_t right = (ptrdiff_t)columns[x].second * PIXEL_BYTES;
        int part = columns[x].part;
        for (int i = 0; i < PIXEL_BYTES; i++) {
            int above = mix(top[left + i], top[right + i], part);
            int below = mix(bottom[left + i], bottom[right + i], part);
            out[x * PIXEL_BYTES + i] = (unsigned char)mix(above, below, row.part);
        }
    }
}

static void convert_brightness(unsigned char *restrict out, const unsigned char *restrict row,
                               int width)
{
    for (int x = 0; x < width; x++) {
        const unsigned char *pixel = row + (ptrdiff_t)x * PIXEL_BYTES;
        int sum = Y_BLUE * pixel[0] + Y_GREEN * pixel[1] + Y_RED * pixel[2] + HALF;
        out[x] = (unsigned char)((sum >> POINT_BITS) + Y_START);
    }
}

// Four pixels share one color, so it takes two rows.
static void convert_colors(unsigned char *restrict out_u, unsigned char *restrict out_v,
                           const unsigned char *restrict top, const unsigned char *restrict bottom,
                           int width)
{
    for (int x = 0; x < width / 2; x++) {
        const unsigned char *above = top + (ptrdiff_t)x * 2 * PIXEL_BYTES;
        const unsigned char *below = bottom + (ptrdiff_t)x * 2 * PIXEL_BYTES;
        int blue = above[0] + above[PIXEL_BYTES] + below[0] + below[PIXEL_BYTES];
        int green = above[1] + above[PIXEL_BYTES + 1] + below[1] + below[PIXEL_BYTES + 1];
        int red = above[2] + above[PIXEL_BYTES + 2] + below[2] + below[PIXEL_BYTES + 2];
        int u = U_BLUE * blue + U_GREEN * green + U_RED * red + 4 * HALF;
        int v = V_BLUE * blue + V_GREEN * green + V_RED * red + 4 * HALF;
        out_u[x] = (unsigned char)((u >> COLOR_BITS) + COLOR_MIDDLE);
        out_v[x] = (unsigned char)((v >> COLOR_BITS) + COLOR_MIDDLE);
    }
}

void pixel_fit(int *width, int *height, int max_width, int max_height)
{
    int64_t new_width = *width;
    int64_t new_height = *height;
    if (new_width > max_width) {
        new_height = new_height * max_width / new_width;
        new_width = max_width;
    }
    if (new_height > max_height) {
        new_width = new_width * max_height / new_height;
        new_height = max_height;
    }
    *width = new_width < 2 ? 2 : (int)(new_width / 2 * 2);
    *height = new_height < 2 ? 2 : (int)(new_height / 2 * 2);
}

bool pixel_convert(VideoPicture *out, const Pixels *pixels)
{
    bool same_size = out->width == pixels->width && out->height == pixels->height;
    size_t row_size = (size_t)out->width * PIXEL_BYTES;
    unsigned char *rows = NULL;
    Place *columns = NULL;
    if (!same_size) {
        rows = calloc(2, row_size);
        columns = malloc((size_t)out->width * sizeof *columns);
        if (rows == NULL || columns == NULL) {
            free(rows);
            free(columns);
            return false;
        }
        for (int x = 0; x < out->width; x++) {
            columns[x] = place_of(x, out->width, pixels->width);
        }
    }
    for (int y = 0; y < out->height; y += 2) {
        const unsigned char *pair[2];
        for (int i = 0; i < 2; i++) {
            if (same_size) {
                pair[i] = source_row(pixels, y + i);
            } else {
                unsigned char *row = rows + (size_t)i * row_size;
                scale_row(row, pixels, place_of(y + i, out->height, pixels->height), columns,
                          out->width);
                pair[i] = row;
            }
            convert_brightness(out->planes[0] + (ptrdiff_t)(y + i) * out->strides[0], pair[i],
                               out->width);
        }
        convert_colors(out->planes[1] + (ptrdiff_t)(y / 2) * out->strides[1],
                       out->planes[2] + (ptrdiff_t)(y / 2) * out->strides[2], pair[0], pair[1],
                       out->width);
    }
    free(rows);
    free(columns);
    return true;
}
