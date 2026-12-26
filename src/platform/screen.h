// Finds out which monitor to share. On Linux, the dialog of the desktop asks the user.
#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    SCREEN_CHOOSING, // The dialog is open.
    SCREEN_CHOSEN,
    SCREEN_CANCELLED, // The user closed the dialog.
    SCREEN_FAILED,    // The desktop has no such dialog, or an error happened.
    SCREEN_CLOSED,    // The user stopped sharing in the desktop.
} ScreenState;

// Where to read the pixels of the chosen monitor. All 0 means that there is no monitor.
typedef struct {
    bool chosen;
    int pipewire;  // An open file, the link to PipeWire. Only for Linux.
    uint32_t node; // The monitor in PipeWire. Only for Linux.
    void *monitor; // Its HMONITOR. Only for Windows.
} ScreenSource;

typedef struct Screen Screen;

// Tells whether this system can share its screen.
bool screen_is_supported(void);

// Opens the dialog, without waiting for the user. NULL if that is not possible.
Screen *screen_open(void);

// Handles what the desktop sent, without waiting. Call it often, also after the choice.
ScreenState screen_update(Screen *screen);

// The chosen monitor, after SCREEN_CHOSEN. Whoever takes it over sets it to 0 here.
// It works only until screen_close.
ScreenSource *screen_source(Screen *screen);

// Closes a source that nobody uses, and sets it to 0.
void screen_source_close(ScreenSource *source);

// Closes the dialog, or gives the monitor back to the desktop. NULL does nothing.
void screen_close(Screen *screen);
