#include "platform/clock.h"
#include "session/file_request.h"
#include "session/message_kind.h"
#include "tcp_pair.h"

#include <string.h>

static const CodeRules RULES = {.ttl_seconds = 60, .max_attempts = 3};

// More than what fits in line and in the buffers of the system.
#define BIG_SIZE 20000000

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

static void update(Side *side)
{
    ChannelMessage message;
    for (int i = 0; i < 64 && connection_receive(&side->connection, &message, 0) == NET_OK; i++) {
        CHECK(file_requests_receive(&side->files, &message, 0));
    }
    file_request_update(&side->files.sending, &side->connection, 0);
    file_request_update(&side->files.receiving, &side->connection, 0);
    channel_flush(&side->connection.channel);
}

static void run_until(Pair *pair, const FileRequest *request, FileRequestState state)
{
    int64_t end = clock_now_ms() + 30000;
    while (request->state != state) {
        CHECK(clock_now_ms() < end);
        update(&pair->a);
        update(&pair->b);
    }
}

// Every file has its own content, so that mixed up files are noticed.
static unsigned char byte_at(uint64_t position, unsigned char seed)
{
    return (unsigned char)(position * 7 + position / 1000 + seed);
}

static void write_file(const char *path, uint64_t size, unsigned char seed)
{
    FILE *file = path_open(path, "wb");
    CHECK(file != NULL);
    for (uint64_t i = 0; i < size; i++) {
        CHECK(fputc(byte_at(i, seed), file) != EOF);
    }
    CHECK(fclose(file) == 0);
}

static void check_file(const char *path, uint64_t size, unsigned char seed)
{
    uint64_t found = 0;
    CHECK(path_file_size(path, &found) && found == size);
    FILE *file = path_open(path, "rb");
    CHECK(file != NULL);
    for (uint64_t i = 0; i < size; i++) {
        CHECK(fgetc(file) == byte_at(i, seed));
    }
    CHECK(fclose(file) == 0);
}

static bool exists(const char *path)
{
    uint64_t size = 0;
    return path_file_size(path, &size);
}

// Adds a file that is on the disk as "source-..." and arrives without that word.
static void add(FileBatch *batch, const char *path, uint64_t size)
{
    FileEntry file = {.size = size, .path = path};
    CHECK(file_name_clean(file.name, path + strlen("source-")));
    CHECK(file_batch_add(batch, &file));
}

// Asks to send the files and types the right code.
static void approve_into(Pair *pair, Side *from, Side *to, FileBatch *batch, const char *folder)
{
    CHECK(file_request_start(&from->files.sending, batch, &RULES));
    run_until(pair, &to->files.receiving, FILE_REQUEST_ASKING);
    FileBatchDigest seen = file_batch_digest(&to->files.receiving.batch);
    const char *digits = from->files.sending.code.digits;
    Path path = {0};
    CHECK(snprintf(path.text, sizeof path.text, "%s", folder) > 0);
    CHECK(file_request_try_code(&to->files.receiving, digits, &seen, &path));
}

static void approve(Pair *pair, Side *from, Side *to, FileBatch *batch)
{
    approve_into(pair, from, to, batch, ".");
}

static void test_both_directions(void)
{
    static const char *const names[] = {"big.bin", "empty.txt", "small.txt", "gone.txt",
                                        "back.bin"};
    for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) {
        path_remove(names[i]); // From an earlier run.
    }
    write_file("source-big.bin", BIG_SIZE, 1);
    write_file("source-empty.txt", 0, 0);
    write_file("source-small.txt", 5, 2);
    write_file("source-back.bin", BIG_SIZE / 2, 3);
    path_remove("source-gone.txt");

    Pair *pair = start_pair();
    FileBatch there = {0};
    add(&there, "source-big.bin", BIG_SIZE);
    add(&there, "source-gone.txt", 100);
    add(&there, "source-empty.txt", 0);
    add(&there, "source-small.txt", 5);
    FileBatch back = {0};
    add(&back, "source-back.bin", BIG_SIZE / 2);
    approve(pair, &pair->a, &pair->b, &there);
    approve(pair, &pair->b, &pair->a, &back);
    run_until(pair, &pair->a.files.sending, FILE_REQUEST_DONE);
    run_until(pair, &pair->b.files.sending, FILE_REQUEST_DONE);

    // Also the missing file counts, so that the progress reaches the end.
    uint64_t total = file_batch_total(&pair->a.files.sending.batch);
    CHECK(pair->a.files.sending.transfer.moved == total);
    CHECK(pair->b.files.receiving.transfer.moved == total);
    CHECK(pair->a.files.sending.transfer.failed == 1);
    CHECK(pair->b.files.receiving.transfer.failed == 1);
    CHECK(pair->b.files.sending.transfer.failed == 0);
    // Both know which one it is, and that its bytes did not move.
    const FileTransfer *sent = &pair->a.files.sending.transfer;
    const FileTransfer *received = &pair->b.files.receiving.transfer;
    CHECK(sent->failed_files.count == 1 && sent->failed_files.places[0] == 1);
    CHECK(received->failed_files.count == 1 && received->failed_files.places[0] == 1);
    CHECK(sent->skipped == 100 && received->skipped == 100);
    check_file("big.bin", BIG_SIZE, 1);
    check_file("empty.txt", 0, 0);
    check_file("small.txt", 5, 2);
    check_file("back.bin", BIG_SIZE / 2, 3);
    CHECK(!exists("gone.txt") && !exists("patchcord-1.part"));
    stop_pair(pair);
}

