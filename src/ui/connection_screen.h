// Shows a request to connect, and why it or the connection is over.
#pragma once

#include "session/connector.h"

// Start with everything set to 0.
typedef struct {
    char digits[CODE_LENGTH + 1]; // The code that the user is typing.
} ConnectionScreen;

typedef enum {
    CONNECTION_SCREEN_STAY,
    CONNECTION_SCREEN_TRY_CODE, // All digits are typed. Clear them after taking them.
    CONNECTION_SCREEN_END,      // The user cancels, rejects or disconnects.
    CONNECTION_SCREEN_BACK,     // The user has read why it is over.
} ConnectionScreenAction;

// Handles the mouse and the keyboard, and tells what the user wants.
ConnectionScreenAction connection_screen_update(ConnectionScreen *screen,
                                                const ConnectorStatus *status);

// Draws the page between BeginDrawing and EndDrawing. Own_name is the name of this computer.
void connection_screen_draw(const ConnectionScreen *screen, const ConnectorStatus *status,
                            const char *own_name, int64_t now_ms);
