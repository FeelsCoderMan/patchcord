#include "cpace.h"

#include <sodium.h>
#include <string.h>

#define SUITE_NAME "CPaceRistretto255"
#define HASH_BLOCK 128 // SHA-512 works on blocks of this size.

typedef struct {
    unsigned char bytes[crypto_core_ristretto255_BYTES];
} Point;

// Wraps text without the zero at its end.
static CpaceBytes text_bytes(const char *text)
{
    return (CpaceBytes){text, strlen(text)};
}

// The length of something, as bytes.
typedef struct {
    unsigned char bytes[10];
    size_t size;
} Length;

// Set in every byte of a length but the last.
#define MORE_BYTES 0x80

// Writes a length, 7 bits per byte, the smallest part first. 127 gives 7F, 128 gives 80 01.
static Length write_length(size_t value)
{
    Length length = {0};
    while (value >= MORE_BYTES) {
        length.bytes[length.size++] = (unsigned char)(value % MORE_BYTES | MORE_BYTES);
        value /= MORE_BYTES;
    }
    length.bytes[length.size++] = (unsigned char)value;
    return length;
}

// Hashes the length and then the bytes, so "ab" + "c" never looks like "a" + "bc".
static void hash_part(crypto_hash_sha512_state *hash, CpaceBytes part)
{
    Length length = write_length(part.size);
    crypto_hash_sha512_update(hash, length.bytes, length.size);
    crypto_hash_sha512_update(hash, part.data, part.size);
}

// Does the same as hash_part, for a tag.
static void mac_part(crypto_auth_hmacsha512_state *mac, CpaceBytes part)
{
    Length length = write_length(part.size);
    crypto_auth_hmacsha512_update(mac, length.bytes, length.size);
    crypto_auth_hmacsha512_update(mac, part.data, part.size);
}

// Hashes one message: the share and then the extra bytes.
static void hash_message(crypto_hash_sha512_state *hash, const CpaceMessage *message)
{
    hash_part(hash, (CpaceBytes){message->share, sizeof message->share});
    hash_part(hash, message->extra);
}

// Tells how many zeros fill the first hash block after the name and the code.
// The time to hash then does not depend on the length of the code.
static size_t zero_count(size_t code_size)
{
    size_t name_size = strlen(SUITE_NAME);
    size_t used = 1 + write_length(name_size).size + name_size + write_length(code_size).size +
                  code_size;
    return used < HASH_BLOCK ? HASH_BLOCK - used : 0;
}

// Turns the code into a point on the curve. Both devices start from the same secret point.
static void make_generator(Point *out, const CpaceInputs *inputs)
{
    static const unsigned char zeros[HASH_BLOCK];
    unsigned char digest[crypto_hash_sha512_BYTES];
    crypto_hash_sha512_state hash;
    crypto_hash_sha512_init(&hash);
    hash_part(&hash, text_bytes(SUITE_NAME));
    hash_part(&hash, inputs->code);
    hash_part(&hash, (CpaceBytes){zeros, zero_count(inputs->code.size)});
    hash_part(&hash, inputs->channel);
    hash_part(&hash, inputs->session_id);
    crypto_hash_sha512_final(&hash, digest);
    crypto_core_ristretto255_from_hash(out->bytes, digest);
    sodium_memzero(&hash, sizeof hash);
    sodium_memzero(digest, sizeof digest);
}

bool cpace_make_secret(CpaceSecret *out)
{
    if (sodium_init() < 0) {
        return false;
    }
    crypto_core_ristretto255_scalar_random(out->scalar);
    return true;
}

bool cpace_make_share(CpaceMessage *out, const CpaceSecret *secret, const CpaceInputs *inputs)
{
    Point generator;
    make_generator(&generator, inputs);
    bool ok = crypto_scalarmult_ristretto255(out->share, secret->scalar, generator.bytes) == 0;
    sodium_memzero(&generator, sizeof generator);
    return ok;
}

bool cpace_make_key(CpaceKey *out, const CpaceSide *side, const CpaceMessages *messages)
{
    const CpaceMessage *other = side->role == CPACE_REQUESTER ? &messages->responder
                                                              : &messages->requester;
    Point shared;
    // Fails for bytes that are no point and for the neutral point, as the draft demands.
    if (crypto_scalarmult_ristretto255(shared.bytes, side->secret.scalar, other->share) != 0) {
        sodium_memzero(&shared, sizeof shared);
        return false;
    }
    crypto_hash_sha512_state hash;
    crypto_hash_sha512_init(&hash);
    hash_part(&hash, text_bytes(SUITE_NAME "_ISK"));
    hash_part(&hash, side->session_id);
    hash_part(&hash, (CpaceBytes){shared.bytes, sizeof shared.bytes});
    hash_message(&hash, &messages->requester);
    hash_message(&hash, &messages->responder);
    crypto_hash_sha512_final(&hash, out->bytes);
    sodium_memzero(&hash, sizeof hash);
    sodium_memzero(&shared, sizeof shared);
    return true;
}

// Makes the key that is used only for tags.
static void make_tag_key(CpaceKey *out, const CpaceKey *key, CpaceBytes session_id)
{
    CpaceBytes name = text_bytes("CPaceMac");
    crypto_hash_sha512_state hash;
    crypto_hash_sha512_init(&hash);
    crypto_hash_sha512_update(&hash, name.data, name.size);
    crypto_hash_sha512_update(&hash, session_id.data, session_id.size);
    crypto_hash_sha512_update(&hash, key->bytes, sizeof key->bytes);
    crypto_hash_sha512_final(&hash, out->bytes);
    sodium_memzero(&hash, sizeof hash);
}

CpaceTag cpace_make_tag(const CpaceKey *key, CpaceBytes session_id, const CpaceMessage *own)
{
    CpaceKey tag_key;
    make_tag_key(&tag_key, key, session_id);
    CpaceTag tag;
    crypto_auth_hmacsha512_state mac;
    crypto_auth_hmacsha512_init(&mac, tag_key.bytes, sizeof tag_key.bytes);
    mac_part(&mac, (CpaceBytes){own->share, sizeof own->share});
    mac_part(&mac, own->extra);
    crypto_auth_hmacsha512_final(&mac, tag.bytes);
    sodium_memzero(&tag_key, sizeof tag_key);
    sodium_memzero(&mac, sizeof mac);
    return tag;
}

bool cpace_same_tag(const CpaceTag *a, const CpaceTag *b)
{
    return sodium_memcmp(a->bytes, b->bytes, sizeof a->bytes) == 0;
}
