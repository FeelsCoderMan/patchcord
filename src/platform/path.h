// File paths. They are always UTF-8 and may use "/" on both systems.
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

// The longest path we handle, in bytes, with the zero at the end.
#define PATH_SIZE 4096

typedef struct {
    char text[PATH_SIZE];
} Path;

typedef enum {
    PATH_OK,
    PATH_EXISTS, // Something with this name is already there.
    PATH_ERROR,
} PathResult;

// Joins a folder and a name: "/home/me" and "a.txt" give "/home/me/a.txt". False if too long.
bool path_join(Path *out, const char *folder, const char *name);

// Reads the path of a file from its URI: "file:///home/me/a%20b.txt" gives "/home/me/a b.txt".
// False if it is on another computer, not valid or too long.
bool path_from_uri(Path *out, const char *uri);

// The user's Downloads folder, without a slash at the end. False if no such folder exists.
bool path_downloads(Path *out);

// The folder for the settings of Patchcord. It may not exist yet, but path_make_folder can make it.
// False if there is no place for it.
bool path_settings_folder(Path *out);

bool path_folder_exists(const char *path);

// Makes a folder inside of one that exists. Also true if it is already there.
bool path_make_folder(const char *path);

// Like fopen, but also opens names such as "résumé.txt" on Windows.
FILE *path_open(const char *path, const char *mode);

// Makes a new file for writing bytes. NULL if the name is taken.
FILE *path_open_new(const char *path);

// Gets the size of a file in bytes. False if it does not exist or is not a normal file.
bool path_file_size(const char *path, uint64_t *out);

// Returns the part after the last folder: "/home/me/a.txt" gives "a.txt".
const char *path_file_name(const char *path);

// Renames a file inside its folder. Never replaces another file.
PathResult path_rename_new(const char *from, const char *to);

// Renames a file inside its folder. Replaces another file.
bool path_replace(const char *from, const char *to);

// Deletes a file. False if that is not possible.
bool path_remove(const char *path);
