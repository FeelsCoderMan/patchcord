#include "code_view.h"

#include "box.h"
#include "style.h"
#include "text.h"

#include <string.h>

#define MS_PER_SECOND 1000

typedef struct {
    int width;
    int height;
    int gap;
    int half_gap; // Between the halves, and added to gap.
    int digit_size;
} BoxSizes;

static const BoxSizes LARGE = {78, CODE_BOX_HEIGHT, 10, 20, 62};
static const BoxSizes SMALL = {36, CODE_SMALL_BOX_HEIGHT, 6, 10, 28};

int code_seconds_left(const Code *code, int64_t now_ms)
{
    int64_t left_ms = code->expires_ms > now_ms ? code->expires_ms - now_ms : 0;
    return (int)((left_ms + MS_PER_SECOND - 1) / MS_PER_SECOND);
}

void code_draw(const Code *code, int x, int y, int text_size)
{
    text_draw(TextFormat("%.3s %s", code->digits, code->digits + CODE_LENGTH / 2), x, y, text_size,
              COLOR_ACCENT);
}

static void draw_boxes(const char *digits, int x, int y, const BoxSizes *sizes)
{
    int typed = (int)strlen(digits);
    for (int i = 0; i < CODE_LENGTH; i++) {
        int left = x + i * (sizes->width + sizes->gap);
        left += i < CODE_LENGTH / 2 ? 0 : sizes->half_gap;
        Rectangle box = {(float)left, (float)y, (float)sizes->width, (float)sizes->height};
        box_fill(box, BOX_RADIUS, COLOR_FILL);
        if (i < typed) {
            const char digit[] = {digits[i],
                                  '\0'}; // TextFormat would reuse the memory of other texts.
            text_draw_centered(digit, left + sizes->width / 2,
                               y + (sizes->height - sizes->digit_size) / 2, sizes->digit_size,
                               COLOR_TEXT);
        } else if (i == typed) {
            box_outline(box, BOX_RADIUS, 2, COLOR_ACCENT);
        }
    }
}

void code_draw_boxes(const char *digits, int x, int y)
{
    int width = CODE_LENGTH * (LARGE.width + LARGE.gap) - LARGE.gap + LARGE.half_gap;
    draw_boxes(digits, x - width / 2, y, &LARGE);
}

void code_draw_small_boxes(const char *digits, int x, int y)
{
    draw_boxes(digits, x, y, &SMALL);
}
