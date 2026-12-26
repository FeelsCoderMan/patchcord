#include "platform/clock.h"
#include "session/file_request.h"
#include "session/message_kind.h"
#include "tcp_pair.h"

#include <string.h>

static const CodeRules RULES = {.ttl_seconds = 60, .max_attempts = 2};

typedef struct {
    Connection connection;
    FileRequests files;
} Side;

typedef struct {
    Side a;
    Side b;
} Pair;

static void open_side(Side *out, NetSocket socket, CpaceRole role)
{
    Pairing pairing = {.state = PAIRING_APPROVED, .role = role};
    channel_open(&pairing.channel, socket);
    *out = (Side){0};
    CHECK(connection_open(&out->connection, &pairing, 0));
}

static Pair *start_pair(void)
{
    static Pair pair;
    TcpPair sockets = tcp_pair();
    open_side(&pair.a, sockets.a, CPACE_REQUESTER);
    open_side(&pair.b, sockets.b, CPACE_RESPONDER);
    return &pair;
}

static void stop_pair(Pair *pair)
{
    file_requests_clear(&pair->a.files);
    file_requests_clear(&pair->b.files);
    connection_close(&pair->a.connection);
    connection_close(&pair->b.connection);
}

static void update(Side *side, int64_t now_ms)
{
    file_request_update(&side->files.sending, &side->connection, now_ms);
    file_request_update(&side->files.receiving, &side->connection, now_ms);
    ChannelMessage message;
    while (connection_receive(&side->connection, &message, now_ms) == NET_OK) {
        CHECK(file_requests_receive(&side->files, &message, now_ms));
    }
    channel_flush(&side->connection.channel);
}

// Lets both sides work until a request has this state.
static void run_until(Pair *pair, const FileRequest *request, FileRequestState state)
{
    int64_t end = clock_now_ms() + 10000;
    while (request->state != state) {
        CHECK(clock_now_ms() < end);
        update(&pair->a, 0);
        update(&pair->b, 0);
    }
}

// Asks to send this many files from one side, until the other user can decide.
static void ask(Pair *pair, Side *from, Side *to, size_t count)
{
    FileBatch batch = {0};
    for (size_t i = 0; i < count; i++) {
        FileEntry file = {.size = i};
        CHECK(snprintf(file.name, sizeof file.name, "file %zu.txt", i) > 0);
        CHECK(file_batch_add(&batch, &file));
    }
    CHECK(file_request_start(&from->files.sending, &batch, &RULES));
    CHECK(batch.count == 0);
    run_until(pair, &to->files.receiving, FILE_REQUEST_ASKING);
    CHECK(from->files.sending.state == FILE_REQUEST_SHOWING_CODE);
    const FileBatch *shown = &to->files.receiving.batch;
    CHECK(shown->count == count && shown->files[count - 1].size == count - 1);
}

// Tries digits for the list that the responder has right now.
static bool try_code(FileRequest *request, const char *digits)
{
    FileBatchDigest seen = file_batch_digest(&request->batch);
    return file_request_try_code(request, digits, &seen, &(Path){"."});
}

static void type_wrong_code(Side *from, Side *to)
{
    char digits[CODE_LENGTH + 1];
    memcpy(digits, from->files.sending.code.digits, sizeof digits);
    digits[0] = digits[0] == '9' ? '0' : (char)(digits[0] + 1);
    CHECK(try_code(&to->files.receiving, digits));
}

static void approve(Pair *pair, Side *from, Side *to)
{
    CHECK(try_code(&to->files.receiving, from->files.sending.code.digits));
    // These files do not exist, so all of them are skipped.
    run_until(pair, &from->files.sending, FILE_REQUEST_DONE);
    CHECK(to->files.receiving.state == FILE_REQUEST_DONE);
    CHECK(from->files.sending.transfer.failed == from->files.sending.batch.count);
    CHECK(to->files.receiving.transfer.failed == from->files.sending.batch.count);
}

