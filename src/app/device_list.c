#include "device_list.h"

#include <string.h>

// Returns the place of a device in the list, or count if it is not there.
static size_t find(const DeviceList *list, uint64_t id)
{
    size_t place = 0;
    while (place < list->count && list->items[place].device.id != id) {
        place++;
    }
    return place;
}

// Removes one place and moves the later devices up, so the order on screen stays.
static void remove_at(DeviceList *list, size_t place)
{
    list->count--;
    memmove(&list->items[place], &list->items[place + 1],
            (list->count - place) * sizeof list->items[0]);
}

void device_list_update(DeviceList *list, const DiscoveryMessage *message, int64_t now_ms)
{
    size_t place = find(list, message->device.id);
    bool listed = place < list->count;
    if (message->kind == DISCOVERY_BYE) {
        if (listed) {
            remove_at(list, place);
        }
        return;
    }
    if (!listed) {
        if (list->count == DEVICE_LIST_MAX) {
            return;
        }
        list->count++;
    }
    list->items[place] = (ListedDevice){message->device, now_ms};
}

void device_list_remove_silent(DeviceList *list, int64_t now_ms)
{
    for (size_t i = list->count; i > 0; i--) {
        if (now_ms - list->items[i - 1].last_seen_ms >= DEVICE_TIMEOUT_MS) {
            remove_at(list, i - 1);
        }
    }
}

void device_list_select(DeviceList *list, size_t place)
{
    if (place < list->count) {
        list->has_selection = true;
        list->selected_id = list->items[place].device.id;
    }
}

void device_list_select_device(DeviceList *list, const Device *device)
{
    size_t place = find(list, device->id);
    if (place == list->count) {
        if (list->count == DEVICE_LIST_MAX) {
            place--; // The last one makes room.
        } else {
            list->count++;
        }
        list->items[place] = (ListedDevice){.device = *device};
    }
    device_list_select(list, place);
}

size_t device_list_selected(const DeviceList *list)
{
    return list->has_selection ? find(list, list->selected_id) : list->count;
}

void device_list_select_next(DeviceList *list)
{
    size_t selected = device_list_selected(list);
    device_list_select(list, selected == list->count ? 0 : selected + 1);
}

void device_list_select_previous(DeviceList *list)
{
    size_t selected = device_list_selected(list);
    if (selected > 0) {
        device_list_select(list, selected - 1);
    }
}
