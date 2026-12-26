// Sends damaged and made up messages to everything that reads from the network. Each run uses the
// same ones. "make sanitize" also notices if one of them breaks the memory.
#include "platform/clock.h"
#include "platform/path.h"
#include "session/connector.h"
#include "session/message_kind.h"
#include "tcp_pair.h"

#include <string.h>

#define DATAGRAM_ROUNDS 20000
#define LINK_ROUNDS     200
#define PAIRING_ROUNDS  300
#define MESSAGE_ROUNDS  100000
#define TIMEOUT_MS      10000
#define PART_FILE       "patchcord-1.part"

static const CodeRules RULES = {.ttl_seconds = 60, .max_attempts = 2};
static const Device LAPTOP = {.id = 1, .name = "laptop"};
static const Device DESKTOP = {.id = 2, .name = "desktop"};

// Returns a number from 0 to limit - 1. The order is always the same (xorshift).
static size_t pick(size_t limit)
{
    static uint64_t state = 0x9E3779B97F4A7C15;
    state ^= state << 13;
    state ^= state >> 7;
    state ^= state << 17;
    return (size_t)(state % limit);
}

static bool one_in(size_t count)
{
    return pick(count) == 0;
}

static unsigned char any_byte(void)
{
    return (unsigned char)pick(UINT8_MAX + 1);
}

// Changes up to four bytes, and sometimes the size. New bytes at the end are random.
static void damage(unsigned char *data, size_t *size, size_t capacity)
{
    if (one_in(3)) {
        size_t before = *size;
        *size = one_in(2) ? pick(capacity + 1) : pick(before + 2);
        for (size_t i = before; i < *size; i++) {
            data[i] = any_byte();
        }
    }
    for (size_t i = pick(4) + 1; i > 0 && *size > 0; i--) {
        data[pick(*size)] = any_byte();
    }
}

static void test_datagrams(void)
{
    DiscoveryMessage message = {DISCOVERY_ASK, DISCOVERY_RECEIVER, LAPTOP};
    size_t accepted = 0;
    for (int round = 0; round < DATAGRAM_ROUNDS; round++) {
        NetDatagram datagram;
        DiscoveryMessage read;
        CHECK(discovery_message_write(&datagram, &message));
        damage(datagram.data, &datagram.size, sizeof datagram.data);
        if (!discovery_message_read(&read, &datagram)) {
            continue;
        }
        accepted++;
        CHECK(memchr(read.device.name, '\0', sizeof read.device.name) != NULL);
        for (const char *letter = read.device.name; *letter != '\0'; letter++) {
            CHECK(*letter >= ' ' && *letter <= '~');
        }
    }
    CHECK(accepted > 0 && accepted < DATAGRAM_ROUNDS);
}

static void open_connector(Connector *out, Device self)
{
    NetSocket listener;
    CHECK(net_tcp_listen(0, &listener));
    CHECK(net_local_address(listener, &self.address));
    self.address.ip = NET_IP_LOOPBACK;
    connector_open(out, listener, &self, &RULES);
}

// Catches the bytes of a real request, with the header of the channel. Returns how many.
static size_t catch_request(unsigned char out[CHANNEL_FRAME_SIZE])
{
    TcpPair sockets = tcp_pair();
    Pairing pairing;
    CHECK(pairing_request(&pairing, &(PairingLink){sockets.a, LAPTOP, DESKTOP}, &RULES, 0));
    wait_ready(sockets.b, false);
    NetInput input = {.data = out, .size = CHANNEL_FRAME_SIZE};
    CHECK(net_tcp_receive(sockets.b, &input) == NET_OK);
    pairing_close(&pairing);
    net_close(sockets.b);
    return input.received;
}

// Any device can connect and send bytes before there is a code. The app must then still work.
static void test_links(void)
{
    static Connector desktop;
    static Connector laptop;
    open_connector(&desktop, DESKTOP);
    unsigned char request[CHANNEL_FRAME_SIZE];
    size_t request_size = catch_request(request);
    for (int round = 0; round < LINK_ROUNDS; round++) {
        unsigned char bytes[CHANNEL_FRAME_SIZE];
        size_t size = request_size;
        memcpy(bytes, request, request_size);
        damage(bytes, &size, sizeof bytes);
        NetSocket socket;
        CHECK(net_tcp_connect(desktop.self.address, &socket));
        wait_ready(socket, true);
        CHECK(net_tcp_connect_result(socket) == NET_OK);
        net_tcp_send(socket, &(NetOutput){.data = bytes, .size = size});
        net_close(socket);

        int64_t end = clock_now_ms() + TIMEOUT_MS;
        while (desktop.pairing.state == PAIRING_CLOSED) {
            CHECK(clock_now_ms() < end);
            connector_update(&desktop, 1);
        }
        while (desktop.pairing.state != PAIRING_CLOSED) {
            CHECK(clock_now_ms() < end && desktop.pairing.state <= PAIRING_ASKING);
            connector_update(&desktop, 1);
        }
    }

    open_connector(&laptop, LAPTOP);
    connector_request(&laptop, &desktop.self);
    int64_t end = clock_now_ms() + TIMEOUT_MS;
    while (desktop.status.state != CONNECTOR_CONNECTED) {
        CHECK(clock_now_ms() < end);
        connector_update(&laptop, 1);
        connector_update(&desktop, 1);
        connector_try_code(&desktop, laptop.status.code.digits);
    }
    connector_close(&laptop);
    connector_close(&desktop);
}

