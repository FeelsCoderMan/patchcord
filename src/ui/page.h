// Where the content of a page goes: to the right of the column.
#pragma once

#include "raylib.h"

#define COLUMN_WIDTH 190

// The part of the window without its margins. In a large window, it stays in the middle.
Rectangle page_area(void);

// The right end of a row that is as wide as the page, for something of this width.
float page_right(float width);
