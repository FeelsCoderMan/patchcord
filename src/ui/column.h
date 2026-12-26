// The column on the left, where the user changes the page.
#pragma once

#include <stdbool.h>

typedef enum {
    PAGE_DEVICES,
    PAGE_FILES,
    PAGE_SCREEN,
    PAGE_SETTINGS, // At the bottom end of the column.
    PAGE_COUNT,
} Page;

// What the column shows about each page.
typedef struct {
    Page selected;
    bool connected;           // Without a connection, PAGE_FILES and PAGE_SCREEN are grey.
    bool waiting[PAGE_COUNT]; // Something waits for the user on this page.
    const char *new_version;  // Empty if there is none.
} Column;

// Handles the mouse. Returns the page that should be open now.
Page column_update(const Column *column);

// Tells whether the user clicked the button for the new version.
bool column_update_clicked(const Column *column);

// Draws it between BeginDrawing and EndDrawing.
void column_draw(const Column *column);
