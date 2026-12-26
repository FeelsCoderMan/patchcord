// The column on the left, where the user changes the page.
#pragma once

#include <stdbool.h>

typedef enum {
    PAGE_DEVICES,
    PAGE_FILES,
    PAGE_SCREEN,
    PAGE_COUNT,
} Page;

// What the column shows about each page.
typedef struct {
    Page selected;
    bool connected;           // Without a connection, only PAGE_DEVICES can be opened.
    bool waiting[PAGE_COUNT]; // A request waits on this page.
} Column;

// Handles the mouse. Returns the page that should be open now.
Page column_update(const Column *column);

// Draws it between BeginDrawing and EndDrawing.
void column_draw(const Column *column);
