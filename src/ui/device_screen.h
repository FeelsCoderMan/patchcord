// The first screen: the devices on the network, and a field for an address that is missing.
#pragma once

#include "app/device_list.h"
#include "transport/discovery.h"

// Start with everything set to 0.
typedef struct {
    size_t first_row; // The device at the top, when the list is too long for the window.
    NetIpText typed;  // The address that the user is typing.
    const char *hint; // NULL if there is nothing to say.
} DeviceScreen;

// Handles the mouse and the keyboard. True if the user wants to connect to the selected device.
bool device_screen_update(DeviceScreen *screen, DeviceList *devices, Discovery *discovery);

// Draws the screen between BeginDrawing and EndDrawing.
void device_screen_draw(const DeviceScreen *screen, const DeviceList *devices);
