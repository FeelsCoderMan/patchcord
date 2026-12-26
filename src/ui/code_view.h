// Shows a code, and how long it still works.
#pragma once

#include "session/code.h"

// Rounds up, so that it does not give 0 while the code still works.
int code_seconds_left(const Code *code, int64_t now_ms);

// Draws the digits in two halves: "042 917".
void code_draw(const Code *code, int x, int y, int text_size);

#define CODE_BOX_HEIGHT       100
#define CODE_SMALL_BOX_HEIGHT 48

// Draws each digit in a box, in two halves with their middle at x. If digits are missing, the box
// of the next one has a yellow edge.
void code_draw_boxes(const char *digits, int x, int y);

// The same in small, for a panel, with the left side at x.
void code_draw_small_boxes(const char *digits, int x, int y);
