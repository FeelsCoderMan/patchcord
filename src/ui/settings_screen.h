// The page with the settings.
#pragma once

#include "app/folder_choice.h"

// Start with everything set to 0, each time the page opens.
typedef struct {
    bool menu_open; // The one for the quality.
    // The last choice could not be remembered, so the old one stays.
    bool quality_not_saved;
    bool updates_not_saved;
} SettingsScreen;

// Handles the mouse. True if the user chose another quality.
bool settings_screen_update(SettingsScreen *screen, FolderChoice *folder);

// Draws the page. Call it between BeginDrawing and EndDrawing.
void settings_screen_draw(const SettingsScreen *screen, const FolderChoice *folder);
