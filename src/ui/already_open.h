// The small window of a second copy, which only tells that Patchcord is already open.
#pragma once

#include <stdbool.h>

#define ALREADY_OPEN_WIDTH  460
#define ALREADY_OPEN_HEIGHT 200

// Tells whether the user wants to close it.
bool already_open_update(void);

// Draws it between BeginDrawing and EndDrawing.
void already_open_draw(void);
