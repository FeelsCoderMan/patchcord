// The screen of a connection: files to send on the left, files to receive on the right.
#pragma once

#include "button.h"
#include "session/connector_thread.h"

// Start with everything set to 0.
typedef struct {
    FileBatch chosen;  // What our user dropped on the window.
    FileBatch offered; // What the other device wants to send.
    size_t skipped;    // How many of the last dropped files cannot be sent.
    size_t chosen_row; // The files at the top of both lists.
    size_t offered_row;
    char digits[CODE_LENGTH + 1]; // The code that the user is typing.
} FileScreen;

// The button at the top right. Other buttons can go to the left of it.
Button file_screen_disconnect_button(void);

// Handles dropped files, the mouse and the keyboard.
void file_screen_update(FileScreen *screen, const ConnectorStatus *status, ConnectorThread *thread);

// Draws the screen between BeginDrawing and EndDrawing.
void file_screen_draw(const FileScreen *screen, const ConnectorStatus *status, int64_t now_ms);

// Forgets everything, when the connection is over.
void file_screen_clear(FileScreen *screen);
