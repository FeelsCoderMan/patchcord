#include "test_picture.h"

#include <string.h>

typedef struct {
    unsigned char planes[VIDEO_PLANES]; // Brightness, blue and red.
} Color;

// White, yellow, cyan, green, magenta, red, blue and black, as on an old television.
static const Color BARS[] = {
    {{235, 128, 128}}, {{210, 16, 146}}, {{170, 166, 16}}, {{145, 54, 34}},
    {{106, 202, 222}}, {{81, 90, 240}},  {{41, 240, 110}}, {{16, 128, 128}},
};
#define BAR_COUNT ((int)(sizeof BARS / sizeof BARS[0]))

static const Color BOX = {{235, 128, 128}};

// How far things move with each step, in pixels. Even, because colors have half the size.
#define BAR_STEP 4
#define BOX_STEP 8
// The side of the box is this part of the height.
#define BOX_PART 5

// Fills a rectangle. All numbers are in pixels of the brightness plane.
static void fill(VideoPicture *picture, Color color, int left, int top, int width, int height)
{
    for (int i = 0; i < VIDEO_PLANES; i++) {
        int scale = i == 0 ? 1 : 2;
        for (int y = top / scale; y < (top + height) / scale; y++) {
            memset(picture->planes[i] + (ptrdiff_t)y * picture->strides[i] + left / scale,
                   color.planes[i], (size_t)(width / scale));
        }
    }
}

// Goes from 0 to the end and back again: with 3 as the end it gives 0, 1, 2, 3, 2, 1, 0.
static int there_and_back(int position, int end)
{
    int place = position % (2 * end);
    return place <= end ? place : 2 * end - place;
}

void test_picture_draw(VideoPicture *picture, int step)
{
    int bar_width = picture->width / BAR_COUNT;
    int offset = step * BAR_STEP % picture->width;
    for (int i = 0; i < BAR_COUNT; i++) {
        // The part that leaves on the right comes back on the left.
        int left = (i * bar_width + offset) % picture->width;
        int inside = picture->width - left < bar_width ? picture->width - left : bar_width;
        fill(picture, BARS[i], left, 0, inside, picture->height);
        fill(picture, BARS[i], 0, 0, bar_width - inside, picture->height);
    }
    int side = picture->height / BOX_PART;
    int left = there_and_back(step * BOX_STEP, picture->width - side);
    int top = there_and_back(step * BOX_STEP, picture->height - side);
    fill(picture, BOX, left, top, side, side);
}