// Two devices that pair, and someone between them who damages one message.
typedef struct {
    Pairing requester;
    Pairing responder;
    Channel to_requester;
    Channel to_responder;
    size_t until_damage; // How many messages still pass unchanged.
} Between;

// Passes on what arrived from one device to the other.
static void pass_on(Between *between, Channel *from, Channel *to)
{
    ChannelMessage message;
    while (channel_receive(from, &message) == NET_OK) {
        if (between->until_damage-- == 0) {
            if (one_in(4)) {
                message.kind = (unsigned char)pick(10);
            } else {
                damage(message.data, &message.size, sizeof message.data);
            }
        }
        channel_send(to, &message);
    }
}

static bool is_running(const Pairing *pairing)
{
    return pairing->state >= PAIRING_WAITING && pairing->state <= PAIRING_CHECKING;
}

// Pairs with the right code. Returns whether both devices approved it.
static bool pair_damaged(Between *between)
{
    Pairing *requester = &between->requester;
    Pairing *responder = &between->responder;
    int64_t end = clock_now_ms() + TIMEOUT_MS;
    // An approved requester waits for nothing more, but the responder still does.
    while (is_running(responder) &&
           (is_running(requester) || requester->state == PAIRING_APPROVED)) {
        CHECK(clock_now_ms() < end);
        pairing_update(requester, 0);
        pass_on(between, &between->to_requester, &between->to_responder);
        pairing_update(responder, 0);
        pairing_try_code(responder, requester->code.digits, 0);
        pass_on(between, &between->to_responder, &between->to_requester);
    }
    return requester->state == PAIRING_APPROVED && responder->state == PAIRING_APPROVED;
}

static void test_pairing(void)
{
    static Between between;
    size_t approved = 0;
    for (int round = 0; round < PAIRING_ROUNDS; round++) {
        TcpPair left = tcp_pair();
        TcpPair right = tcp_pair();
        channel_open(&between.to_requester, left.b);
        channel_open(&between.to_responder, right.a);
        between.until_damage = pick(5); // REQUEST, TRY, SHARE, PROOF or APPROVED.
        CHECK(pairing_request(&between.requester, &(PairingLink){left.a, LAPTOP, DESKTOP}, &RULES,
                              0));
        pairing_respond(&between.responder, &(PairingLink){.socket = right.b, .self = DESKTOP}, 0);
        if (pair_damaged(&between)) {
            // For example only the name of the responder changed. The key is still safe.
            approved++;
            CHECK(memcmp(&between.requester.key, &between.responder.key, sizeof(CpaceKey)) == 0);
        }
        pairing_close(&between.requester);
        pairing_close(&between.responder);
        channel_close(&between.to_requester);
        channel_close(&between.to_responder);
    }
    CHECK(approved < PAIRING_ROUNDS / 2);
}

// What a connected device can reach.
typedef struct {
    FileRequests files;
    StreamRequests streams;
    StreamView view;
    size_t files_approved;
    size_t streams_approved;
    size_t frames;
} Target;

// Starts again like after a new connection. Our user also wants to send files and a screen.
static void reset(Target *target)
{
    file_requests_clear(&target->files);
    stream_requests_clear(&target->streams);
    memcpy(target->files.folder.text, ".", sizeof ".");
    FileBatch batch = {0};
    CHECK(file_batch_add(&batch, &(FileEntry){.name = "ours.txt", .size = 5}));
    CHECK(file_request_start(&target->files.sending, &batch, &RULES));
    CHECK(code_create(&target->files.sending.code, &RULES, 0));
    target->files.sending.state = FILE_REQUEST_SHOWING_CODE;
    CHECK(stream_request_start(&target->streams.sending, &RULES, 0));
}

