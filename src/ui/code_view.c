#include "code_view.h"

#include "style.h"
#include "text.h"

#define MS_PER_SECOND 1000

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
