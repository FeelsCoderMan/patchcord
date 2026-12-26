// The page with the settings.
#pragma once

#include "app/save_folder.h"
#include "app/settings.h"

// Start with everything set to 0.
typedef struct {
    Path folder; // For received files. Empty if there is none.
    SaveFolderState folder_state;
} SettingsScreen;

// Looks up what the page shows. Call it when the page opens.
void settings_screen_open(SettingsScreen *screen, const Settings *settings);

// Draws the page between BeginDrawing and EndDrawing.
void settings_screen_draw(const SettingsScreen *screen);
