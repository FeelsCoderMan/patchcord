// The page with the settings.
#pragma once

#include "platform/path.h"

// Start with everything set to 0.
typedef struct {
    Path folder; // For received files. Empty if there is none.
} SettingsScreen;

// Looks up what the page shows. Call it when the page opens.
void settings_screen_open(SettingsScreen *screen);

// Draws the page between BeginDrawing and EndDrawing.
void settings_screen_draw(const SettingsScreen *screen);
