// Where the content of a page goes: to the right of the column.
#pragma once

#include "raylib.h"

#define COLUMN_WIDTH 190

// The part of the window without its margins. In a large window, it stays in the middle.
Rectangle page_area(void);

// The right end of a row that is as wide as the page, for something of this width.
float page_right(float width);

// The middle of the page from left to right.
int page_center(void);

// Draws a headline in the middle. The format has a %s for the name of the other device. If that
// is too long, no_name appears instead.
void page_draw_headline(const char *format, const char *name, const char *no_name, int y);