static void test_approve(void)
{
    // A list that is much longer than what fits in line, and both directions at once.
    Pair *pair = start_pair();
    ask(pair, &pair->a, &pair->b, 20000);
    ask(pair, &pair->b, &pair->a, 1);
    CHECK(!try_code(&pair->b.files.receiving, "12345"));
    type_wrong_code(&pair->a, &pair->b);
    run_until(pair, &pair->b.files.receiving, FILE_REQUEST_ASKING);
    CHECK(pair->b.files.receiving.wrong_code);
    approve(pair, &pair->a, &pair->b);
    approve(pair, &pair->b, &pair->a);

    // Nothing new starts while another request goes on, and never with an empty list.
    ask(pair, &pair->a, &pair->b, 1);
    FileBatch batch = {0};
    CHECK(!file_request_start(&pair->a.files.sending, &batch, &RULES));
    CHECK(file_batch_add(&batch, &(FileEntry){.name = "late"}));
    CHECK(!file_request_start(&pair->a.files.sending, &batch, &RULES));
    CHECK(batch.count == 1);
    file_batch_clear(&batch);
    stop_pair(pair);
}

static void test_other_list(void)
{
    // The right code does not approve a list that differs from the one the user saw.
    Pair *pair = start_pair();
    ask(pair, &pair->a, &pair->b, 2);
    FileBatchDigest seen = file_batch_digest(&pair->b.files.receiving.batch);
    pair->b.files.receiving.batch.files[1].size = 5;
    const char *digits = pair->a.files.sending.code.digits;
    CHECK(!file_request_try_code(&pair->b.files.receiving, digits, &seen, &(Path){"."}));
    CHECK(try_code(&pair->b.files.receiving, digits));
    run_until(pair, &pair->b.files.receiving, FILE_REQUEST_ASKING);
    CHECK(pair->b.files.receiving.wrong_code);
    stop_pair(pair);
}

static void test_endings(void)
{
    Pair *pair = start_pair();
    const FileRequest *sending = &pair->a.files.sending;
    FileRequest *receiving = &pair->b.files.receiving;

    ask(pair, &pair->a, &pair->b, 3);
    type_wrong_code(&pair->a, &pair->b);
    run_until(pair, receiving, FILE_REQUEST_ASKING);
    type_wrong_code(&pair->a, &pair->b);
    run_until(pair, receiving, FILE_REQUEST_NO_TRIES);
    CHECK(sending->state == FILE_REQUEST_NO_TRIES);

    ask(pair, &pair->a, &pair->b, 2);
    CHECK(!receiving->wrong_code);
    file_request_end(receiving);
    run_until(pair, sending, FILE_REQUEST_REJECTED);

    ask(pair, &pair->a, &pair->b, 2);
    file_request_end(&pair->a.files.sending);
    run_until(pair, receiving, FILE_REQUEST_CANCELLED);

    // The code expires while the user looks at it.
    ask(pair, &pair->a, &pair->b, 2);
    update(&pair->a, 60000);
    CHECK(sending->state == FILE_REQUEST_EXPIRED);
    run_until(pair, receiving, FILE_REQUEST_EXPIRED);

    // The user rejects just after typing the right code.
    ask(pair, &pair->a, &pair->b, 2);
    CHECK(try_code(receiving, sending->code.digits));
    update(&pair->b, 0);
    file_request_end(receiving);
    run_until(pair, sending, FILE_REQUEST_STOPPED);
    CHECK(receiving->state == FILE_REQUEST_REJECTED);
    stop_pair(pair);
}

// Messages that a device which follows the rules never sends.
static void test_rules(void)
{
    FileRequests files = {0};
    ChannelMessage approved = {.kind = MESSAGE_FILE_APPROVED};
    ChannelMessage ask_early = {.kind = MESSAGE_FILE_ASK, .size = 3, .data = {1, 0, 60}};
    ChannelMessage unknown = {.kind = MESSAGE_FILE_REJECT + 1};
    ChannelMessage entry = {.kind = MESSAGE_FILE_ENTRY};
    CHECK(!file_requests_receive(&files, &ask_early, 0));
    CHECK(!file_requests_receive(&files, &unknown, 0));
    CHECK(!file_requests_receive(&files, &entry, 0));
    file_entry_write(&entry, &(FileEntry){.name = "a"});
    CHECK(file_requests_receive(&files, &entry, 0));
    CHECK(!file_requests_receive(&files, &approved, 0));
    CHECK(file_requests_receive(&files, &ask_early, 0));

    // Approving, or changing the list, before our user typed a code.
    CHECK(files.receiving.state == FILE_REQUEST_ASKING);
    CHECK(!file_requests_receive(&files, &approved, 0));
    CHECK(!file_requests_receive(&files, &entry, 0));
    file_requests_clear(&files);
}

int main(void)
{
    CHECK(net_start());
    test_approve();
    test_other_list();
    test_endings();
    test_rules();
    net_stop();
    return 0;
}
