// Requests, accepts and keeps a connection with another device, one at a time.
#pragma once

#include "connection.h"

// After our user rejects a device, it cannot ask again for this long.
#define CONNECTOR_PAUSE_MS   30000
#define CONNECTOR_PAUSED_MAX 8

// A device that must wait, by its address, because it can change its name and id.
typedef struct {
    uint32_t ip;
    int64_t until_ms;
} PausedDevice;

typedef enum {
    CONNECTOR_IDLE,
    CONNECTOR_REACHING,     // Requester: opening the link to the other device.
    CONNECTOR_SHOWING_CODE, // Requester: the other user must type the code.
    CONNECTOR_ASKING,       // Responder: our user must type the code or reject.
    CONNECTOR_CHECKING,     // Responder: the typed code is being checked.
    CONNECTOR_CONNECTED,

    // It is over, and why. The next request can start.
    CONNECTOR_UNREACHABLE,
    CONNECTOR_REJECTED,
    CONNECTOR_EXPIRED,
    CONNECTOR_NO_TRIES,
    CONNECTOR_FAILED,
    CONNECTOR_ENDED,
    CONNECTOR_LOST,
} ConnectorState;

// Everything the UI needs to show.
typedef struct {
    ConnectorState state;
    Device other;
    Code code; // The digits only in CONNECTOR_SHOWING_CODE, the time also in CONNECTOR_ASKING.
    bool wrong_code; // Only in CONNECTOR_ASKING: the last code was wrong.
} ConnectorStatus;

typedef struct {
    ConnectorStatus status;
    bool changed; // The status changed. Whoever reads the status sets this back to false.

    // The rest is only for connector.c.
    NetSocket listener;
    Device self;
    CodeRules rules;
    NetSocket reaching; // Only in CONNECTOR_REACHING.
    int64_t reach_by_ms;
    NetAddress from; // Where the last request came from.
    PausedDevice paused[CONNECTOR_PAUSED_MAX];
    size_t next_paused; // The place that is used next, the oldest one.
    Pairing pairing;
    Connection connection;
} Connector;

// Accepts requests on a listening socket from now on. connector_close also closes the socket.
void connector_open(Connector *out, NetSocket listener, const Device *self, const CodeRules *rules);

// Ends whatever goes on and tells the other device.
void connector_close(Connector *connector);

// Asks a device for a connection. Does nothing while something else goes on.
void connector_request(Connector *connector, const Device *to);

// Tries the digits that our user typed.
void connector_try_code(Connector *connector, const char *digits);

// Rejects a request, cancels our own, or ends the connection.
void connector_end(Connector *connector);

// Waits up to timeout_ms for something to arrive, then moves everything forward. Call it often.
void connector_update(Connector *connector, int timeout_ms);
