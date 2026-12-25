// Shows a request or a connection with another device, from the first step to the reason it ended.
#pragma once

#include "session/connector.h"

typedef enum {
    CONNECTION_SCREEN_STAY,
    CONNECTION_SCREEN_END,  // The user cancels, rejects or disconnects.
    CONNECTION_SCREEN_BACK, // The user has read why it is over.
} ConnectionScreenAction;

// Handles the mouse and the keyboard, and tells what the user wants.
ConnectionScreenAction connection_screen_update(const ConnectorStatus *status);

// Draws the screen between BeginDrawing and EndDrawing.
void connection_screen_draw(const ConnectorStatus *status, int64_t now_ms);
