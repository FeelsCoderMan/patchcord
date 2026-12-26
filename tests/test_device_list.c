#include "app/device_list.h"
#include "check.h"

static void update(DeviceList *list, DiscoveryMessageKind kind, uint64_t id, int64_t now_ms)
{
    DiscoveryMessage message = {.kind = kind, .device = {.id = id, .name = "device"}};
    device_list_update(list, &message, now_ms);
}

static void test_join_and_leave(void)
{
    DeviceList list = {0};
    update(&list, DISCOVERY_BYE, 1, 0);
    CHECK(list.count == 0);
    update(&list, DISCOVERY_ASK, 1, 0);
    update(&list, DISCOVERY_ANSWER, 2, 0);
    update(&list, DISCOVERY_ASK, 3, 0);
    update(&list, DISCOVERY_ASK, 1, 0);
    CHECK(list.count == 3);

    update(&list, DISCOVERY_BYE, 2, 0);
    CHECK(list.count == 2);
    CHECK(list.items[0].device.id == 1 && list.items[1].device.id == 3);
}

static void test_silent(void)
{
    DeviceList list = {0};
    update(&list, DISCOVERY_ASK, 1, 0);
    update(&list, DISCOVERY_ASK, 2, 0);
    update(&list, DISCOVERY_ASK, 2, 1000);
    device_list_remove_silent(&list, DEVICE_TIMEOUT_MS - 1);
    CHECK(list.count == 2);
    device_list_remove_silent(&list, DEVICE_TIMEOUT_MS);
    CHECK(list.count == 1 && list.items[0].device.id == 2);
}

static void test_full(void)
{
    DeviceList list = {0};
    for (uint64_t id = 0; id <= DEVICE_LIST_MAX; id++) {
        update(&list, DISCOVERY_ASK, id, 0);
    }
    CHECK(list.count == DEVICE_LIST_MAX);
    update(&list, DISCOVERY_BYE, DEVICE_LIST_MAX - 1, 0);
    CHECK(list.count == DEVICE_LIST_MAX - 1);
    device_list_remove_silent(&list, DEVICE_TIMEOUT_MS);
    CHECK(list.count == 0);
}

static void test_select(void)
{
    DeviceList list = {0};
    device_list_select_next(&list);
    device_list_select_previous(&list);
    CHECK(device_list_selected(&list) == list.count);

    // Nothing is selected by itself, not even a device with id 0.
    for (uint64_t id = 0; id < 3; id++) {
        update(&list, DISCOVERY_ASK, id, 0);
    }
    CHECK(device_list_selected(&list) == list.count);

    device_list_select_previous(&list);
    CHECK(device_list_selected(&list) == 2);
    device_list_select_next(&list); // Stays at the end.
    CHECK(device_list_selected(&list) == 2);

    // The same device stays selected when one above it leaves.
    update(&list, DISCOVERY_BYE, 0, 0);
    CHECK(device_list_selected(&list) == 1);
    device_list_select_previous(&list);
    device_list_select_previous(&list); // Stays at the start.
    CHECK(device_list_selected(&list) == 0);

    // When the selected device leaves, nothing takes its place.
    update(&list, DISCOVERY_BYE, 1, 0);
    CHECK(list.count == 1 && device_list_selected(&list) == list.count);
    device_list_select_next(&list);
    CHECK(device_list_selected(&list) == 0);
}

static void test_select_device(void)
{
    DeviceList list = {0};
    update(&list, DISCOVERY_ASK, 1, 0);
    update(&list, DISCOVERY_ASK, 2, 0);
    device_list_select_device(&list, &(Device){.id = 2});
    CHECK(list.count == 2 && device_list_selected(&list) == 1);
    device_list_select_device(&list, &(Device){.id = 3});
    CHECK(list.count == 3 && device_list_selected(&list) == 2);

    // It always finds room.
    for (uint64_t id = 4; id <= DEVICE_LIST_MAX; id++) {
        update(&list, DISCOVERY_ASK, id, 0);
    }
    device_list_select_device(&list, &(Device){.id = DEVICE_LIST_MAX + 1});
    CHECK(list.count == DEVICE_LIST_MAX && device_list_selected(&list) == DEVICE_LIST_MAX - 1);
}

int main(void)
{
    test_join_and_leave();
    test_silent();
    test_full();
    test_select();
    test_select_device();
    return 0;
}
