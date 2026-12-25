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

bool path_file_size(const char *path, uint64_t *out)
{
    WideText wide_path;
    WIN32_FILE_ATTRIBUTE_DATA info;
    if (!to_wide(&wide_path, path) ||
        !GetFileAttributesExW(wide_path.text, GetFileExInfoStandard, &info) ||
        (info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_DEVICE)) != 0) {
        return false;
    }
    ULARGE_INTEGER size = {.LowPart = info.nFileSizeLow, .HighPart = info.nFileSizeHigh};
    *out = size.QuadPart;
    return true;
}

const char *path_file_name(const char *path)
{
    const char *name = path;
    for (const char *at = path; *at != '\0'; at++) {
        if (*at == '/' || *at == '\\') {
            name = at + 1;
        }
    }
    return name;
}
