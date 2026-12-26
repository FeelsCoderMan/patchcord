// The two computers at the top of a page, with the cable between them.
#pragma once

#include "button.h"

// Where the content below a joined header starts.
#define HEADER_BOTTOM 156

typedef struct {
    const char *label; // What it does, in a word or two.
    const char *name;
} HeaderSide;

// Draws them without a connection. The cable starts on the left, at the one that asks.
void header_draw_apart(const HeaderSide *left, const HeaderSide *right);

// Draws them with a connection, and the button that ends it. A shared screen has its own cable.
void header_draw_joined(const HeaderSide *left, const HeaderSide *right, bool shared);

// The button in the middle, below the cable.
Button header_disconnect_button(void);
