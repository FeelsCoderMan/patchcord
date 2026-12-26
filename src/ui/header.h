// The two computers at the top of a page, with the cable between them.
#pragma once

typedef struct {
    const char *label; // What it does, in a word or two.
    const char *name;
} HeaderSide;

// Draws them without a connection. The cable starts on the left, at the one that asks.
void header_draw_apart(const HeaderSide *left, const HeaderSide *right);
