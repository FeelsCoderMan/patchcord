#include "check.h"
#include "transport/discovery_message.h"

#include <string.h>

static const DiscoveryMessage EXAMPLE = {
    .kind = DISCOVERY_ANSWER,
    .address_owner = DISCOVERY_RECEIVER,
    .device = {.id = 0x0123456789ABCDEF, .address = {NET_IP_LOOPBACK, 4000}, .name = "laptop"},
};

static NetDatagram example_datagram(void)
{
    NetDatagram datagram;
    CHECK(discovery_message_write(&datagram, &EXAMPLE));
    return datagram;
}

static void test_round_trip(void)
{
    NetDatagram datagram = example_datagram();
    DiscoveryMessage read;
    CHECK(discovery_message_read(&read, &datagram));
    CHECK(read.kind == EXAMPLE.kind);
    CHECK(read.address_owner == DISCOVERY_SENDER);
    CHECK(read.device.id == EXAMPLE.device.id);
    CHECK(read.device.address.ip == NET_IP_LOOPBACK && read.device.address.port == 4000);
    CHECK(strcmp(read.device.name, "laptop") == 0);

    // A received message has the sender's address, so it cannot be sent as it is.
    CHECK(!discovery_message_write(&datagram, &read));
}

// Other programs on the network must never look like a device.
static void test_other_messages(void)
{
    DiscoveryMessage read;
    NetDatagram other = {.size = 30};
    CHECK(!discovery_message_read(&read, &other));
    memcpy(other.data, "M-SEARCH * HTTP/1.1\r\nHOST: 239", 30);
    CHECK(!discovery_message_read(&read, &other));

    // Changing any byte of the magic word, the version or the kind makes it invalid.
    for (size_t i = 0; i < 11; i++) {
        NetDatagram changed = example_datagram();
        changed.data[i] ^= 0x40;
        CHECK(!discovery_message_read(&read, &changed));
    }
}

static void test_sizes(void)
{
    DiscoveryMessage read;
    NetDatagram datagram = example_datagram();
    size_t no_name = datagram.size - strlen(EXAMPLE.device.name);
    for (datagram.size = 0; datagram.size <= no_name; datagram.size++) {
        CHECK(!discovery_message_read(&read, &datagram));
    }
    memset(datagram.data + no_name, 'n', sizeof datagram.data - no_name);
    datagram.size = no_name + DEVICE_NAME_SIZE - 1;
    CHECK(discovery_message_read(&read, &datagram));
    CHECK(strlen(read.device.name) == DEVICE_NAME_SIZE - 1);
    datagram.size++;
    CHECK(!discovery_message_read(&read, &datagram));
}

static void test_unsafe_name(void)
{
    NetDatagram datagram = example_datagram();
    memcpy(datagram.data + datagram.size - 6, "a\n\0\xFF%s", 6);
    DiscoveryMessage read;
    CHECK(discovery_message_read(&read, &datagram));
    CHECK(strcmp(read.device.name, "a???%s") == 0);
}

int main(void)
{
    test_round_trip();
    test_other_messages();
    test_sizes();
    test_unsafe_name();
    return 0;
}
