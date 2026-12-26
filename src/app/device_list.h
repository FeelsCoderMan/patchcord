// The devices that the user can see: those that have Patchcord open right now.
#pragma once

#include "transport/discovery_message.h"

#define DEVICE_LIST_MAX 32

// A device that says nothing for this long is gone, for example because its Wi-Fi went off.
#define DEVICE_TIMEOUT_MS 7000

typedef struct {
    Device device;
    int64_t last_seen_ms;
} ListedDevice;

// Start with an empty list by setting everything to 0.
typedef struct {
    ListedDevice items[DEVICE_LIST_MAX];
    size_t count;
    bool has_selection;
    uint64_t selected_id; // By id, so that it stays when other devices come and go.
} DeviceList;

// Updates the list with a message that arrived now. A bye removes the device, others add it.
void device_list_update(DeviceList *list, const DiscoveryMessage *message, int64_t now_ms);

// Removes the devices that have been silent for DEVICE_TIMEOUT_MS.
void device_list_remove_silent(DeviceList *list, int64_t now_ms);

// Selects the device at a place in the list.
void device_list_select(DeviceList *list, size_t place);

// Selects a device by itself. Adds it if it is missing, because a connection can also come from a
// device that this one does not find.
void device_list_select_device(DeviceList *list, const Device *device);

// Returns the place of the selected device, or count if none is selected.
size_t device_list_selected(const DeviceList *list);

// Selects the next device, or the one before it. Starts at the first or the last device.
void device_list_select_next(DeviceList *list);
void device_list_select_previous(DeviceList *list);
