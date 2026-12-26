#include "connection.h"

#include <sodium.h>
#include <string.h>

// The only kind that others on the network can see. It differs from every kind in pairing.c.
#define ENCRYPTED 100

// The kinds below CONNECTION_FIRST_KIND. The layers above never see them.
typedef enum {
    ALIVE,
    GOODBYE,
} OwnKind;

// The most messages that the layers above do not see, before other work gets its turn. Without a
// limit, a device could keep us busy forever.
#define UNSEEN_MAX 64

#define NONCE_SIZE crypto_aead_chacha20poly1305_ietf_NPUBBYTES

_Static_assert(CONNECTION_KEY_SIZE == crypto_aead_chacha20poly1305_ietf_KEYBYTES, "key size");
_Static_assert(CONNECTION_TAG_SIZE == crypto_aead_chacha20poly1305_ietf_ABYTES, "tag size");

typedef struct {
    unsigned char bytes[NONCE_SIZE];
} Nonce;

// Writes the number of a message as a nonce: 258 gives 2, 1, 0, 0 and so on.
static Nonce make_nonce(uint64_t count)
{
    Nonce nonce = {0};
    for (size_t i = 0; i < sizeof count; i++) {
        nonce.bytes[i] = (unsigned char)(count >> (8 * i));
    }
    return nonce;
}

// Makes one key per direction, so a message sent back to its sender is not accepted.
static void make_ciphers(Connection *out, const Pairing *pairing)
{
    static const char purpose[] = "Patchcord connection keys";
    unsigned char keys[2][CONNECTION_KEY_SIZE];
    crypto_generichash(keys[0], sizeof keys, (const unsigned char *)purpose, sizeof purpose - 1,
                       pairing->key.bytes, sizeof pairing->key.bytes);
    // The first key is for what the requester sends.
    size_t own = pairing->role == CPACE_REQUESTER ? 0 : 1;
    memcpy(out->sending.key, keys[own], CONNECTION_KEY_SIZE);
    memcpy(out->receiving.key, keys[1 - own], CONNECTION_KEY_SIZE);
    sodium_memzero(keys, sizeof keys);
}

bool connection_open(Connection *out, Pairing *pairing, int64_t now_ms)
{
    if (pairing->state != PAIRING_APPROVED) {
        return false;
    }
    memset(out, 0, sizeof *out);
    out->state = CONNECTION_OPEN;
    out->channel = pairing->channel;
    out->other = pairing->other;
    out->last_heard_ms = now_ms;
    out->next_alive_ms = now_ms + CONNECTION_ALIVE_EVERY_MS;
    make_ciphers(out, pairing);
    sodium_memzero(pairing, sizeof *pairing);
    return true;
}

// Encrypts a message of any kind and puts it in line.
static NetResult send_encrypted(Connection *connection, const ChannelMessage *message)
{
    unsigned char plain[1 + CONNECTION_DATA_SIZE];
    plain[0] = message->kind;
    memcpy(plain + 1, message->data, message->size);

    ConnectionCipher *cipher = &connection->sending;
    Nonce nonce = make_nonce(cipher->count);
    ChannelMessage encrypted = {.kind = ENCRYPTED, .size = 1 + message->size + CONNECTION_TAG_SIZE};
    crypto_aead_chacha20poly1305_ietf_encrypt(encrypted.data, NULL, plain, 1 + message->size, NULL,
                                              0, NULL, nonce.bytes, cipher->key);
    NetResult result = channel_send(&connection->channel, &encrypted);
    // A number may be used again only if nothing encrypted with it left this device.
    if (result != NET_AGAIN) {
        cipher->count++;
    }
    return result;
}

void connection_show_alive(Connection *connection, int64_t now_ms)
{
    if (connection->state == CONNECTION_OPEN && now_ms >= connection->next_alive_ms) {
        // If there is no room, other messages are in line and show the same.
        send_encrypted(connection, &(ChannelMessage){.kind = ALIVE});
        connection->next_alive_ms = now_ms + CONNECTION_ALIVE_EVERY_MS;
    }
}

void connection_end(Connection *connection)
{
    if (connection->state == CONNECTION_OPEN) {
        connection->state = CONNECTION_ENDING;
    }
}

