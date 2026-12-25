// Asks another device for a connection. Its user can reject.
#pragma once

#include "code.h"
#include "cpace.h"
#include "transport/channel.h"
#include "transport/discovery_message.h"

typedef enum {
    PAIRING_WAITING,  // For the other device.
    PAIRING_ASKING,   // Responder: the user must type the code or reject.
    PAIRING_REJECTED, // The other user said no.
    PAIRING_EXPIRED,
    PAIRING_NO_TRIES,
    PAIRING_FAILED, // The link broke, or the other device does not follow the rules.
} PairingState;

typedef struct {
    PairingState state;
    CpaceRole role;
    Channel channel;
    Device self;
    Device other;
    Code code;           // Requester: the code to show.
    NetDatagram request; // The exact bytes of REQUEST.
} Pairing;

// The two devices and the connected socket between them.
typedef struct {
    NetSocket socket;
    Device self;
    Device other; // The responder learns this from the request, so it leaves it empty.
} PairingLink;

// Requester: makes a code to show and sends the request.
bool pairing_request(Pairing *out, const PairingLink *link, const CodeRules *rules, int64_t now_ms);

// Responder: waits for the request on a socket that was just accepted.
void pairing_respond(Pairing *out, const PairingLink *link);

// Responder: tells the requester that the user said no.
void pairing_reject(Pairing *pairing);

// Handles what arrived and checks the time. Call it often, and when the socket is ready.
void pairing_update(Pairing *pairing, int64_t now_ms);

// Closes the socket and wipes the secrets from memory.
void pairing_close(Pairing *pairing);
