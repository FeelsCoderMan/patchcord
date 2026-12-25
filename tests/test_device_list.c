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

int main(void)
{
    test_join_and_leave();
    test_silent();
    test_full();
    return 0;
}
