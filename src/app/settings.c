#include "settings.h"

#include <string.h>

#define FILE_NAME    "settings.txt"
#define NEW_NAME     "settings.new"
#define FOLDER_KEY   "folder="
// With the number of rows, such as "quality=1080".
#define QUALITY_KEY  "quality="
#define QUALITY_SIZE 16
// "updates=no" switches the question to GitHub off.
#define UPDATES_KEY  "updates="
#define UPDATES_ON   "yes"
#define UPDATES_OFF  "no"
#define LINE_SIZE    (sizeof(FOLDER_KEY) + PATH_SIZE)

static void read_folder(Settings *out, const char *text)
{
    size_t size = strlen(text) + 1;
    if (size <= sizeof out->folder.text) {
        memcpy(out->folder.text, text, size);
    }
}

static void read_quality(Settings *out, const char *text)
{
    for (int i = 0; i < STREAM_QUALITY_COUNT; i++) {
        char rows[QUALITY_SIZE];
        (void)snprintf(rows, sizeof rows, "%d", stream_quality_format((StreamQuality)i).height);
        if (strcmp(text, rows) == 0) {
            out->quality = (StreamQuality)i;
        }
    }
}

// Takes one line, such as "folder=/home/me/Inbox". Others may come from a newer version.
static void read_line(Settings *out, char *line)
{
    char *end = strpbrk(line, "\r\n");
    if (end == NULL) {
        return; // Without its end, the line may not be complete.
    }
    *end = '\0';
    if (strncmp(line, FOLDER_KEY, strlen(FOLDER_KEY)) == 0) {
        read_folder(out, line + strlen(FOLDER_KEY));
    } else if (strncmp(line, QUALITY_KEY, strlen(QUALITY_KEY)) == 0) {
        read_quality(out, line + strlen(QUALITY_KEY));
    } else if (strcmp(line, UPDATES_KEY UPDATES_OFF) == 0) {
        out->updates = false;
    }
}

void settings_load(Settings *out, const char *settings_folder)
{
    *out = (Settings){.quality = STREAM_QUALITY_DEFAULT, .updates = true};
    Path path;
    FILE *file = path_join(&path, settings_folder, FILE_NAME) ? path_open(path.text, "rb") : NULL;
    if (file == NULL) {
        return;
    }
    char line[LINE_SIZE];
    while (fgets(line, sizeof line, file) != NULL) {
        read_line(out, line);
    }
    (void)fclose(file); // Nothing was written, so nothing can be lost.
}

bool settings_save(const Settings *settings, const char *settings_folder)
{
    Path path;
    Path new_path;
    // A folder on Linux may have a line break in its name, which would break the file.
    if (strpbrk(settings->folder.text, "\r\n") != NULL ||
        !path_join(&path, settings_folder, FILE_NAME) ||
        !path_join(&new_path, settings_folder, NEW_NAME) || !path_make_folder(settings_folder)) {
        return false;
    }
    FILE *file = path_open(new_path.text, "wb");
    if (file == NULL) {
        return false;
    }
    bool written = fprintf(file, FOLDER_KEY "%s\n" QUALITY_KEY "%d\n" UPDATES_KEY "%s\n",
                           settings->folder.text, stream_quality_format(settings->quality).height,
                           settings->updates ? UPDATES_ON : UPDATES_OFF) > 0;
    // Closing writes it, so a full disk may show up only here.
    written = fclose(file) == 0 && written;
    if (!written || !path_replace(new_path.text, path.text)) {
        path_remove(new_path.text);
        return false;
    }
    return true;
}

// Uses the changed settings only if they are saved.
static bool change(Settings *settings, const Settings *changed, const char *settings_folder)
{
    if (!settings_save(changed, settings_folder)) {
        return false;
    }
    *settings = *changed;
    return true;
}

bool settings_set_quality(Settings *settings, StreamQuality quality, const char *settings_folder)
{
    Settings changed = *settings;
    changed.quality = quality;
    return change(settings, &changed, settings_folder);
}

bool settings_set_updates(Settings *settings, bool updates, const char *settings_folder)
{
    Settings changed = *settings;
    changed.updates = updates;
    return change(settings, &changed, settings_folder);
}

Path settings_save_folder(const Settings *settings)
{
    Path folder = settings->folder;
    if (folder.text[0] == '\0' && !path_downloads(&folder)) {
        folder.text[0] = '\0';
    }
    return folder;
}
