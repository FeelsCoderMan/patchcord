#include "platform/clock.h"
#include "session/connector.h"
#include "tcp_pair.h"

#include <string.h>

static const CodeRules RULES = {.ttl_seconds = 60, .max_attempts = 2};

static const Device LAPTOP = {.id = 1, .name = "laptop"};
static const Device DESKTOP = {.id = 2, .name = "desktop"};

typedef struct {
    Connector laptop;
    Connector desktop;
} Pair;

static void open_side(Connector *out, Device self)
{
    NetSocket listener;
    CHECK(net_tcp_listen(0, &listener));
    CHECK(net_local_address(listener, &self.address));
    self.address.ip = NET_IP_LOOPBACK; // Where the other side finds it.
    connector_open(out, listener, &self, &RULES);
}

static Pair *start_pair(void)
{
    static Pair pair;
    open_side(&pair.laptop, LAPTOP);
    open_side(&pair.desktop, DESKTOP);
    return &pair;
}

static void stop_pair(Pair *pair)
{
    connector_close(&pair->laptop);
    connector_close(&pair->desktop);
}

// Lets both sides work until they have these states.
static void run_until(Pair *pair, ConnectorState laptop, ConnectorState desktop)
{
    int64_t end = clock_now_ms() + 10000;
    while (pair->laptop.status.state != laptop || pair->desktop.status.state != desktop) {
        CHECK(clock_now_ms() < end);
        connector_update(&pair->laptop, 1);
        connector_update(&pair->desktop, 1);
    }
}

// The laptop asks the desktop. Returns the code that the laptop shows.
static Code ask(Pair *pair)
{
    connector_request(&pair->laptop, &pair->desktop.self);
    CHECK(pair->laptop.changed);
    run_until(pair, CONNECTOR_SHOWING_CODE, CONNECTOR_ASKING);
    const ConnectorStatus *asked = &pair->desktop.status;
    CHECK(pair->laptop.status.other.id == DESKTOP.id && asked->other.id == LAPTOP.id);
    CHECK(strcmp(asked->other.name, LAPTOP.name) == 0);
    CHECK(asked->other.address.ip == NET_IP_LOOPBACK);
    CHECK(!asked->wrong_code && asked->code.digits[0] == '\0');
    CHECK(asked->code.expires_ms >= pair->laptop.status.code.expires_ms);
    return pair->laptop.status.code;
}

static void type_wrong_code(Pair *pair, Code code)
{
    code.digits[0] = code.digits[0] == '9' ? '0' : (char)(code.digits[0] + 1);
    connector_try_code(&pair->desktop, code.digits);
    CHECK(pair->desktop.status.state == CONNECTOR_CHECKING);
}

static void connect_pair(Pair *pair)
{
    Code code = ask(pair);
    connector_try_code(&pair->desktop, code.digits);
    run_until(pair, CONNECTOR_CONNECTED, CONNECTOR_CONNECTED);
    CHECK(pair->laptop.status.code.digits[0] == '\0');
}

// Lets time pass for the desktop, until the laptop may ask again.
static void end_pause(Pair *pair)
{
    pair->desktop.paused[0].until_ms = clock_now_ms();
}

static void test_codes(void)
{
    Pair *pair = start_pair();
    Code code = ask(pair);
    connector_try_code(&pair->desktop, "12345");
    CHECK(pair->desktop.status.state == CONNECTOR_ASKING);
    type_wrong_code(pair, code);
    run_until(pair, CONNECTOR_SHOWING_CODE, CONNECTOR_ASKING);
    CHECK(pair->desktop.status.wrong_code);
    type_wrong_code(pair, code);
    run_until(pair, CONNECTOR_NO_TRIES, CONNECTOR_NO_TRIES);

    // The next request starts fresh.
    end_pause(pair);
    connect_pair(pair);
    CHECK(pair->desktop.paused[0].until_ms <= clock_now_ms()); // It may come back at once.
    connector_end(&pair->desktop);
    run_until(pair, CONNECTOR_ENDED, CONNECTOR_ENDED);
    stop_pair(pair);
}

// The user typed the address of the desktop. Its name comes with the connection.
static void test_typed_address(void)
{
    Pair *pair = start_pair();
    connector_request(&pair->laptop, &(Device){.address = pair->desktop.self.address});
    run_until(pair, CONNECTOR_SHOWING_CODE, CONNECTOR_ASKING);
    connector_try_code(&pair->desktop, pair->laptop.status.code.digits);
    run_until(pair, CONNECTOR_CONNECTED, CONNECTOR_CONNECTED);
    const Device *other = &pair->laptop.status.other;
    CHECK(other->id == DESKTOP.id && strcmp(other->name, DESKTOP.name) == 0);
    CHECK(other->address.port == pair->desktop.self.address.port);
    CHECK(pair->desktop.status.other.id == LAPTOP.id);
    stop_pair(pair);
}

