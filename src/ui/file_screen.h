// The page for files: those to send on the left, those to receive on the right.
#pragma once

#include "platform/file_dialog.h"
#include "session/connector_thread.h"

// Start with everything set to 0.
typedef struct {
    FileBatch chosen;   // What our user wants to send.
    FileDialog *dialog; // Open while our user chooses files in it. NULL if not.
    bool no_dialog;     // The last one did not open.
    FileBatch offered;  // What the other device wants to send.
    size_t skipped;     // How many of the last dropped files cannot be sent.
    bool changed;       // The chosen files are not those of the last request.
    size_t chosen_row;  // The files at the top of both lists.
    size_t offered_row;
    char digits[CODE_LENGTH + 1]; // The code that the user is typing.
} FileScreen;

// Handles dropped files, the mouse and the keyboard.
void file_screen_update(FileScreen *screen, const ConnectorStatus *status, ConnectorThread *thread);

// Draws the screen between BeginDrawing and EndDrawing.
void file_screen_draw(const FileScreen *screen, const ConnectorStatus *status, int64_t now_ms);

// Forgets everything, when the connection is over.
void file_screen_clear(FileScreen *screen);