// Makes a message that is right for its kind, but does not care whether it is the moment for it.
static ChannelMessage make_message(void)
{
    static const size_t sizes[] = {
        [MESSAGE_FILE_ENTRY] = sizeof(uint64_t) + 5,
        [MESSAGE_FILE_ASK] = 3,
        [MESSAGE_FILE_REFUSED] = 1,
        [MESSAGE_FILE_DATA] = 2,
        [MESSAGE_FILE_END] = FILE_CHECKSUM_SIZE,
        [MESSAGE_FILE_TRY] = 1 + CODE_LENGTH + FILE_BATCH_DIGEST_SIZE,
        [MESSAGE_FILE_REJECT] = 1,
        [MESSAGE_FILE_SAVED] = 4,
        [MESSAGE_STREAM_ASK] = 3,
        [MESSAGE_STREAM_REFUSED] = 1,
        [MESSAGE_VIDEO_START] = 5,
        [MESSAGE_VIDEO_DATA] = 8,
        [MESSAGE_STREAM_TRY] = 1 + CODE_LENGTH,
        [MESSAGE_STREAM_REJECT] = 1,
        [MESSAGE_VIDEO_SEEN] = 1,
    };
    size_t kinds = sizeof sizes / sizeof sizes[0] - CONNECTION_FIRST_KIND;
    ChannelMessage message = {.kind = (unsigned char)(CONNECTION_FIRST_KIND + pick(kinds))};
    message.size = sizes[message.kind];
    for (size_t i = 0; i < message.size; i++) {
        // Small numbers, so that sizes are small and times are not over.
        message.data[i] = i + 1 == message.size ? (unsigned char)pick(4) : 0;
    }
    if (message.kind == MESSAGE_FILE_ENTRY) {
        message.data[sizeof(uint64_t) - 1] = (unsigned char)pick(10);
        memcpy(message.data + sizeof(uint64_t), "a.txt", 5);
    } else if (message.kind == MESSAGE_VIDEO_START) {
        message.data[3] = one_in(2) ? 8 : 16; // One or two times MESSAGE_VIDEO_DATA.
        message.data[4] = 1;
    }
    return message;
}

// Gives a message to the part of the app that it is for. False if it breaks the rules.
static bool give(Target *target, const ChannelMessage *message)
{
    if (!stream_requests_is_message(message)) {
        return file_requests_receive(&target->files, message, 0);
    }
    VideoFrame frame;
    VideoReceiveResult result = stream_requests_receive(&target->streams, message, 0, &frame);
    if (result == VIDEO_RECEIVE_FRAME) {
        VideoPicture picture;
        target->frames++;
        stream_view_decode(&target->view, &frame, &picture);
    }
    return result != VIDEO_RECEIVE_INVALID;
}

// Nothing may be approved unless our user typed a code just before, or theirs typed ours.
static void check_approvals(Target *target, FileRequestState files, StreamRequestState stream)
{
    if (target->files.receiving.state == FILE_REQUEST_APPROVED && files != FILE_REQUEST_APPROVED) {
        CHECK(files == FILE_REQUEST_CHECKING);
        target->files_approved++;
    }
    if (target->streams.receiving.state == STREAM_REQUEST_APPROVED &&
        stream != STREAM_REQUEST_APPROVED) {
        CHECK(stream == STREAM_REQUEST_CHECKING);
        target->streams_approved++;
    }
    CHECK(target->files.sending.state != FILE_REQUEST_APPROVED);
    CHECK(target->streams.sending.state != STREAM_REQUEST_APPROVED);
    const FileRequest *receiving = &target->files.receiving;
    CHECK(receiving->transfer.moved <= file_batch_total(&receiving->batch));
}

static void test_messages(void)
{
    static Target target;
    reset(&target);
    for (int round = 0; round < MESSAGE_ROUNDS; round++) {
        ChannelMessage message = make_message();
        if (one_in(20)) {
            damage(message.data, &message.size, CONNECTION_DATA_SIZE);
        }
        FileBatchDigest seen = file_batch_digest(&target.files.receiving.batch);
        file_request_try_code(&target.files.receiving, "123456", &seen);
        stream_request_try_code(&target.streams.receiving, "123456");
        FileRequestState files = target.files.receiving.state;
        StreamRequestState stream = target.streams.receiving.state;
        bool valid = give(&target, &message);
        check_approvals(&target, files, stream);
        // The app would end the connection. Going on sometimes finds what an ending would hide.
        if (!valid && one_in(4)) {
            reset(&target);
        }
    }
    file_requests_clear(&target.files);
    stream_requests_clear(&target.streams);
    stream_view_clear(&target.view);
    // The messages must get far enough to test everything.
    CHECK(target.files_approved > 0 && target.streams_approved > 0 && target.frames > 0);
    FILE *part = path_open(PART_FILE, "rb");
    CHECK(part == NULL);
}

int main(void)
{
    CHECK(net_start());
    path_remove(PART_FILE);
    test_datagrams();
    test_links();
    test_pairing();
    test_messages();
    net_stop();
    return 0;
}
