// The folder for received files, and the dialog where the user chooses another one.
#pragma once

#include "platform/file_dialog.h"
#include "save_folder.h"
#include "settings.h"

// Why the last choice did not work. The folder before it stays.
typedef enum {
    FOLDER_PROBLEM_NONE,
    FOLDER_PROBLEM_NO_DIALOG,
    FOLDER_PROBLEM_REFUSED,   // Files cannot be saved in the chosen folder.
    FOLDER_PROBLEM_NOT_SAVED, // The settings file cannot be written.
} FolderProblem;

typedef struct {
    Settings settings;
    Path settings_folder;
    Path folder;           // Where the next files are saved. Empty if there is no Downloads folder.
    SaveFolderState state; // Of the folder, when it was checked last.
    FolderProblem problem;
    FileDialog *dialog; // NULL if it is not open.
} FolderChoice;

// Loads the settings from their folder and checks the folder for received files.
void folder_choice_start(FolderChoice *out, const Path *settings_folder);

// Checks the folder again, and forgets the last problem.
void folder_choice_refresh(FolderChoice *choice);

// Opens the dialog, if it is not open yet. Window is what GetWindowHandle of raylib gives.
void folder_choice_ask(FolderChoice *choice, void *window);

// Takes what the user chose in the dialog. Call it often.
void folder_choice_update(FolderChoice *choice);

// Uses this folder from now on, also after a restart. An empty text stands for Downloads. False,
// and the old folder stays, if that is not possible.
bool folder_choice_set(FolderChoice *choice, const char *folder);

// Closes the dialog.
void folder_choice_stop(FolderChoice *choice);
