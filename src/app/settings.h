// What the user chose on the settings page. It stays in a small text file.
#pragma once

#include "platform/path.h"

typedef struct {
    Path folder; // For received files. Empty for Downloads.
} Settings;

// Reads the file in this folder. What is missing or not valid gets its default.
void settings_load(Settings *out, const char *settings_folder);

// Writes the file, and makes the folder if it is missing. False if that is not possible. Then the
// old file stays as it was.
bool settings_save(const Settings *settings, const char *settings_folder);

// The folder where received files go now. Empty if it is Downloads and that does not exist.
Path settings_save_folder(const Settings *settings);
