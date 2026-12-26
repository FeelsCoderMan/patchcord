// Draws a list of files with their sizes, and scrolls it.
#pragma once

#include "raylib.h"
#include "session/connector.h"

// Longer than any size: "18446744.1 TB".
#define SIZE_TEXT_SIZE 32

typedef struct {
    char text[SIZE_TEXT_SIZE];
} SizeText;

// Makes a size easy to read: 1500 gives "1.5 KB".
SizeText size_to_text(uint64_t size);

// Scrolls when the mouse wheel turns over the list. first_row is the file at the top.
void file_list_update(size_t *first_row, const FileBatch *batch, Rectangle area);

// Status tells which files are done. Those get this word instead of their size. NULL if the list
// is not on its way.
void file_list_draw(size_t first_row, const FileBatch *batch, Rectangle area,
                    const FileStatus *status, const char *done_word);
