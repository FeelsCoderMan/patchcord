#include "file_dialog.h"
#include "path.h"
#include "portal_linux.h"

#include <stdlib.h>

struct FileDialog {
    sd_bus *bus; // Only for this dialog. Closing it also closes the dialog.
    FileDialogState state;
    PathList paths;
};

// The portal took the request, or could not. What the user chose comes later.
static int on_reply(sd_bus_message *reply, void *data, sd_bus_error *error)
{
    (void)error;
    FileDialog *dialog = data;
    if (sd_bus_message_is_method_error(reply, NULL) > 0) {
        dialog->state = FILE_DIALOG_FAILED;
    }
    return 0;
}

// Reads the list of files, which are URIs such as "file:///home/me/a.txt".
static bool read_files(FileDialog *dialog, sd_bus_message *message)
{
    if (!portal_find_value(message, "uris") ||
        sd_bus_message_enter_container(message, 'v', "as") <= 0 ||
        sd_bus_message_enter_container(message, 'a', "s") <= 0) {
        return false;
    }
    const char *uri;
    while (sd_bus_message_read(message, "s", &uri) > 0) {
        Path path;
        if (path_from_uri(&path, uri) && !path_list_add(&dialog->paths, path.text)) {
            return false;
        }
    }
    return dialog->paths.count > 0;
}

static int on_response(sd_bus_message *message, void *data, sd_bus_error *error)
{
    (void)error;
    FileDialog *dialog = data;
    uint32_t response;
    if (dialog->state != FILE_DIALOG_OPEN) {
        return 0;
    }
    bool valid = sd_bus_message_read(message, "u", &response) >= 0;
    if (valid && response == PORTAL_CANCELLED) {
        dialog->state = FILE_DIALOG_CANCELLED;
    } else {
        bool chosen = valid && response == PORTAL_OK && read_files(dialog, message);
        dialog->state = chosen ? FILE_DIALOG_CHOSEN : FILE_DIALOG_FAILED;
    }
    return 0;
}

static bool request_files(FileDialog *dialog, FileDialogKind kind)
{
    bool folder = kind == FILE_DIALOG_FOLDER;
    // The empty text is our window, which the dialog could stay above.
    return sd_bus_call_method_async(dialog->bus, NULL, PORTAL, PORTAL_PATH,
                                    "org.freedesktop.portal.FileChooser", "OpenFile", on_reply,
                                    dialog, "ssa{sv}", "",
                                    folder ? FILE_DIALOG_FOLDER_TITLE : FILE_DIALOG_FILES_TITLE, 1,
                                    folder ? "directory" : "multiple", "b", 1) >= 0;
}

FileDialog *file_dialog_open(void *window, FileDialogKind kind)
{
    (void)window;
    FileDialog *dialog = calloc(1, sizeof *dialog);
    if (dialog == NULL) {
        return NULL;
    }
    if (sd_bus_open_user(&dialog->bus) < 0 || !portal_listen(dialog->bus, on_response, dialog) ||
        !request_files(dialog, kind)) {
        file_dialog_close(dialog);
        return NULL;
    }
    return dialog;
}

FileDialogState file_dialog_update(FileDialog *dialog)
{
    if (!portal_process(dialog->bus) && dialog->state == FILE_DIALOG_OPEN) {
        dialog->state = FILE_DIALOG_FAILED;
    }
    return dialog->state;
}

const PathList *file_dialog_paths(const FileDialog *dialog)
{
    return &dialog->paths;
}

void file_dialog_close(FileDialog *dialog)
{
    if (dialog != NULL) {
        sd_bus_close_unref(dialog->bus);
        path_list_clear(&dialog->paths);
        free(dialog);
    }
}
