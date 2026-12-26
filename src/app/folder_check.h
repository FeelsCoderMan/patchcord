// Checks the folder for received files on its own thread, because a network drive that does not
// answer can keep it waiting for a long time.
#pragma once

#include "save_folder.h"
#include "settings.h"

typedef struct FolderCheck FolderCheck;

typedef struct {
    Path folder; // Where the files would go. Empty if there is no Downloads folder.
    SaveFolderState state;
} FolderCheckResult;

// Starts to check the folder of these settings. NULL if that is not possible.
FolderCheck *folder_check_start(const Settings *settings);

// False as long as there is no result.
bool folder_check_result(const FolderCheck *check, FolderCheckResult *out);

// Frees it, and never waits. Also takes NULL.
void folder_check_stop(FolderCheck *check);
