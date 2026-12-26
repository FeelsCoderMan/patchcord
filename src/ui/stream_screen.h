// Everything about streams in the window: sharing our screen, and the viewer for the other one.
#pragma once

#include "platform/screen.h"
#include "session/connector_thread.h"
#include "viewer.h"

// Start with everything set to 0.
typedef struct {
    Viewer viewer;
    Screen *screen;               // The monitor that we share. NULL if we do not.
    int monitor;                  // The selected one, while our user chooses.
    bool asked;                   // The other device was asked to view it.
    bool hidden;                  // Our user went back to the files while the stream goes on.
    char digits[CODE_LENGTH + 1]; // The code that the user is typing.
    StreamRequestState sharing;   // As in the last update, to notice changes.
    StreamRequestState viewing;
    const char *notice;  // The last thing that happened. NULL if there is none.
    double show_buttons; // Until this time, the viewer shows its buttons.
} StreamScreen;

// What the window should show.
typedef enum {
    STREAM_SCREEN_BAR,      // The files, with stream_screen_draw_bar above them.
    STREAM_SCREEN_CODES,    // Only stream_screen_draw_codes, because a user must type a code.
    STREAM_SCREEN_MONITORS, // Only stream_screen_draw_monitors, because our user must choose one.
    STREAM_SCREEN_VIEWER,   // Only stream_screen_draw_viewer, and nothing private.
} StreamScreenMode;

StreamScreenMode stream_screen_mode(const StreamScreen *screen, const ConnectorStatus *status);

// Takes new pictures, and handles the mouse and the keyboard. True if the files must not handle
// them too in this frame. If another page is open, only the viewer handles them.
bool stream_screen_update(StreamScreen *screen, const ConnectorStatus *status,
                          ConnectorThread *thread, bool open);

// These draw between BeginDrawing and EndDrawing.
void stream_screen_draw_bar(const StreamScreen *screen, const ConnectorStatus *status);
void stream_screen_draw_codes(const StreamScreen *screen, const ConnectorStatus *status,
                              int64_t now_ms);
void stream_screen_draw_monitors(const StreamScreen *screen);
void stream_screen_draw_viewer(const StreamScreen *screen, const ConnectorStatus *status);

// Forgets everything, when the connection is over.
void stream_screen_clear(StreamScreen *screen);
