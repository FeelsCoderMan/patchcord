// A field with the quality of a stream. A click opens a list with all of them.
#pragma once

#include "session/stream_quality.h"

#define QUALITY_MENU_WIDTH 168

typedef struct {
    StreamQuality quality;
    bool open;
} QualityMenu;

// Handles the mouse and Escape for a field at this place. True if they were only for the menu.
bool quality_menu_update(QualityMenu *menu, int x, int y);

// Draws the field, which is as high as a button. Call it last, because the list covers what is
// below.
void quality_menu_draw(const QualityMenu *menu, int x, int y);
