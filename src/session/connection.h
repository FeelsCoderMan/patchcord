// An approved link between two devices. Everything on it is encrypted.
#pragma once

#include "pairing.h"

#define CONNECTION_KEY_SIZE 32
#define CONNECTION_TAG_SIZE 16
// One byte of each channel message holds the hidden kind.
#define CONNECTION_DATA_SIZE (CHANNEL_DATA_SIZE - 1 - CONNECTION_TAG_SIZE)

// Encrypts the messages that go in one direction.
typedef struct {
    unsigned char key[CONNECTION_KEY_SIZE];
    uint64_t count; // Messages so far. Each one is encrypted with its own number.
} ConnectionCipher;

typedef struct {
    Channel channel;
    Device other;
    ConnectionCipher sending;
    ConnectionCipher receiving;
} Connection;

// Takes over the socket and the key of an approved pairing, and wipes the pairing.
// Do not close the pairing after that. False, and nothing changes, if it is not approved.
bool connection_open(Connection *out, Pairing *pairing);

// Closes the socket and wipes the keys from memory.
void connection_close(Connection *connection);

// Encrypts a message of up to CONNECTION_DATA_SIZE bytes and puts it in line.
// NET_AGAIN means there is no room yet and the message was not taken.
NetResult connection_send(Connection *connection, const ChannelMessage *message);

// Takes the next message. NET_AGAIN means it has not fully arrived. NET_ERROR also means that
// someone changed, repeated or left out a message, so close the connection.
NetResult connection_receive(Connection *connection, ChannelMessage *out);
