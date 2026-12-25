#include "path.h"

#include <windows.h>
#include <shlobj.h>

// Windows uses UTF-16 for names.
typedef struct {
    wchar_t text[PATH_SIZE];
} WideText;

static bool to_wide(WideText *out, const char *text)
{
    return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, out->text, PATH_SIZE) > 0;
}

static bool to_utf8(Path *out, const wchar_t *text)
{
    return WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text, -1, out->text, PATH_SIZE, NULL,
                               NULL) > 0;
}

static bool folder_exists(const wchar_t *path)
{
    DWORD attributes = GetFileAttributesW(path);
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

bool path_downloads(Path *out)
{
    PWSTR folder = NULL;
    bool ok = SHGetKnownFolderPath(&FOLDERID_Downloads, 0, NULL, &folder) == S_OK &&
              folder_exists(folder) && to_utf8(out, folder);
    CoTaskMemFree(folder);
    return ok;
}

FILE *path_open(const char *path, const char *mode)
{
    WideText wide_path;
    WideText wide_mode;
    if (!to_wide(&wide_path, path) || !to_wide(&wide_mode, mode)) {
        return NULL;
    }
    return _wfopen(wide_path.text, wide_mode.text);
}