// Starts to send the big file and stops when a part of it has arrived.
static void send_half(Pair *pair)
{
    FileBatch batch = {0};
    add(&batch, "source-big.bin", BIG_SIZE);
    approve(pair, &pair->a, &pair->b, &batch);
    while (pair->b.files.receiving.transfer.saver.left == 0 ||
           pair->b.files.receiving.transfer.saver.left > BIG_SIZE / 2) {
        update(&pair->a);
        update(&pair->b);
    }
    CHECK(exists("patchcord-1.part"));
}

static void test_stop(void)
{
    path_remove("big.bin");
    Pair *pair = start_pair();
    send_half(pair);
    file_request_end(&pair->a.files.sending);
    run_until(pair, &pair->b.files.receiving, FILE_REQUEST_CANCELLED);
    CHECK(!exists("patchcord-1.part"));

    // Data that is still on its way after a rejection is ignored.
    send_half(pair);
    file_request_end(&pair->b.files.receiving);
    CHECK(!exists("patchcord-1.part"));
    CHECK(pair->b.files.receiving.state == FILE_REQUEST_STOPPED);
    run_until(pair, &pair->a.files.sending, FILE_REQUEST_STOPPED);

    // The folder disappears, for example with a USB stick.
    FileBatch batch = {0};
    add(&batch, "source-big.bin", BIG_SIZE);
    approve_into(pair, &pair->a, &pair->b, &batch, "gone");
    run_until(pair, &pair->a.files.sending, FILE_REQUEST_FAILED);
    CHECK(pair->b.files.receiving.state == FILE_REQUEST_FAILED);

    // The connection ends in the middle.
    send_half(pair);
    stop_pair(pair);
    CHECK(!exists("patchcord-1.part") && !exists("big.bin"));
}

// With exactly as many messages as one call sends, that call must already say that it is done.
// Otherwise the answer of the other device seems to come too early.
static void test_full_round(void)
{
    Pair *pair = start_pair();
    FileBatch batch = {0};
    FileTransfer transfer = {0};
    for (int i = 0; i < 256; i++) {
        // Without a path, each file gives one message: it is skipped.
        CHECK(file_batch_add(&batch, &(FileEntry){.name = "none.txt", .size = 1}));
    }
    CHECK(file_transfer_send(&transfer, &batch, &pair->a.connection));
    CHECK(transfer.index == batch.count && !transfer.has_message);
    CHECK(transfer.failed == 256 && transfer.failed_files.count == FAILED_FILES_MAX);
    file_batch_clear(&batch);
    stop_pair(pair);
}

// Messages that a device which follows the rules never sends.
static void test_rules(void)
{
    ChannelMessage data = {.kind = MESSAGE_FILE_DATA, .size = 6};
    ChannelMessage end = {.kind = MESSAGE_FILE_END, .size = 3};
    FileBatch batch = {0};
    FileTransfer transfer = {0};
    CHECK(file_batch_add(&batch, &(FileEntry){.name = "rules.txt", .size = 5}));
    // More than the approved size.
    CHECK(file_transfer_receive(&transfer, &batch, ".", &data) == FILE_TRANSFER_INVALID);
    file_transfer_stop(&transfer);
    CHECK(file_transfer_receive(&transfer, &batch, ".", &end) == FILE_TRANSFER_INVALID);
    file_transfer_stop(&transfer);

    // The checksum is wrong: the file fails, and it was the last one.
    data.size = 5;
    end.size = FILE_CHECKSUM_SIZE;
    CHECK(file_transfer_receive(&transfer, &batch, ".", &data) == FILE_TRANSFER_RUNNING);
    CHECK(file_transfer_receive(&transfer, &batch, ".", &end) == FILE_TRANSFER_DONE);
    CHECK(transfer.failed == 1);
    CHECK(file_transfer_receive(&transfer, &batch, ".", &data) == FILE_TRANSFER_INVALID);
    file_batch_clear(&batch);
    CHECK(!exists("rules.txt") && !exists("patchcord-1.part"));

    // Files before our user typed a code, and an answer before everything was sent.
    FileRequests files = {.receiving = {.state = FILE_REQUEST_ASKING}};
    CHECK(!file_requests_receive(&files, &data, 0));
    files.sending.state = FILE_REQUEST_APPROVED;
    ChannelMessage saved = {.kind = MESSAGE_FILE_SAVED, .size = 4};
    CHECK(!file_requests_receive(&files, &saved, 0));
}

int main(void)
{
    CHECK(net_start());
    path_remove("patchcord-1.part");
    test_both_directions();
    test_stop();
    test_full_round();
    test_rules();
    net_stop();
    return 0;
}
