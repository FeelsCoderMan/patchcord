// Asks the user which monitor to share, in the dialog of the desktop. Only Linux can share.
#pragma once

#include <stdbool.h>

typedef enum {
    SCREEN_CHOOSING, // The dialog is open.
    SCREEN_CHOSEN,
    SCREEN_CANCELLED, // The user closed the dialog.
    SCREEN_FAILED,    // The desktop has no such dialog, or an error happened.
    SCREEN_CLOSED,    // The user stopped sharing in the desktop.
} ScreenState;

typedef struct Screen Screen;

// Tells whether this system can share its screen.
bool screen_is_supported(void);

// Opens the dialog, without waiting for the user. NULL if that is not possible.
Screen *screen_open(void);

// Handles what the desktop sent, without waiting. Call it often, also after the choice.
ScreenState screen_update(Screen *screen);

// Closes the dialog, or gives the monitor back to the desktop. NULL does nothing.
void screen_close(Screen *screen);
