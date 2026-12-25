#include "check.h"
#include "session/cpace.h"

#include <sodium.h>
#include <string.h>

// Published in draft-irtf-cfrg-cpace-21, appendix B.3.
#define CI "\x0b" "A_initiator" "\x0b" "B_responder"
static const char SESSION_ID[] = "7e4b4791d6a8ef019b936c79fb7f2c57";
static const char SECRET_A[] =
    "da3d23700a9e5699258aef94dc060dfda5ebb61f02a5ea77fad53f4ff0976d08";
static const char SECRET_B[] =
    "d2316b454718c35362d83d69df6320f38578ed5984651435e2949762d900b80d";
static const char SHARE_A[] =
    "d6bac480f2c386c394efc7c47adb9925dcd2630b64f240c50f8d0eec482b9157";
static const char SHARE_B[] =
    "3ea7e0b19560d7c0b0f5734f63b955286dfa8232b5ebe63324e2d9e7433f7258";
static const char KEY[] =
    "b69effbf61b51d56401c0f65601abe428de8206feaaf0e32198896dcae7b35cd"
    "2b38950a39dfd5d4a79164614c2984f7daa460b588c1e80c3fa2068af7900447";
static const char NOT_A_POINT[] =
    "2b3c6b8c4f3800e7aef6864025b4ed79bd599117e427c41bd47d93d654b4a51c";
static const char NEUTRAL_POINT[] =
    "0000000000000000000000000000000000000000000000000000000000000000";

// Reads hex text into exactly size bytes.
static void from_hex(unsigned char *out, size_t size, const char *hex)
{
    size_t length;
    CHECK(sodium_hex2bin(out, size, hex, strlen(hex), NULL, &length, NULL) == 0);
    CHECK(length == size);
}

// Both devices with the published numbers.
typedef struct {
    unsigned char session_id[16];
    CpaceInputs inputs;
    CpaceSide requester;
    CpaceSide responder;
    CpaceMessages messages;
} Example;

static void set_up(Example *example)
{
    from_hex(example->session_id, sizeof example->session_id, SESSION_ID);
    CpaceBytes session_id = {example->session_id, sizeof example->session_id};
    example->inputs = (CpaceInputs){{"Password", 8}, {CI, strlen(CI)}, session_id};
    example->requester = (CpaceSide){.role = CPACE_REQUESTER, .session_id = session_id};
    example->responder = (CpaceSide){.role = CPACE_RESPONDER, .session_id = session_id};
    from_hex(example->requester.secret.scalar, 32, SECRET_A);
    from_hex(example->responder.secret.scalar, 32, SECRET_B);
    example->messages.requester.extra = (CpaceBytes){"ADa", 3};
    example->messages.responder.extra = (CpaceBytes){"ADb", 3};
    CHECK(cpace_make_share(&example->messages.requester, &example->requester.secret,
                           &example->inputs));
    CHECK(cpace_make_share(&example->messages.responder, &example->responder.secret,
                           &example->inputs));
}

static void test_published_numbers(void)
{
    Example example;
    set_up(&example);
    unsigned char share[CPACE_SHARE_SIZE];
    from_hex(share, sizeof share, SHARE_A);
    CHECK(memcmp(example.messages.requester.share, share, sizeof share) == 0);
    from_hex(share, sizeof share, SHARE_B);
    CHECK(memcmp(example.messages.responder.share, share, sizeof share) == 0);

    CpaceKey expected, key;
    from_hex(expected.bytes, sizeof expected.bytes, KEY);
    CHECK(cpace_make_key(&key, &example.requester, &example.messages));
    CHECK(memcmp(&key, &expected, sizeof key) == 0);
    CHECK(cpace_make_key(&key, &example.responder, &example.messages));
    CHECK(memcmp(&key, &expected, sizeof key) == 0);
}

// An attacker may send bytes that would make the key easy to guess.
static void test_bad_shares(void)
{
    static const char *const bad[] = {NOT_A_POINT, NEUTRAL_POINT};
    for (size_t i = 0; i < 2; i++) {
        Example example;
        CpaceKey key;
        set_up(&example);
        from_hex(example.messages.responder.share, CPACE_SHARE_SIZE, bad[i]);
        CHECK(!cpace_make_key(&key, &example.requester, &example.messages));
        from_hex(example.messages.requester.share, CPACE_SHARE_SIZE, bad[i]);
        CHECK(!cpace_make_key(&key, &example.responder, &example.messages));
    }
}

// Runs a whole exchange with new secrets and tells whether the tags match.
static bool codes_match(const char *shown, const char *typed)
{
    CpaceInputs inputs = {.channel = {"a>b", 3}, .session_id = {"1", 1}};
    CpaceSide requester = {.role = CPACE_REQUESTER, .session_id = inputs.session_id};
    CpaceSide responder = {.role = CPACE_RESPONDER, .session_id = inputs.session_id};
    CpaceMessages messages = {0};
    CHECK(cpace_make_secret(&requester.secret) && cpace_make_secret(&responder.secret));
    inputs.code = (CpaceBytes){shown, strlen(shown)};
    CHECK(cpace_make_share(&messages.requester, &requester.secret, &inputs));
    inputs.code = (CpaceBytes){typed, strlen(typed)};
    CHECK(cpace_make_share(&messages.responder, &responder.secret, &inputs));

    CpaceKey key_a, key_b;
    CHECK(cpace_make_key(&key_a, &requester, &messages));
    CHECK(cpace_make_key(&key_b, &responder, &messages));
    CpaceTag tag_a = cpace_make_tag(&key_a, inputs.session_id, &messages.requester);
    CpaceTag same = cpace_make_tag(&key_b, inputs.session_id, &messages.requester);
    CpaceTag other = cpace_make_tag(&key_b, inputs.session_id, &messages.responder);
    // The other device's tag must differ, or it could simply be sent back.
    CHECK(!cpace_same_tag(&tag_a, &other));
    return cpace_same_tag(&tag_a, &same);
}

int main(void)
{
    CHECK(sodium_init() >= 0);
    test_published_numbers();
    test_bad_shares();
    CHECK(codes_match("042917", "042917"));
    CHECK(!codes_match("042917", "042918"));
    CHECK(!codes_match("042917", ""));
    return 0;
}
