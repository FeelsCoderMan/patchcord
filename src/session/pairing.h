// Pairs two connected devices with a code. The code itself is never sent.
// A try counts as soon as it starts, so every guess costs one.
#pragma once

#include "code.h"
#include "cpace.h"
#include "transport/channel.h"
#include "transport/discovery_message.h"

// How long the responder waits for the request, and for the answer to a typed code.
#define PAIRING_ANSWER_MS 10000

typedef enum {
    PAIRING_CLOSED,   // Not in use. A Pairing that is all zeros is closed too.
    PAIRING_WAITING,  // For the other device.
    PAIRING_ASKING,   // Responder: the user must type the code or reject.
    PAIRING_CHECKING, // A try is running.
    PAIRING_APPROVED, // The code was right, and key is ready.
    PAIRING_REJECTED, // The other user said no.
    PAIRING_EXPIRED,
    PAIRING_NO_TRIES,
    PAIRING_FAILED, // The link broke, or the other device does not follow the rules.
} PairingState;

#define PAIRING_RANDOM_SIZE 16

typedef struct {
    PairingState state;
    CpaceRole role;
    Channel channel;
    Device self;
    Device other;
    Code code;       // Requester: the code to show. Responder: the digits that were typed.
    bool wrong_code; // Responder: the last code was wrong. The user may try again.
    CpaceKey key;    // Only valid in PAIRING_APPROVED.

    // The rest is only for pairing.c.
    NetDatagram request; // The exact bytes of REQUEST.
    unsigned char session_id[2 * PAIRING_RANDOM_SIZE];
    CpaceSecret secret;
    CpaceMessages messages;
    bool proof_sent;
    int64_t answer_by_ms; // Responder: when to stop waiting for the requester.
} Pairing;

// The two devices and the connected socket between them.
typedef struct {
    NetSocket socket;
    Device self;
    // The responder learns this from the request, so it leaves it empty. The requester sets the
    // id to 0 if it only knows the address. It then learns the rest when the user types the code.
    Device other;
} PairingLink;

// Requester: makes a code to show and sends the request.
bool pairing_request(Pairing *out, const PairingLink *link, const CodeRules *rules, int64_t now_ms);

// Responder: waits for the request on a socket that was just accepted.
void pairing_respond(Pairing *out, const PairingLink *link, int64_t now_ms);

// Responder: tries the digits that the user typed. False if they are not six digits
// or this is not the moment. That costs no try.
bool pairing_try_code(Pairing *pairing, const char *digits, int64_t now_ms);

// Responder: tells the requester that the user said no.
void pairing_reject(Pairing *pairing);

// Handles what arrived and checks the time. Call it often, and when the socket is ready.
void pairing_update(Pairing *pairing, int64_t now_ms);

// Closes the socket and wipes the secrets from memory. Closing twice does nothing.
void pairing_close(Pairing *pairing);
