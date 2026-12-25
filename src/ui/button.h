// A button. Make it again in every frame, so that it follows the size of the window.
#pragma once

#include "raylib.h"

#define BUTTON_HEIGHT 40

typedef struct {
    Rectangle box;
    const char *text;
} Button;

// Makes a button that is as wide as its text needs.
Button button_make(int x, int y, const char *text);

// Tells whether the mouse clicked it in this frame.
bool button_clicked(const Button *button);

// Draws it. One that is not enabled is grey.
void button_draw(const Button *button, bool enabled);
