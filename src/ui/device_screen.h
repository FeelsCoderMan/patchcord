// The page with the devices on the network, and a field for an address that is missing.
#pragma once

#include "app/device_list.h"
#include "transport/discovery.h"

// Start with everything set to 0.
typedef struct {
    size_t first_row; // The device at the top, when the list is too long for the window.
    NetIpText typed;  // The address that the user is typing.
    const char *hint; // NULL if there is nothing to say.
} DeviceScreen;

// Handles the mouse and the keyboard. True if the user wants to connect to a device: the
// selected one, or one with a typed address, which has no id and no name yet.
bool device_screen_update(DeviceScreen *screen, DeviceList *devices, Device *out);

// The same while there is a connection to the selected device. True if the user wants to end it.
bool device_screen_update_connected(DeviceScreen *screen, const DeviceList *devices);

// Draws the page between BeginDrawing and EndDrawing. Own_name is the name of this computer.
void device_screen_draw(const DeviceScreen *screen, const DeviceList *devices, const char *own_name,
                        bool connected);
