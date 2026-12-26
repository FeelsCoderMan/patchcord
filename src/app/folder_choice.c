#include "folder_choice.h"

#include "platform/clock.h"

#include <string.h>

// A check that takes longer than this is worth telling the user.
#define SLOW_MS 200

static void start_check(FolderChoice *choice, const Settings *settings)
{
    folder_check_stop(choice->check);
    choice->check = folder_check_start(settings);
    choice->check_start_ms = clock_now_ms();
    choice->slow = false;
}

void folder_choice_start(FolderChoice *out, const Path *settings_folder)
{
    *out = (FolderChoice){.settings_folder = *settings_folder};
    settings_load(&out->settings, settings_folder->text);
    out->folder = out->settings.folder;
    folder_choice_refresh(out);
}

void folder_choice_refresh(FolderChoice *choice)
{
    choice->problem = FOLDER_PROBLEM_NONE;
    if (choice->check != NULL) {
        return; // Its result is new enough.
    }
    choice->is_new = false;
    start_check(choice, &choice->settings);
    if (choice->check == NULL) {
        choice->state = SAVE_FOLDER_REFUSED;
    }
}

void folder_choice_set(FolderChoice *choice, const char *folder)
{
    choice->problem = FOLDER_PROBLEM_NONE;
    Settings settings = choice->settings;
    size_t size = strlen(folder) + 1;
    if (size > sizeof settings.folder.text) {
        choice->problem = FOLDER_PROBLEM_REFUSED;
        return;
    }
    memcpy(settings.folder.text, folder, size);
    choice->wanted = settings.folder;
    choice->is_new = true;
    start_check(choice, &settings);
    if (choice->check == NULL) {
        choice->problem = FOLDER_PROBLEM_REFUSED;
    }
}

bool folder_choice_is_checking(const FolderChoice *choice)
{
    return choice->check != NULL;
}

void folder_choice_ask(FolderChoice *choice, void *window)
{
    if (choice->dialog == NULL) {
        choice->dialog = file_dialog_open(window, FILE_DIALOG_FOLDER);
        choice->problem = choice->dialog == NULL ? FOLDER_PROBLEM_NO_DIALOG : FOLDER_PROBLEM_NONE;
    }
}

static void close_dialog(FolderChoice *choice)
{
    file_dialog_close(choice->dialog);
    choice->dialog = NULL;
}

static void update_dialog(FolderChoice *choice)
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
    close_dialog(choice);
}

// Remembers the wanted folder. The other settings may have changed during the check.
static bool save_wanted(FolderChoice *choice)
{
    Settings settings = choice->settings;
    settings.folder = choice->wanted;
    if (!settings_save(&settings, choice->settings_folder.text)) {
        return false;
    }
    choice->settings = settings;
    return true;
}

static void update_check(FolderChoice *choice)
{
    if (choice->check == NULL) {
        return;
    }
    FolderCheckResult result;
    if (!folder_check_result(choice->check, &result)) {
        choice->slow = clock_now_ms() - choice->check_start_ms > SLOW_MS;
        if (choice->slow && !choice->is_new) {
            choice->state = SAVE_FOLDER_UNKNOWN;
        }
        return;
    }
    folder_check_stop(choice->check);
    choice->check = NULL;
    choice->slow = false;
    if (choice->is_new && result.state != SAVE_FOLDER_OK) {
        choice->problem = FOLDER_PROBLEM_REFUSED;
    } else if (choice->is_new && !save_wanted(choice)) {
        choice->problem = FOLDER_PROBLEM_NOT_SAVED;
    } else {
        choice->folder = result.folder;
        choice->state = result.state;
    }
}

void folder_choice_update(FolderChoice *choice)
{
    update_dialog(choice);
    update_check(choice);
}

void folder_choice_stop(FolderChoice *choice)
{
    close_dialog(choice);
    folder_check_stop(choice->check);
    choice->check = NULL;
}
