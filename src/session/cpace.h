// CPace: turns a short code into a strong key that both devices share.
// Someone who records the network learns nothing about the code or the key.
// Follows draft-irtf-cfrg-cpace-21, cipher suite CPACE-RISTR255-SHA512, requester goes first.
#pragma once

#include <stdbool.h>
#include <stddef.h>

#define CPACE_SHARE_SIZE 32
#define CPACE_KEY_SIZE   64
#define CPACE_TAG_SIZE   64

typedef struct {
    const void *data;
    size_t size;
} CpaceBytes;

// What both devices must know before they start. If anything differs, their keys differ.
typedef struct {
    CpaceBytes code;
    CpaceBytes channel;    // Who talks to whom, for example both device ids.
    CpaceBytes session_id; // New for every try.
} CpaceInputs;

// A random number that never leaves this device. Use it for one try only.
typedef struct {
    unsigned char scalar[32];
} CpaceSecret;

// What one device sends to the other.
typedef struct {
    unsigned char share[CPACE_SHARE_SIZE];
    CpaceBytes extra; // Sent along in the open. If someone changes it, the keys differ.
} CpaceMessage;

typedef struct {
    CpaceMessage requester;
    CpaceMessage responder;
} CpaceMessages;

typedef enum {
    CPACE_REQUESTER,
    CPACE_RESPONDER,
} CpaceRole;

// Everything this device needs to make the key.
typedef struct {
    CpaceRole role;
    CpaceSecret secret;
    CpaceBytes session_id;
} CpaceSide;

typedef struct {
    unsigned char bytes[CPACE_KEY_SIZE];
} CpaceKey;

typedef struct {
    unsigned char bytes[CPACE_TAG_SIZE];
} CpaceTag;

// Makes a new random secret. False if the system has no random numbers.
bool cpace_make_secret(CpaceSecret *out);

// Makes the share to send, from the secret and the code. False if the secret is not valid.
bool cpace_make_share(CpaceMessage *out, const CpaceSecret *secret, const CpaceInputs *inputs);

// Makes the shared key after both messages are known. False if the other share is not valid.
// A key alone does not prove that the code was right. Compare tags for that.
bool cpace_make_key(CpaceKey *out, const CpaceSide *side, const CpaceMessages *messages);

// Makes the proof that a device has the key. Each device sends the tag of its own message.
CpaceTag cpace_make_tag(const CpaceKey *key, CpaceBytes session_id, const CpaceMessage *own);

// Compares two tags without telling an attacker, by its speed, how much was right.
bool cpace_same_tag(const CpaceTag *a, const CpaceTag *b);
