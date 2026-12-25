// The messages that devices use to find each other.
// Only Patchcord sends them, so only devices with the app open can be found.
#pragma once

#include "platform/net.h"

// The longest device name in bytes, with the zero at the end.
#define DEVICE_NAME_SIZE 64

typedef struct {
    uint64_t id; // Random, new each time the app starts.
    NetAddress address;
    char name[DEVICE_NAME_SIZE];
} Device;

typedef enum {
    DISCOVERY_ASK = 1, // Looks for other devices.
    DISCOVERY_ANSWER,  // Replies to an ask.
    DISCOVERY_BYE,     // The app is closing.
} DiscoveryMessageKind;

// Whose address a message holds.
typedef enum {
    DISCOVERY_SENDER,   // A received message: where it came from.
    DISCOVERY_RECEIVER, // A message to send: where it goes.
} DiscoveryAddressOwner;

typedef struct {
    DiscoveryMessageKind kind;
    DiscoveryAddressOwner address_owner;
    Device device; // The device that sent the message. address_owner tells whose address it has.
} DiscoveryMessage;

// Writes a message into a datagram that is ready to send.
// False if the address is not the receiver's.
bool discovery_message_write(NetDatagram *out, const DiscoveryMessage *message);

// Reads a message from a datagram. False if Patchcord did not write it, or another version did.
bool discovery_message_read(DiscoveryMessage *out, const NetDatagram *datagram);
