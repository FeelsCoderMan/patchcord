#include "connection.h"

#include <sodium.h>
#include <string.h>

// The only kind that others on the network can see. It differs from every kind in pairing.c.
#define ENCRYPTED 100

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

bool connection_open(Connection *out, Pairing *pairing)
{
    if (pairing->state != PAIRING_APPROVED) {
        return false;
    }
    memset(out, 0, sizeof *out);
    out->channel = pairing->channel;
    out->other = pairing->other;
    make_ciphers(out, pairing);
    sodium_memzero(pairing, sizeof *pairing);
    return true;
}

void connection_close(Connection *connection)
{
    channel_close(&connection->channel);
    sodium_memzero(connection, sizeof *connection);
}

NetResult connection_send(Connection *connection, const ChannelMessage *message)
{
    if (message->size > CONNECTION_DATA_SIZE) {
        return NET_ERROR;
    }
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

NetResult connection_receive(Connection *connection, ChannelMessage *out)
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
