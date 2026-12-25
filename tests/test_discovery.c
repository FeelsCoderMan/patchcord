#include "check.h"
#include "platform/clock.h"
#include "transport/discovery.h"

#include <pthread.h> // On Windows, nanosleep comes with it.
#include <string.h>
#include <time.h>

// The test plays the other device with a plain socket.
typedef struct {
    Discovery *discovery;
    NetSocket other;
    NetAddress address; // Where the discovery listens.
} Setup;

// Waits for the next message from the discovery to the other device.
static NetDatagram receive(NetSocket socket)
{
    NetDatagram datagram;
    NetWaitItem item = {.socket = socket, .want_read = true};
    CHECK(net_wait(&item, 1, 5000));
    CHECK(net_udp_receive(socket, &datagram) == NET_OK);
    return datagram;
}

static void send_message(const Setup *setup, DiscoveryMessageKind kind)
{
    DiscoveryMessage message = {
        .kind = kind,
        .address_owner = DISCOVERY_RECEIVER,
        .device = {.id = 7, .address = setup->address, .name = "other"},
    };
    NetDatagram datagram;
    CHECK(discovery_message_write(&datagram, &message));
    CHECK(net_udp_send(setup->other, &datagram) == NET_OK);
}

// Waits up to timeout_ms for the discovery to report a device.
static bool wait_found(Discovery *discovery, DiscoveryMessage *out, int timeout_ms)
{
    int64_t end = clock_now_ms() + timeout_ms;
    while (clock_now_ms() < end) {
        if (discovery_next(discovery, out)) {
            return true;
        }
        nanosleep(&(struct timespec){.tv_nsec = 5000000}, NULL);
    }
    return false;
}

// Starts a discovery and lets it ask the other device, like an address that the user typed.
static Setup start(void)
{
    Setup setup;
    NetAddress address;
    CHECK(net_udp_open(0, &setup.other));
    CHECK(net_local_address(setup.other, &address));
    address.ip = NET_IP_LOOPBACK;
    setup.discovery = discovery_start(0);
    CHECK(setup.discovery != NULL);
    CHECK(discovery_add(setup.discovery, address));

    NetDatagram datagram = receive(setup.other);
    DiscoveryMessage message;
    CHECK(discovery_message_read(&message, &datagram));
    CHECK(message.kind == DISCOVERY_ASK && message.device.name[0] != '\0');
    setup.address = datagram.address;

    // Its own message comes back, as with a broadcast. That is not another device.
    CHECK(net_udp_send(setup.other, &datagram) == NET_OK);
    CHECK(!wait_found(setup.discovery, &message, 200));
    return setup;
}

// A computer that is on the network but does not speak Patchcord must stay invisible.
static void test_app_not_open(const Setup *setup)
{
    NetDatagram datagram = {.address = setup->address, .size = 40};
    CHECK(net_udp_send(setup->other, &datagram) == NET_OK);
    DiscoveryMessage message;
    CHECK(!wait_found(setup->discovery, &message, 200));
}

static void test_app_open(const Setup *setup)
{
    DiscoveryMessage message;
    send_message(setup, DISCOVERY_ANSWER);
    CHECK(wait_found(setup->discovery, &message, 5000));
    CHECK(message.kind == DISCOVERY_ANSWER && message.device.id == 7);
    CHECK(strcmp(message.device.name, "other") == 0);

    // A question gets an answer. Repeated questions may come first.
    send_message(setup, DISCOVERY_ASK);
    CHECK(wait_found(setup->discovery, &message, 5000));
    do {
        NetDatagram datagram = receive(setup->other);
        CHECK(discovery_message_read(&message, &datagram));
    } while (message.kind == DISCOVERY_ASK);
    CHECK(message.kind == DISCOVERY_ANSWER);
}

static void test_bye(const Setup *setup)
{
    DiscoveryMessage message;
    send_message(setup, DISCOVERY_BYE);
    CHECK(wait_found(setup->discovery, &message, 5000) && message.kind == DISCOVERY_BYE);

    discovery_stop(setup->discovery);
    do {
        NetDatagram datagram = receive(setup->other);
        CHECK(discovery_message_read(&message, &datagram));
    } while (message.kind != DISCOVERY_BYE);
    net_close(setup->other);
}

int main(void)
{
    CHECK(net_start());
    Setup setup = start();
    test_app_not_open(&setup);
    test_app_open(&setup);
    test_bye(&setup);
    net_stop();
    return 0;
}
