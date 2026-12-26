// The dialog of Windows blocks until the user is done, so it has its own thread.
#define COBJMACROS
#include "file_dialog.h"
#include "path.h"

#include <windows.h>
#include <pthread.h>
#include <shobjidl.h>
#include <stdatomic.h>
#include <stdlib.h>

// Makes the text of a macro wide.
#define WIDE_TEXT(text) L##text
#define WIDE(text)      WIDE_TEXT(text)

// How often the thread looks whether our window wants the dialog to close.
#define CLOSING_EVERY_MS 100

struct FileDialog {
    HWND window;
    FileDialogKind kind;
    atomic_int users; // Our window and the thread. The last one frees it.
    atomic_int state;
    atomic_bool closing; // Our window no longer wants an answer.
    PathList paths;      // Belongs to the thread until the state changes.
};

// The dialog of the thread that runs. A timer of Windows cannot carry a pointer.
static _Thread_local FileDialog *current;

static void release(FileDialog *dialog)
{
    if (atomic_fetch_sub(&dialog->users, 1) == 1) {
        path_list_clear(&dialog->paths);
        free(dialog);
    }
}

static bool add_item(PathList *paths, IShellItem *item)
{
    PWSTR wide = NULL;
    if (FAILED(IShellItem_GetDisplayName(item, SIGDN_FILESYSPATH, &wide))) {
        return false;
    }
    Path path;
    bool ok = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide, -1, path.text, PATH_SIZE,
                                  NULL, NULL) > 0 &&
              path_list_add(paths, path.text);
    CoTaskMemFree(wide);
    return ok;
}

static bool read_files(FileDialog *dialog, IFileOpenDialog *files)
{
    IShellItemArray *items = NULL;
    DWORD count = 0;
    if (FAILED(IFileOpenDialog_GetResults(files, &items))) {
        return false;
    }
    (void)IShellItemArray_GetCount(items, &count);
    for (DWORD i = 0; i < count; i++) {
        IShellItem *item = NULL;
        if (SUCCEEDED(IShellItemArray_GetItemAt(items, i, &item))) {
            (void)add_item(&dialog->paths, item);
            IShellItem_Release(item);
        }
    }
    IShellItemArray_Release(items);
    return dialog->paths.count > 0;
}

static BOOL CALLBACK close_window(HWND window, LPARAM data)
{
    (void)data;
    PostMessageW(window, WM_CLOSE, 0, 0);
    return TRUE;
}

// Runs on the thread of the dialog while it is open. It asks again and again, because the dialog
// may still be starting, or show a message of its own.
static void CALLBACK close_if_unwanted(HWND window, UINT message, UINT_PTR timer, DWORD time)
{
    (void)window;
    (void)message;
    (void)timer;
    (void)time;
    if (atomic_load(&current->closing)) {
        EnumThreadWindows(GetCurrentThreadId(), close_window, 0);
    }
}

// Adds our options to those that Windows sets. One of them keeps the chosen folder from becoming
// the current one, which would keep a USB stick in use.
static bool set_options(IFileOpenDialog *files, FILEOPENDIALOGOPTIONS ours)
{
    FILEOPENDIALOGOPTIONS options = 0;
    return SUCCEEDED(IFileOpenDialog_GetOptions(files, &options)) &&
           SUCCEEDED(IFileOpenDialog_SetOptions(files, options | FOS_NOCHANGEDIR | ours));
}

// Shows the dialog and waits for the user.
static FileDialogState ask(FileDialog *dialog)
{
    IFileOpenDialog *files = NULL;
    if (FAILED(CoCreateInstance(&CLSID_FileOpenDialog, NULL, CLSCTX_INPROC_SERVER,
                                &IID_IFileOpenDialog, (void **)&files))) {
        return FILE_DIALOG_FAILED;
    }
    FileDialogState state = FILE_DIALOG_FAILED;
    bool folder = dialog->kind == FILE_DIALOG_FOLDER;
    // Only real files and folders, because we need what is on the disk.
    FILEOPENDIALOGOPTIONS options = FOS_FORCEFILESYSTEM |
                                    (folder ? FOS_PICKFOLDERS | FOS_PATHMUSTEXIST
                                            : FOS_ALLOWMULTISELECT | FOS_FILEMUSTEXIST);
    const wchar_t *title = folder ? WIDE(FILE_DIALOG_FOLDER_TITLE) : WIDE(FILE_DIALOG_FILES_TITLE);
    if (set_options(files, options) && !atomic_load(&dialog->closing) &&
        SUCCEEDED(IFileOpenDialog_SetTitle(files, title))) {
        UINT_PTR timer = SetTimer(NULL, 0, CLOSING_EVERY_MS, close_if_unwanted);
        HRESULT result = IFileOpenDialog_Show(files, dialog->window);
        KillTimer(NULL, timer);
        if (FAILED(result) && HRESULT_CODE(result) == ERROR_CANCELLED) {
            state = FILE_DIALOG_CANCELLED;
        } else if (SUCCEEDED(result) && read_files(dialog, files)) {
            state = FILE_DIALOG_CHOSEN;
        }
    }
    IFileOpenDialog_Release(files);
    return state;
}

static void *run(void *data)
{
    FileDialog *dialog = data;
    current = dialog;
    FileDialogState state = FILE_DIALOG_FAILED;
    if (SUCCEEDED(CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE))) {
        state = ask(dialog);
        CoUninitialize();
    }
    atomic_store(&dialog->state, (int)state);
    release(dialog);
    return NULL;
}

FileDialog *file_dialog_open(void *window, FileDialogKind kind)
{
    FileDialog *dialog = calloc(1, sizeof *dialog);
    if (dialog == NULL) {
        return NULL;
    }
    dialog->window = window;
    dialog->kind = kind;
    atomic_store(&dialog->users, 2);
    pthread_t thread;
    if (pthread_create(&thread, NULL, run, dialog) != 0) {
        free(dialog);
        return NULL;
    }
    pthread_detach(thread);
    return dialog;
}

FileDialogState file_dialog_update(FileDialog *dialog)
{
    return (FileDialogState)atomic_load(&dialog->state);
}

const PathList *file_dialog_paths(const FileDialog *dialog)
{
    return &dialog->paths;
}

void file_dialog_close(FileDialog *dialog)
{
    if (dialog == NULL) {
        return;
    }
    // Nobody waits here for the thread, so our window never hangs.
    atomic_store(&dialog->closing, true);
    release(dialog);
}
