#include "check.h"
#include "session/code.h"

#include <string.h>

static const CodeRules RULES = {.ttl_seconds = 60, .max_attempts = 3};

static Code new_code(void)
{
    Code code;
    CHECK(code_create(&code, &RULES, 0));
    return code;
}

static void check_rules(const char *ttl, const char *attempts, CodeRules expected)
{
    CodeRules rules = code_rules_from_text(ttl, attempts);
    CHECK(rules.ttl_seconds == expected.ttl_seconds);
    CHECK(rules.max_attempts == expected.max_attempts);
}

static void test_rules(void)
{
    check_rules(NULL, NULL, (CodeRules){60, 3});
    check_rules("10", "1", (CodeRules){10, 1});
    check_rules("600", "10", (CodeRules){600, 10});
    check_rules("9", "0", (CodeRules){60, 3});
    check_rules("601", "11", (CodeRules){60, 3});
    check_rules("", "", (CodeRules){60, 3});
    check_rules("30s", "-1", (CodeRules){60, 3});
    check_rules("99999999999999999999", "x", (CodeRules){60, 3});
}

static void test_digits(void)
{
    Code first = new_code();
    bool different = false;
    for (int i = 0; i < 1000; i++) {
        Code code = new_code();
        CHECK(strlen(code.digits) == CODE_LENGTH);
        CHECK(strspn(code.digits, "0123456789") == CODE_LENGTH);
        different = different || strcmp(code.digits, first.digits) != 0;
    }
    CHECK(different);
}

static void test_right_digits(void)
{
    Code code = new_code();
    CHECK(code_state(&code, 0) == CODE_OPEN);
    CHECK(code_start_try(&code, 0));
    CHECK(code_finish_try(&code, true, 0) == CODE_APPROVED);

    // One code approves one request only.
    CHECK(!code_start_try(&code, 0));
    CHECK(code_state(&code, 60000) == CODE_APPROVED);
}

static void test_wrong_digits(void)
{
    Code code = new_code();
    for (int i = 0; i < RULES.max_attempts; i++) {
        CHECK(code_state(&code, 0) == CODE_OPEN);
        CHECK(code_start_try(&code, 0));
        // A second guess at the same time is refused and costs nothing.
        CHECK(!code_start_try(&code, 0));
        CHECK(code_state(&code, 0) == CODE_OPEN);
        code_finish_try(&code, false, 0);
    }
    CHECK(code_state(&code, 0) == CODE_NO_TRIES);
    CHECK(!code_start_try(&code, 0));
}

static void test_last_try_right(void)
{
    Code code = new_code();
    for (int i = 1; i < RULES.max_attempts; i++) {
        CHECK(code_start_try(&code, 0));
        code_finish_try(&code, false, 0);
    }
    CHECK(code_start_try(&code, 0));
    CHECK(code_finish_try(&code, true, 0) == CODE_APPROVED);
}

static void test_too_late(void)
{
    Code code = new_code();
    CHECK(code_state(&code, 59999) == CODE_OPEN);
    CHECK(code_state(&code, 60000) == CODE_EXPIRED);
    CHECK(!code_start_try(&code, 60000));

    // Started in time, but the right digits came too late.
    CHECK(code_start_try(&code, 59999));
    CHECK(code_finish_try(&code, true, 60000) == CODE_EXPIRED);
}

static void test_no_try_started(void)
{
    Code code = new_code();
    CHECK(code_finish_try(&code, true, 0) == CODE_OPEN);
}

int main(void)
{
    test_rules();
    test_digits();
    test_right_digits();
    test_wrong_digits();
    test_last_try_right();
    test_too_late();
    test_no_try_started();
    return 0;
}
