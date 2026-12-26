#include "folder_choice.h"

#include <string.h>

void folder_choice_start(FolderChoice *out, const Path *settings_folder)
{
    *out = (FolderChoice){.settings_folder = *settings_folder};
    settings_load(&out->settings, settings_folder->text);
    folder_choice_refresh(out);
}

void folder_choice_refresh(FolderChoice *choice)
{
    choice->folder = settings_save_folder(&choice->settings);
    choice->state = save_folder_check(choice->folder.text);
    choice->problem = FOLDER_PROBLEM_NONE;
}

void folder_choice_ask(FolderChoice *choice, void *window)
{
    if (choice->dialog == NULL) {
        choice->dialog = file_dialog_open(window, FILE_DIALOG_FOLDER);
        choice->problem = choice->dialog == NULL ? FOLDER_PROBLEM_NO_DIALOG : FOLDER_PROBLEM_NONE;
    }
}

void folder_choice_update(FolderChoice *choice)
{
    FileDialogState state = choice->dialog == NULL ? FILE_DIALOG_OPEN
                                                   : file_dialog_update(choice->dialog);
    if (state == FILE_DIALOG_OPEN) {
        return;
    }
    if (state == FILE_DIALOG_CHOSEN) {
        folder_choice_set(choice, file_dialog_paths(choice->dialog)->items[0]);
    } else if (state == FILE_DIALOG_FAILED) {
        choice->problem = FOLDER_PROBLEM_NO_DIALOG;
    }
    folder_choice_stop(choice);
}

bool folder_choice_set(FolderChoice *choice, const char *folder)
{
    Settings settings = choice->settings;
    size_t size = strlen(folder) + 1;
    if (size > sizeof settings.folder.text) {
        choice->problem = FOLDER_PROBLEM_REFUSED;
        return false;
    }
    memcpy(settings.folder.text, folder, size);
    Path place = settings_save_folder(&settings);
    if (save_folder_check(place.text) != SAVE_FOLDER_OK) {
        choice->problem = FOLDER_PROBLEM_REFUSED;
        return false;
    }
    if (!settings_save(&settings, choice->settings_folder.text)) {
        choice->problem = FOLDER_PROBLEM_NOT_SAVED;
        return false;
    }
    choice->settings = settings;
    folder_choice_refresh(choice);
    return true;
}

void folder_choice_stop(FolderChoice *choice)
{
    file_dialog_close(choice->dialog);
    choice->dialog = NULL;
}
