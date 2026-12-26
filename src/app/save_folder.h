// Finds out whether received files can be saved in a folder.
#pragma once

typedef enum {
    SAVE_FOLDER_UNKNOWN, // There is no answer yet.
    SAVE_FOLDER_OK,
    SAVE_FOLDER_MISSING,
    SAVE_FOLDER_REFUSED, // It exists, but saving there is not possible.
} SaveFolderState;

// Makes a small file in the folder and deletes it again. This can take long on a network drive, so
// the window uses folder_check.h.
SaveFolderState save_folder_check(const char *folder);
