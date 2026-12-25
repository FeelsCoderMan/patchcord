// A field where the user types a short text.
#pragma once

#include "raylib.h"

#include <stddef.h>

// Tells whether a key was pressed now, or is held down long enough to repeat.
bool key_typed(int key);

// Adds typed characters that are in allowed, and removes the last one on Backspace.
// The size of text includes the zero at the end. True if the text changed.
bool text_field_edit(char *text, size_t size, const char *allowed);

// Draws the field with the text in it.
void text_field_draw(Rectangle box, const char *text, int text_size);
