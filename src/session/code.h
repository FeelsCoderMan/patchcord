// The six digits that approve exactly one request. The device that shows them keeps these rules.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define CODE_LENGTH          6
#define CODE_TTL_MAX_SECONDS 600

// How long a code works and how many tries it allows.
typedef struct {
    int ttl_seconds;
    int max_attempts;
} CodeRules;

typedef enum {
    CODE_OPEN,     // Waiting for the right digits.
    CODE_APPROVED, // The right digits came. The code cannot be used again.
    CODE_EXPIRED,  // The time is over.
    CODE_NO_TRIES, // The last try was wrong.
} CodeState;

typedef struct {
    char digits[CODE_LENGTH + 1]; // For example "042917".
    int64_t expires_ms;
    int tries_left;
    bool trying; // A try has started and is not finished yet.
    bool approved;
} Code;

// Reads the rules from their text: "30" and "5" give 30 seconds and 5 tries.
// NULL, or anything outside the allowed range, gives the default.
CodeRules code_rules_from_text(const char *ttl_seconds, const char *max_attempts);

// Reads PATCHCORD_CODE_TTL_SECONDS and PATCHCORD_CODE_MAX_ATTEMPTS.
CodeRules code_rules_from_environment(void);

// Makes a new random code. False if the system has no random numbers.
bool code_create(Code *out, const CodeRules *rules, int64_t now_ms);

// Tells whether the code still works.
CodeState code_state(const Code *code, int64_t now_ms);

// Uses up one try. Call it before checking any digits, so that a guess always costs a try.
// False if the code no longer works or another try is not finished.
bool code_start_try(Code *code, int64_t now_ms);

// Ends the try that was started. The right digits approve the code if it has not expired.
CodeState code_finish_try(Code *code, bool right, int64_t now_ms);
