#include "code.h"

#include "platform/random.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>

#define CODE_COUNT 1000000 // 000000 to 999999.

// The allowed values of one rule.
typedef struct {
    int normal;
    int min;
    int max;
} Range;

static const Range TTL_SECONDS = {.normal = 60, .min = 10, .max = CODE_TTL_MAX_SECONDS};
static const Range MAX_ATTEMPTS = {.normal = 3, .min = 1, .max = 10};

// Reads a number: "30" gives 30. Text that is no number or out of range gives the default.
static int read_number(const char *text, Range range)
{
    if (text == NULL) {
        return range.normal;
    }
    char *end;
    errno = 0;
    long value = strtol(text, &end, 10);
    bool number = end != text && *end == '\0' && errno == 0;
    return number && value >= range.min && value <= range.max ? (int)value : range.normal;
}

CodeRules code_rules_from_text(const char *ttl_seconds, const char *max_attempts)
{
    return (CodeRules){
        .ttl_seconds = read_number(ttl_seconds, TTL_SECONDS),
        .max_attempts = read_number(max_attempts, MAX_ATTEMPTS),
    };
}

CodeRules code_rules_from_environment(void)
{
    return code_rules_from_text(getenv("PATCHCORD_CODE_TTL_SECONDS"),
                                getenv("PATCHCORD_CODE_MAX_ATTEMPTS"));
}

bool code_create(Code *out, const CodeRules *rules, int64_t now_ms)
{
    uint64_t number;
    if (!random_u64(&number)) {
        return false;
    }
    *out = (Code){
        .expires_ms = now_ms + (int64_t)rules->ttl_seconds * 1000,
        .tries_left = rules->max_attempts,
    };
    // The number is so large that every code is equally likely for all practical purposes.
    (void)snprintf(out->digits, sizeof out->digits, "%06u", (unsigned)(number % CODE_COUNT));
    return true;
}

CodeState code_state(const Code *code, int64_t now_ms)
{
    if (code->approved) {
        return CODE_APPROVED;
    }
    if (now_ms >= code->expires_ms) {
        return CODE_EXPIRED;
    }
    return code->tries_left == 0 && !code->trying ? CODE_NO_TRIES : CODE_OPEN;
}

bool code_start_try(Code *code, int64_t now_ms)
{
    if (code->trying || code_state(code, now_ms) != CODE_OPEN) {
        return false;
    }
    code->trying = true;
    code->tries_left--;
    return true;
}

CodeState code_finish_try(Code *code, bool right, int64_t now_ms)
{
    if (code->trying && right && now_ms < code->expires_ms) {
        code->approved = true;
    }
    code->trying = false;
    return code_state(code, now_ms);
}
