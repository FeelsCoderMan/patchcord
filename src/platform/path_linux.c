#include "path.h"

#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define DOWNLOAD_KEY "XDG_DOWNLOAD_DIR=\""
#define HOME_PREFIX  "$HOME/"

static bool starts_with(const char *text, const char *prefix)
{
    return strncmp(text, prefix, strlen(prefix)) == 0;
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
    bool ok = config != NULL && config[0] == '/' ? path_join(&path, config, "user-dirs.dirs")
                                                 : path_join(&path, home, ".config/user-dirs.dirs");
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
        return name[0] != '\0' && path_join(out, home, name);
    }
    return value[0] == '/' && path_join(out, "", value + 1);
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
    return path_join(out, home, "Downloads") && folder_exists(out);
}

FILE *path_open(const char *path, const char *mode)
{
    return fopen(path, mode);
}

FILE *path_open_new(const char *path)
{
    return fopen(path, "wbx");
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

PathResult path_rename_new(const char *from, const char *to)
{
    // rename replaces what is there, so an empty file of our own takes the name first.
    int taken = open(to, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, S_IRUSR | S_IWUSR);
    if (taken < 0) {
        return errno == EEXIST ? PATH_EXISTS : PATH_ERROR;
    }
    close(taken);
    if (rename(from, to) != 0) {
        unlink(to);
        return PATH_ERROR;
    }
    return PATH_OK;
}

bool path_remove(const char *path)
{
    return unlink(path) == 0;
}
