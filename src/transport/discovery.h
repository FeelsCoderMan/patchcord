// Finds the other devices on the network that have Patchcord open.
// It works on its own thread. The functions here never wait, except discovery_stop.
#pragma once

#include "discovery_message.h"

#define DISCOVERY_PORT 47800

typedef struct Discovery Discovery;

// Starts asking for devices. NULL if the port is taken, for example by another Patchcord.
Discovery *discovery_start(uint16_t port);

// Says goodbye to the other devices and ends the thread.
void discovery_stop(Discovery *discovery);

// Tells how other devices see this one. The address is empty.
Device discovery_self(const Discovery *discovery);

// Also asks this address from now on, for networks that block broadcasts.
bool discovery_add(Discovery *discovery, NetAddress address);

// Takes the next message from another device. False if there is none.
bool discovery_next(Discovery *discovery, DiscoveryMessage *out);
