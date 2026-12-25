// Shows a code, and how long it still works.
#pragma once

#include "session/code.h"

// Rounds up, so that it does not give 0 while the code still works.
int code_seconds_left(const Code *code, int64_t now_ms);

// Draws the digits in two halves: "042 917".
void code_draw(const Code *code, int x, int y, int text_size);
