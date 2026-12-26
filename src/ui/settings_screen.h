// The page with the settings.
#pragma once

#include "app/folder_choice.h"

// Handles the mouse.
void settings_screen_update(FolderChoice *folder);

// Draws the page between BeginDrawing and EndDrawing.
void settings_screen_draw(const FolderChoice *folder);
