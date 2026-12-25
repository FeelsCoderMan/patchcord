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

// The user's Downloads folder, without a slash at the end. False if no such folder exists.
bool path_downloads(Path *out);

// Like fopen, but also opens names such as "résumé.txt" on Windows.
FILE *path_open(const char *path, const char *mode);

// Gets the size of a file in bytes. False if it does not exist or is not a normal file.
bool path_file_size(const char *path, uint64_t *out);

// Returns the part after the last folder: "/home/me/a.txt" gives "a.txt".
const char *path_file_name(const char *path);
