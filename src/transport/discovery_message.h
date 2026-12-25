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

typedef struct {
    DiscoveryMessageKind kind;
    // The device that sent the message. Only its address changes meaning:
    // in a received message it is the sender's, in one to send it is the receiver's.
    Device device;
} DiscoveryMessage;

// Writes a message into a datagram that is ready to send.
void discovery_message_write(NetDatagram *out, const DiscoveryMessage *message);

// Reads a message from a datagram. False if Patchcord did not write it, or another version did.
bool discovery_message_read(DiscoveryMessage *out, const NetDatagram *datagram);
