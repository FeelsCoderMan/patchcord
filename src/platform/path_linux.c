#include "path.h"

#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define DOWNLOAD_KEY "XDG_DOWNLOAD_DIR=\""
#define HOME_PREFIX  "$HOME/"

static bool starts_with(const char *text, const char *prefix)
{
    return strncmp(text, prefix, strlen(prefix)) == 0;
}

// Joins a folder and a name: "/home/me" and "Downloads" give "/home/me/Downloads".
static bool join(Path *out, const char *folder, const char *name)
{
    int length = snprintf(out->text, sizeof out->text, "%s/%s", folder, name);
    return length > 0 && (size_t)length < sizeof out->text;
}

static bool folder_exists(const Path *path)
{
    struct stat info;
    return stat(path->text, &info) == 0 && S_ISDIR(info.st_mode);
}

// Opens user-dirs.dirs, the settings file where the desktop lists the user's folders.
static FILE *open_user_dirs(const char *home)
{
    Path path;
    const char *config = getenv("XDG_CONFIG_HOME");
    bool ok = config != NULL && config[0] == '/' ? join(&path, config, "user-dirs.dirs")
                                                 : join(&path, home, ".config/user-dirs.dirs");
    return ok ? fopen(path.text, "r") : NULL;
}

// Returns the text between the quotes: XDG_DOWNLOAD_DIR="$HOME/Files" gives $HOME/Files.
static char *download_value(char *line)
{
    if (!starts_with(line, DOWNLOAD_KEY)) {
        return NULL;
    }
    char *value = line + strlen(DOWNLOAD_KEY);
    char *end = strchr(value, '"');
    if (end == NULL) {
        return NULL;
    }
    *end = '\0';
    return value;
}

// Replaces $HOME with the real home folder: "$HOME/Files" gives "/home/me/Files".
static bool replace_home_prefix(Path *out, const char *value, const char *home)
{
    if (starts_with(value, HOME_PREFIX)) {
        const char *name = value + strlen(HOME_PREFIX);
        // "$HOME/" alone means the desktop has no Downloads folder.
        return name[0] != '\0' && join(out, home, name);
    }
    return value[0] == '/' && join(out, "", value + 1);
}

// Reads the path of the Downloads folder from user-dirs.dirs, for example "/home/me/Files".
static bool read_user_dirs(Path *out, const char *home)
{
    FILE *file = open_user_dirs(home);
    if (file == NULL) {
        return false;
    }
    bool found = false;
    char line[PATH_SIZE];
    while (!found && fgets(line, sizeof line, file) != NULL) {
        const char *value = download_value(line);
        found = value != NULL && replace_home_prefix(out, value, home);
    }
    (void)fclose(file); // Nothing was written, so nothing can be lost.
    return found;
}

bool path_downloads(Path *out)
{
    const char *home = getenv("HOME");
    if (home == NULL || home[0] != '/') {
        return false;
    }
    if (read_user_dirs(out, home) && folder_exists(out)) {
        return true;
    }
    return join(out, home, "Downloads") && folder_exists(out);
}

FILE *path_open(const char *path, const char *mode)
{
    return fopen(path, mode);
}

bool path_file_size(const char *path, uint64_t *out)
{
    struct stat info;
    if (stat(path, &info) != 0 || !S_ISREG(info.st_mode)) {
        return false;
    }
    *out = (uint64_t)info.st_size;
    return true;
}

const char *path_file_name(const char *path)
{
    const char *slash = strrchr(path, '/');
    return slash == NULL ? path : slash + 1;
}
