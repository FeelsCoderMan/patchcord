// An approved link between two devices. Everything on it is encrypted.
#pragma once

#include "pairing.h"

#define CONNECTION_KEY_SIZE  32
#define CONNECTION_TAG_SIZE  16
// One byte of each channel message holds the hidden kind.
#define CONNECTION_DATA_SIZE (CHANNEL_DATA_SIZE - 1 - CONNECTION_TAG_SIZE)

// Smaller kinds are taken by the connection itself.
#define CONNECTION_FIRST_KIND 2

// How often a device shows that it is still there, and how long it may be silent.
#define CONNECTION_ALIVE_EVERY_MS 2000
#define CONNECTION_TIMEOUT_MS     7000

typedef enum {
    CONNECTION_CLOSED, // Not in use. A Connection that is all zeros is closed too.
    CONNECTION_OPEN,
    CONNECTION_ENDING, // Waits until the other device has everything.
    CONNECTION_ENDED,  // One of the devices ended it on purpose.
    CONNECTION_LOST,   // The other device disappeared, or a message was not valid.
} ConnectionState;

// Encrypts the messages that go in one direction.
typedef struct {
    unsigned char key[CONNECTION_KEY_SIZE];
    uint64_t count; // Messages so far. Each one is encrypted with its own number.
} ConnectionCipher;

typedef struct {
    ConnectionState state;
    Channel channel;
    Device other;
    ConnectionCipher sending;
    ConnectionCipher receiving;
    int64_t last_heard_ms;
    int64_t next_alive_ms;
    bool goodbye_sent;
    bool goodbye_received;
    struct KeepAlive *keep_alive; // Helps while files are slow, see keep_alive.h. May be NULL.
} Connection;

// Takes over the socket and the key of an approved pairing, and wipes the pairing.
// Do not close the pairing after that. False, and nothing changes, if it is not approved.
bool connection_open(Connection *out, Pairing *pairing, int64_t now_ms);

// Ends the connection after everything in line was sent. What still arrives is thrown away.
// If the other device does not agree within CONNECTION_TIMEOUT_MS, the connection is lost.
// Call connection_update until the state is no longer CONNECTION_ENDING, then connection_close.
void connection_end(Connection *connection);

// Closes the socket and wipes the keys at once. Messages in line may be lost, so call
// connection_end first if they matter. Closing twice does nothing.
void connection_close(Connection *connection);

// Encrypts a message of up to CONNECTION_DATA_SIZE bytes and puts it in line.
// NET_AGAIN means there is no room yet and the message was not taken. A failure does not change
// the state, because the reason may still wait to be received.
NetResult connection_send(Connection *connection, const ChannelMessage *message);

// Takes the next message. NET_AGAIN means it has not fully arrived, or that it is time for other
// work first. After any other failure the state tells what happened, and nothing more is received.
NetResult connection_receive(Connection *connection, ChannelMessage *out, int64_t now_ms);

// Sends a sign of life if it is time for one. connection_update and connection_receive do it too.
void connection_show_alive(Connection *connection, int64_t now_ms);

// Sends what is in line, shows that this device is still there, and notices a silent one.
// Call it often, after receiving. Receiving shows it too, so a long transfer is no problem.
void connection_update(Connection *connection, int64_t now_ms);
