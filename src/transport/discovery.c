#include "discovery.h"

#include "platform/clock.h"
#include "platform/queue.h"
#include "platform/random.h"

#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#define ASK_EVERY_MS 2000
// How long the thread sleeps at most before it looks at new addresses or stops.
#define WAIT_MS      100
#define FOUND_MAX    64
// The broadcast address and those that the user typed.
#define TARGETS_MAX  16
#define NETWORKS_MAX 16

struct Discovery {
    pthread_t thread;
    atomic_bool stopping;
    NetSocket socket;
    Device self;
    MessageQueue *found; // DiscoveryMessage, from the thread to the UI.
    MessageQueue *added; // NetAddress, from the UI to the thread.
    // Only the thread uses these.
    NetAddress targets[TARGETS_MAX];
    size_t target_count;
};

// Sends one message. A lost one does not matter, because the next follows soon.
static void send_message(const Discovery *discovery, DiscoveryMessageKind kind, NetAddress to)
{
    DiscoveryMessage message = {kind, DISCOVERY_RECEIVER, discovery->self};
    message.device.address = to;
    NetDatagram datagram;
    if (discovery_message_write(&datagram, &message)) {
        net_udp_send(discovery->socket, &datagram);
    }
}

// Sends one message to every network and every address that the user typed.
static void send_to_targets(const Discovery *discovery, DiscoveryMessageKind kind)
{
    for (size_t i = 0; i < discovery->target_count; i++) {
        send_message(discovery, kind, discovery->targets[i]);
    }
    // Looked up each time, because a cable, Wi-Fi or VPN can come and go.
    uint32_t networks[NETWORKS_MAX];
    size_t count = net_broadcast_ips(networks, NETWORKS_MAX);
    for (size_t i = 0; i < count; i++) {
        send_message(discovery, kind, (NetAddress){networks[i], discovery->targets[0].port});
    }
}

// Tells whether we already ask this address.
static bool is_target(const Discovery *discovery, NetAddress address)
{
    for (size_t i = 0; i < discovery->target_count; i++) {
        NetAddress target = discovery->targets[i];
        if (target.ip == address.ip && target.port == address.port) {
            return true;
        }
    }
    return false;
}

// Takes the addresses that the user typed and asks each one at once.
static void take_added(Discovery *discovery)
{
    NetAddress address;
    while (queue_try_pop(discovery->added, &address)) {
        if (!is_target(discovery, address) && discovery->target_count < TARGETS_MAX) {
            discovery->targets[discovery->target_count++] = address;
        }
        send_message(discovery, DISCOVERY_ASK, address);
    }
}

// Reads what arrived, answers devices that ask, and passes every message on to the UI.
static void receive_messages(Discovery *discovery)
{
    NetDatagram datagram;
    // The limit keeps a flood of messages from holding up the rest of the thread.
    for (int i = 0; i < FOUND_MAX; i++) {
        if (net_udp_receive(discovery->socket, &datagram) != NET_OK) {
            return;
        }
        DiscoveryMessage message;
        // Our own broadcasts come back to us too.
        if (!discovery_message_read(&message, &datagram) ||
            message.device.id == discovery->self.id) {
            continue;
        }
        if (message.kind == DISCOVERY_ASK) {
            send_message(discovery, DISCOVERY_ANSWER, message.device.address);
        }
        queue_push(discovery->found, &message);
    }
}

// The thread: asks for devices every ASK_EVERY_MS and listens in between.
static void *run(void *argument)
{
    Discovery *discovery = argument;
    int64_t next_ask = clock_now_ms();
    while (!atomic_load(&discovery->stopping)) {
        take_added(discovery);
        if (clock_now_ms() >= next_ask) {
            send_to_targets(discovery, DISCOVERY_ASK);
            next_ask = clock_now_ms() + ASK_EVERY_MS;
        }
        NetWaitItem item = {.socket = discovery->socket, .want_read = true};
        if (net_wait(&item, 1, WAIT_MS)) {
            receive_messages(discovery);
        }
    }
    send_to_targets(discovery, DISCOVERY_BYE);
    return NULL;
}

// Gives this device its random id and its name on the network.
static bool set_self(Device *self)
{
    if (!net_computer_name(self->name, sizeof self->name) || self->name[0] == '\0') {
        strcpy(self->name, "Unnamed device");
    }
    return random_u64(&self->id);
}

// Frees everything except the socket and the thread.
static void free_discovery(Discovery *discovery)
{
    queue_destroy(discovery->found);
    queue_destroy(discovery->added);
    free(discovery);
}

Discovery *discovery_start(uint16_t port)
{
    Discovery *discovery = calloc(1, sizeof *discovery);
    if (discovery == NULL) {
        return NULL;
    }
    discovery->targets[0] = (NetAddress){NET_IP_BROADCAST, port};
    discovery->target_count = 1;
    discovery->found = queue_create(sizeof(DiscoveryMessage), FOUND_MAX);
    discovery->added = queue_create(sizeof(NetAddress), TARGETS_MAX);
    if (discovery->found == NULL || discovery->added == NULL || !set_self(&discovery->self) ||
        !net_udp_open(port, &discovery->socket)) {
        free_discovery(discovery);
        return NULL;
    }
    if (pthread_create(&discovery->thread, NULL, run, discovery) != 0) {
        net_close(discovery->socket);
        free_discovery(discovery);
        return NULL;
    }
    return discovery;
}

void discovery_stop(Discovery *discovery)
{
    if (discovery == NULL) {
        return;
    }
    atomic_store(&discovery->stopping, true);
    pthread_join(discovery->thread, NULL);
    net_close(discovery->socket);
    free_discovery(discovery);
}

Device discovery_self(const Discovery *discovery)
{
    return discovery->self;
}

bool discovery_add(Discovery *discovery, NetAddress address)
{
    return queue_push(discovery->added, &address);
}

bool discovery_next(Discovery *discovery, DiscoveryMessage *out)
{
    return queue_try_pop(discovery->found, out);
}
