// Everything about streams in the window: sharing our screen, and the viewer for the other one.
#pragma once

#include "platform/screen.h"
#include "quality_menu.h"
#include "session/connector_thread.h"
#include "viewer.h"

// Start with everything set to 0, except the quality.
typedef struct {
    Viewer viewer;
    QualityMenu quality;          // For our screen, until Patchcord closes.
    Screen *screen;               // The monitor that we share. NULL if we do not.
    int monitor;                  // The selected one, while our user chooses.
    bool asked;                   // The other device was asked to view it.
    bool hidden;                  // Our user left the viewer while the stream goes on.
    char digits[CODE_LENGTH + 1]; // The code that the user is typing.
    StreamRequestState sharing;   // As in the last update, to notice changes.
    StreamRequestState viewing;
    const char *notice;  // The last thing that happened. NULL if there is none.
    bool maximized;      // The window was, before the viewer went to full screen.
    double show_buttons; // Until this time, the viewer shows its buttons.
} StreamScreen;

// What the window should show.
typedef enum {
    STREAM_SCREEN_PAGE,     // The open page. For the screen, that is stream_screen_draw.
    STREAM_SCREEN_MONITORS, // The same. The page for the screen asks which monitor to share.
    STREAM_SCREEN_VIEWER,   // Only stream_screen_draw_viewer, and nothing private.
} StreamScreenMode;

StreamScreenMode stream_screen_mode(const StreamScreen *screen, const ConnectorStatus *status);

// Shares our screen in this quality from now on, also if it is already shared.
void stream_screen_set_quality(StreamScreen *screen, ConnectorThread *thread,
                               StreamQuality quality);

// Takes new pictures, and handles the mouse and the keyboard. If another page is open, only the
// viewer handles them.
void stream_screen_update(StreamScreen *screen, const ConnectorStatus *status,
                          ConnectorThread *thread, bool open);

// These draw between BeginDrawing and EndDrawing. The first one comes after everything else on the
// page, because the list of monitors covers it.
void stream_screen_draw(const StreamScreen *screen, const ConnectorStatus *status, int64_t now_ms);
void stream_screen_draw_viewer(const StreamScreen *screen, const ConnectorStatus *status);

// Forgets everything except the quality, when the connection is over.
void stream_screen_clear(StreamScreen *screen);
