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

// Set count to 0 to start with an empty list.
typedef struct {
    ListedDevice items[DEVICE_LIST_MAX];
    size_t count;
} DeviceList;

// Updates the list with a message that arrived now. A bye removes the device, others add it.
void device_list_update(DeviceList *list, const DiscoveryMessage *message, int64_t now_ms);

// Removes the devices that have been silent for DEVICE_TIMEOUT_MS.
void device_list_remove_silent(DeviceList *list, int64_t now_ms);
