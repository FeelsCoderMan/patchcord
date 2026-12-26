// Draws all text, with a font that also has the letters of Turkish, Greek, Russian and Vietnamese.
// Text that is larger than TEXT_SIZE is always bold. Above HEADING_SIZE, it is only for our own
// words and codes.
#pragma once

#include "raylib.h"

// Call these after InitWindow and before CloseWindow.
void text_load(void);
void text_unload(void);

// A letter that the font does not have is drawn as "?".
void text_draw(const char *text, int x, int y, int size, Color color);
void text_draw_bold(const char *text, int x, int y, int size, Color color);

// Draws bold text of TEXT_SIZE, and cuts it off after this width.
void text_draw_cut(const char *text, int x, int y, int width, Color color);

// Draws text with its middle at x.
void text_draw_centered(const char *text, int x, int y, int size, Color color);

// The width in pixels.
int text_width(const char *text, int size);
int text_width_bold(const char *text, int size);
