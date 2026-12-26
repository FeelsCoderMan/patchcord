// The folder for received files, and the dialog where the user chooses another one.
#pragma once

#include "folder_check.h"
#include "platform/file_dialog.h"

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
    FolderCheck *check; // NULL if none is running.
    int64_t check_start_ms;
    bool slow;   // The check takes so long that the user should know.
    bool is_new; // It is about the wanted folder, not about the one in use.
    Path wanted;
} FolderChoice;

// Loads the settings from their folder and starts to check the folder for received files.
void folder_choice_start(FolderChoice *out, const Path *settings_folder);

// Starts to check the folder again, and forgets the last problem.
void folder_choice_refresh(FolderChoice *choice);

// Opens the dialog, if it is not open yet. Window is what GetWindowHandle of raylib gives.
void folder_choice_ask(FolderChoice *choice, void *window);

// Takes what the user chose in the dialog, and the result of a check. Call it often.
void folder_choice_update(FolderChoice *choice);

// Checks this folder, and then uses it from now on, also after a restart. An empty text stands for
// Downloads. If that is not possible, the old folder stays.
void folder_choice_set(FolderChoice *choice, const char *folder);

// Tells whether a check is still running.
bool folder_choice_is_checking(const FolderChoice *choice);

// Closes the dialog and forgets the check.
void folder_choice_stop(FolderChoice *choice);
