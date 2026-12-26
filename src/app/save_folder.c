#include "save_folder.h"

#include "platform/path.h"

// The test file gets another number if one of its names is taken.
#define NUMBER_MAX    100
#define NAME_SIZE     32
#define TEST_CONTENTS "test"

SaveFolderState save_folder_check(const char *folder)
{
    if (folder[0] == '\0' || !path_folder_exists(folder)) {
        return SAVE_FOLDER_MISSING;
    }
    FILE *file = NULL;
    Path path;
    for (int i = 1; i <= NUMBER_MAX && file == NULL; i++) {
        char name[NAME_SIZE];
        (void)snprintf(name, sizeof name, "patchcord-test-%d.tmp", i);
        if (!path_join(&path, folder, name)) {
            return SAVE_FOLDER_REFUSED;
        }
        file = path_open_new(path.text);
    }
    if (file == NULL) {
        return SAVE_FOLDER_REFUSED;
    }
    bool written = fputs(TEST_CONTENTS, file) >= 0;
    // Closing writes it, so a full disk may show up only here.
    written = fclose(file) == 0 && written;
    return path_remove(path.text) && written ? SAVE_FOLDER_OK : SAVE_FOLDER_REFUSED;
}
