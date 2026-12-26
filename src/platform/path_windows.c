#include "path.h"

#include <windows.h>
#include <fcntl.h>
#include <io.h>
#include <share.h>
#include <shlobj.h>
#include <sys/stat.h>
#include <wchar.h>

#define LONG_PREFIX   L"\\\\?\\"
// For example the printer, or "NUL".
#define DEVICE_PREFIX L"\\\\.\\"
// A folder on another computer.
#define SERVER_PREFIX L"\\\\"

// Windows uses UTF-16 for names.
typedef struct {
    wchar_t text[PATH_SIZE];
} WideText;

static bool to_wide(WideText *out, const char *text)
{
    return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, out->text, PATH_SIZE) > 0;
}

static bool starts_with(const wchar_t *text, const wchar_t *prefix)
{
    return wcsncmp(text, prefix, wcslen(prefix)) == 0;
}

// Windows refuses paths of 260 characters or more, except full ones that start with LONG_PREFIX.
static bool to_wide_path(WideText *out, const char *path)
{
    WideText given;
    WideText full;
    if (!to_wide(&given, path)) {
        return false;
    }
    DWORD length = GetFullPathNameW(given.text, PATH_SIZE, full.text, NULL);
    if (length == 0 || length >= PATH_SIZE) {
        return false;
    }
    const wchar_t *prefix = LONG_PREFIX;
    const wchar_t *rest = full.text;
    if (starts_with(rest, LONG_PREFIX) || starts_with(rest, DEVICE_PREFIX)) {
        prefix = L"";
    } else if (starts_with(rest, SERVER_PREFIX)) {
        prefix = LONG_PREFIX L"UNC\\";
        rest += wcslen(SERVER_PREFIX);
    }
    return swprintf(out->text, PATH_SIZE, L"%ls%ls", prefix, rest) > 0;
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

// Gets one of the folders that Windows has for each user.
static bool known_folder(Path *out, const KNOWNFOLDERID *id)
{
    PWSTR folder = NULL;
    bool ok = SHGetKnownFolderPath(id, 0, NULL, &folder) == S_OK && folder_exists(folder) &&
              to_utf8(out, folder);
    CoTaskMemFree(folder);
    return ok;
}

bool path_downloads(Path *out)
{
    return known_folder(out, &FOLDERID_Downloads);
}

bool path_settings_folder(Path *out)
{
    Path all;
    return known_folder(&all, &FOLDERID_RoamingAppData) && path_join(out, all.text, "Patchcord");
}

bool path_folder_exists(const char *path)
{
    WideText wide_path;
    return to_wide_path(&wide_path, path) && folder_exists(wide_path.text);
}

bool path_make_folder(const char *path)
{
    WideText wide_path;
    return to_wide_path(&wide_path, path) &&
           (CreateDirectoryW(wide_path.text, NULL) || folder_exists(wide_path.text));
}

FILE *path_open(const char *path, const char *mode)
{
    WideText wide_path;
    WideText wide_mode;
    if (!to_wide_path(&wide_path, path) || !to_wide(&wide_mode, mode)) {
        return NULL;
    }
    return _wfopen(wide_path.text, wide_mode.text);
}

FILE *path_open_new(const char *path)
{
    // The mode "x" of fopen does nothing in the C library that MinGW uses.
    WideText wide_path;
    int file = -1;
    if (!to_wide_path(&wide_path, path) ||
        _wsopen_s(&file, wide_path.text, _O_CREAT | _O_EXCL | _O_WRONLY | _O_BINARY, _SH_DENYNO,
                  _S_IREAD | _S_IWRITE) != 0) {
        return NULL;
    }
    FILE *stream = _fdopen(file, "wb");
    if (stream == NULL) {
        _close(file);
    }
    return stream;
}

bool path_file_size(const char *path, uint64_t *out)
{
    WideText wide_path;
    WIN32_FILE_ATTRIBUTE_DATA info;
    if (!to_wide_path(&wide_path, path) ||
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

PathResult path_rename_new(const char *from, const char *to)
{
    WideText wide_from;
    WideText wide_to;
    if (!to_wide_path(&wide_from, from) || !to_wide_path(&wide_to, to)) {
        return PATH_ERROR;
    }
    if (MoveFileExW(wide_from.text, wide_to.text, 0)) {
        return PATH_OK;
    }
    DWORD error = GetLastError();
    return error == ERROR_ALREADY_EXISTS || error == ERROR_FILE_EXISTS ? PATH_EXISTS : PATH_ERROR;
}

bool path_replace(const char *from, const char *to)
{
    WideText wide_from;
    WideText wide_to;
    return to_wide_path(&wide_from, from) && to_wide_path(&wide_to, to) &&
           MoveFileExW(wide_from.text, wide_to.text, MOVEFILE_REPLACE_EXISTING);
}

bool path_remove(const char *path)
{
    WideText wide_path;
    return to_wide_path(&wide_path, path) && DeleteFileW(wide_path.text);
}
