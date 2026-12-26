// A button. Make it again in every frame, so that it follows the size of the window.
#pragma once

#include "raylib.h"

#define BUTTON_HEIGHT 40

typedef enum {
    BUTTON_PLAIN,  // Only an outline.
    BUTTON_MAIN,   // For the most important action.
    BUTTON_SCREEN, // For the most important action while a screen is shared.
} ButtonLook;

typedef struct {
    Rectangle box;
    const char *text;
    ButtonLook look;
} Button;

// Makes a plain button that is as wide as its text needs.
Button button_make(int x, int y, const char *text);

// Makes the same button with another look.
Button button_with_look(Button button, ButtonLook look);

// Tells whether the mouse clicked it in this frame.
bool button_clicked(const Button *button);

// Draws it. One that is not enabled is grey.
void button_draw(const Button *button, bool enabled);