void connection_close(Connection *connection)
{
    if (connection->state == CONNECTION_CLOSED) {
        return;
    }
    if (connection->state == CONNECTION_OPEN) {
        // If this does not get through, the other device sees a lost connection instead.
        send_encrypted(connection, &(ChannelMessage){.kind = GOODBYE});
    }
    channel_close(&connection->channel);
    sodium_memzero(connection, sizeof *connection);
}

NetResult connection_send(Connection *connection, const ChannelMessage *message)
{
    if (connection->state != CONNECTION_OPEN) {
        return NET_CLOSED;
    }
    if (message->size > CONNECTION_DATA_SIZE || message->kind < CONNECTION_FIRST_KIND) {
        return NET_ERROR;
    }
    return send_encrypted(connection, message);
}

// Takes the next message of any kind. NET_ERROR if someone changed, repeated or left out one.
static NetResult receive_encrypted(Connection *connection, ChannelMessage *out)
{
    ChannelMessage encrypted;
    NetResult result = channel_receive(&connection->channel, &encrypted);
    if (result != NET_OK) {
        return result;
    }
    if (encrypted.kind != ENCRYPTED || encrypted.size < 1 + CONNECTION_TAG_SIZE) {
        return NET_ERROR;
    }
    ConnectionCipher *cipher = &connection->receiving;
    Nonce nonce = make_nonce(cipher->count);
    unsigned char plain[1 + CONNECTION_DATA_SIZE];
    if (crypto_aead_chacha20poly1305_ietf_decrypt(plain, NULL, NULL, encrypted.data, encrypted.size,
                                                  NULL, 0, nonce.bytes, cipher->key) != 0) {
        return NET_ERROR;
    }
    cipher->count++;
    out->kind = plain[0];
    out->size = encrypted.size - 1 - CONNECTION_TAG_SIZE;
    memcpy(out->data, plain + 1, out->size);
    return NET_OK;
}

NetResult connection_receive(Connection *connection, ChannelMessage *out, int64_t now_ms)
{
    for (int i = 0; i < UNSEEN_MAX && connection->state == CONNECTION_OPEN; i++) {
        connection_show_alive(connection, now_ms);
        NetResult result = receive_encrypted(connection, out);
        if (result == NET_AGAIN) {
            return result;
        }
        if (result != NET_OK) {
            connection->state = CONNECTION_LOST;
            return result;
        }
        connection->last_heard_ms = now_ms;
        if (out->kind >= CONNECTION_FIRST_KIND) {
            return NET_OK;
        }
        if (out->kind == GOODBYE) {
            connection->state = CONNECTION_ENDED;
        }
    }
    return connection->state == CONNECTION_OPEN ? NET_AGAIN : NET_CLOSED;
}

// Sends the rest and the goodbye. It is over when the other device closes the link or also
// says goodbye. Closing the socket earlier could throw away what is still on its way.
static void update_ending(Connection *connection)
{
    if (!connection->goodbye_sent) {
        ChannelMessage goodbye = {.kind = GOODBYE};
        connection->goodbye_sent = send_encrypted(connection, &goodbye) == NET_OK;
    }
    channel_flush(&connection->channel);
    bool all_sent = connection->goodbye_sent && connection->channel.outgoing_size == 0;

    ChannelMessage message;
    for (int i = 0; i < UNSEEN_MAX; i++) {
        NetResult result = receive_encrypted(connection, &message);
        if (result == NET_AGAIN) {
            break;
        }
        if (result != NET_OK) {
            connection->state = all_sent ? CONNECTION_ENDED : CONNECTION_LOST;
            return;
        }
        // This does not count as hearing from the other device. Otherwise one that keeps talking
        // could keep the connection from ending.
        connection->goodbye_received |= message.kind == GOODBYE;
    }
    if (all_sent && connection->goodbye_received) {
        connection->state = CONNECTION_ENDED;
    }
}

void connection_update(Connection *connection, int64_t now_ms)
{
    if (connection->state == CONNECTION_OPEN) {
        connection_show_alive(connection, now_ms);
        // A broken link shows up when receiving.
        channel_flush(&connection->channel);
    } else if (connection->state == CONNECTION_ENDING) {
        update_ending(connection);
    }
    bool running = connection->state == CONNECTION_OPEN || connection->state == CONNECTION_ENDING;
    if (running && now_ms - connection->last_heard_ms >= CONNECTION_TIMEOUT_MS) {
        connection->state = CONNECTION_LOST;
    }
}
