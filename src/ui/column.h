// The column on the left, which shows the page that is open.
#pragma once

#include <stdbool.h>

typedef enum {
    PAGE_DEVICES,
    PAGE_FILES,
    PAGE_COUNT,
} Page;

// What the column shows about each page.
typedef struct {
    Page selected;
    bool connected; // Without a connection, only PAGE_DEVICES can be open.
} Column;

// Draws it between BeginDrawing and EndDrawing.
void column_draw(const Column *column);
