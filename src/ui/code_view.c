#include "code_view.h"

#include "box.h"
#include "style.h"
#include "text.h"

#include <string.h>

#define MS_PER_SECOND 1000
#define BOX_WIDTH     78
#define BOX_STEP      (BOX_WIDTH + GAP)
#define HALF_GAP      20 // Between the halves, and added to GAP.
#define DIGIT_SIZE    62
#define ALL_WIDTH     (CODE_LENGTH * BOX_STEP - GAP + HALF_GAP)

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

void code_draw_boxes(const char *digits, int x, int y)
{
    int typed = (int)strlen(digits);
    for (int i = 0; i < CODE_LENGTH; i++) {
        int left = x - ALL_WIDTH / 2 + i * BOX_STEP + (i < CODE_LENGTH / 2 ? 0 : HALF_GAP);
        Rectangle box = {(float)left, (float)y, BOX_WIDTH, CODE_BOX_HEIGHT};
        box_fill(box, BOX_RADIUS, COLOR_FILL);
        if (i < typed) {
            text_draw_centered(TextFormat("%c", digits[i]), left + BOX_WIDTH / 2,
                               y + (CODE_BOX_HEIGHT - DIGIT_SIZE) / 2, DIGIT_SIZE, COLOR_TEXT);
        } else if (i == typed) {
            box_outline(box, BOX_RADIUS, 2, COLOR_ACCENT);
        }
    }
}
