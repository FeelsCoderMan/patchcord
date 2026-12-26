// Lets the user choose files in the dialog of the system. Our window goes on meanwhile.
#pragma once

#include <stdbool.h>
#include <stddef.h>

typedef enum {
    FILE_DIALOG_OPEN,
    FILE_DIALOG_CHOSEN,
    FILE_DIALOG_CANCELLED,
    FILE_DIALOG_FAILED, // The system has no such dialog, or an error happened.
} FileDialogState;

// Start with everything set to 0.
typedef struct {
    char **items;
    size_t count;
    size_t capacity;
} PathList;

typedef struct FileDialog FileDialog;

// Opens the dialog. Window is what GetWindowHandle of raylib gives. NULL if that is not possible.
FileDialog *file_dialog_open(void *window);

// Call it often. It never waits.
FileDialogState file_dialog_update(FileDialog *dialog);

// What the user chose, after FILE_DIALOG_CHOSEN. Valid until file_dialog_close.
const PathList *file_dialog_paths(const FileDialog *dialog);

// Frees the dialog, and closes it if it is still open. NULL does nothing.
void file_dialog_close(FileDialog *dialog);

// Adds a copy of the path. False if there is no memory.
bool path_list_add(PathList *list, const char *path);
void path_list_clear(PathList *list);