static void test_reject_and_cancel(void)
{
    Pair *pair = start_pair();
    ask(pair);
    connector_end(&pair->desktop);
    run_until(pair, CONNECTOR_REJECTED, CONNECTOR_IDLE);

    // It cannot ask again right away, and our user does not hear of it.
    pair->desktop.changed = false;
    connector_request(&pair->laptop, &pair->desktop.self);
    run_until(pair, CONNECTOR_FAILED, CONNECTOR_IDLE);
    CHECK(!pair->desktop.changed);
    end_pause(pair);
    ask(pair);
    connector_end(&pair->laptop);
    run_until(pair, CONNECTOR_IDLE, CONNECTOR_FAILED);

    // Without a rejection, it also has to wait, but not as long.
    int64_t left_ms = pair->desktop.paused[0].until_ms - clock_now_ms();
    CHECK(left_ms > 0 && left_ms <= CONNECTOR_ASK_EVERY_MS);
    pair->desktop.changed = false;
    connector_request(&pair->laptop, &pair->desktop.self);
    run_until(pair, CONNECTOR_FAILED, CONNECTOR_FAILED);
    CHECK(!pair->desktop.changed);
    end_pause(pair);

    // The app closes while connected. After that, nobody listens there any more.
    connect_pair(pair);
    Device laptop = pair->laptop.self;
    connector_close(&pair->laptop);
    while (pair->desktop.status.state == CONNECTOR_CONNECTED) {
        connector_update(&pair->desktop, 1);
    }
    CHECK(pair->desktop.status.state == CONNECTOR_ENDED);
    connector_request(&pair->desktop, &laptop);
    while (pair->desktop.status.state == CONNECTOR_REACHING) {
        connector_update(&pair->desktop, 1);
    }
    CHECK(pair->desktop.status.state == CONNECTOR_UNREACHABLE);
    connector_close(&pair->desktop);
}

// Waits for the next picture on the desktop, and tells how bright its first pixel row is.
static long wait_picture(Pair *pair, StreamQuality quality)
{
    int64_t end = clock_now_ms() + 10000;
    pair->desktop.picture_arrived = false;
    while (!pair->desktop.picture_arrived) {
        CHECK(clock_now_ms() < end);
        connector_update(&pair->laptop, 1);
        connector_update(&pair->desktop, 1);
    }
    const VideoPicture *picture = &pair->desktop.picture;
    VideoFormat format = stream_quality_format(quality);
    CHECK(picture->width == format.width && picture->height == format.height);
    long sum = 0;
    for (int x = 0; x < picture->width; x++) {
        sum += (long)picture->planes[0][x] * x;
    }
    return sum;
}

// Lets both sides work until the pictures have this height.
static void skip_pictures(Pair *pair, int height)
{
    int64_t end = clock_now_ms() + 10000;
    while (pair->desktop.picture.height != height) {
        CHECK(clock_now_ms() < end);
        connector_update(&pair->laptop, 1);
        connector_update(&pair->desktop, 1);
    }
}

static void test_stream(void)
{
    Pair *pair = start_pair();
    connector_share(&pair->laptop, &(ScreenSource){0}); // Without a connection, nothing happens.
    CHECK(pair->laptop.streams.sending.state == STREAM_REQUEST_NONE);
    connect_pair(pair);
    connector_share(&pair->laptop, &(ScreenSource){0});
    while (pair->desktop.status.viewing.state != STREAM_REQUEST_ASKING) {
        connector_update(&pair->laptop, 1);
        connector_update(&pair->desktop, 1);
    }
    CHECK(pair->desktop.status.viewing.code.digits[0] == '\0');
    connector_try_stream_code(&pair->desktop, pair->laptop.status.sharing.code.digits);
    long first = wait_picture(pair, STREAM_QUALITY_DEFAULT);
    CHECK(pair->desktop.status.viewing.state == STREAM_REQUEST_APPROVED);
    CHECK(pair->laptop.status.sharing.code.digits[0] == '\0');
    wait_picture(pair, STREAM_QUALITY_DEFAULT);
    CHECK(wait_picture(pair, STREAM_QUALITY_DEFAULT) != first); // It moves.

    // A new quality needs no new code. Pictures of the old one may still be on their way.
    for (int i = 0; i < STREAM_QUALITY_COUNT; i++) {
        connector_set_quality(&pair->laptop, (StreamQuality)i);
        skip_pictures(pair, stream_quality_format((StreamQuality)i).height);
        wait_picture(pair, (StreamQuality)i);
        CHECK(pair->laptop.status.sharing.state == STREAM_REQUEST_APPROVED);
    }

    connector_end_viewing(&pair->desktop);
    while (pair->laptop.status.sharing.state != STREAM_REQUEST_STOPPED) {
        connector_update(&pair->laptop, 1);
        connector_update(&pair->desktop, 1);
    }
    CHECK(!pair->desktop.picture_arrived);
    CHECK(pair->laptop.status.state == CONNECTOR_CONNECTED);
    stop_pair(pair);
}

static NetSocket connect_to(const Connector *connector)
{
    NetSocket socket;
    CHECK(net_tcp_connect(connector->self.address, &socket));
    wait_ready(socket, true);
    return socket;
}

static void test_other_devices(void)
{
    // One that connects and says nothing is not shown, and does not keep others out.
    Pair *pair = start_pair();
    NetSocket silent = connect_to(&pair->desktop);
    connector_update(&pair->desktop, 1000);
    CHECK(!pair->desktop.changed);
    connect_pair(pair);

    // A connected device turns others away, and its connection stays.
    NetSocket late = connect_to(&pair->desktop);
    connector_update(&pair->desktop, 1000);
    wait_ready(late, false);
    unsigned char byte;
    CHECK(net_tcp_receive(late, &(NetInput){&byte, 1, 0}) == NET_CLOSED);
    CHECK(pair->desktop.status.state == CONNECTOR_CONNECTED);
    net_close(silent);
    net_close(late);
    stop_pair(pair);
}

int main(void)
{
    CHECK(net_start());
    test_codes();
    test_typed_address();
    test_reject_and_cancel();
    test_other_devices();
    test_stream();
    net_stop();
    return 0;
}
