#include "connector.h"

#include "platform/clock.h"

#include <string.h>

#define REACH_TIMEOUT_MS  5000
// Often enough for a smooth bar.
#define PROGRESS_EVERY_MS 100
// The most messages to take at once, so that no device can keep us from other work.
#define MESSAGES_MAX      64

static void set_state(Connector *connector, ConnectorState state)
{
    connector->status.state = state;
    connector->changed = true;
}

static bool is_busy(const Connector *connector)
{
    ConnectorState state = connector->status.state;
    return state >= CONNECTOR_REACHING && state <= CONNECTOR_CONNECTED;
}

void connector_request(Connector *connector, const Device *to)
{
    if (is_busy(connector)) {
        return;
    }
    // Someone may have connected without asking for anything yet. Our user goes first.
    pairing_close(&connector->pairing);
    connector->status = (ConnectorStatus){.other = *to};
    connector->reach_by_ms = clock_now_ms() + REACH_TIMEOUT_MS;
    bool started = net_tcp_connect(to->address, &connector->reaching);
    set_state(connector, started ? CONNECTOR_REACHING : CONNECTOR_UNREACHABLE);
}

void connector_try_code(Connector *connector, const char *digits)
{
    if (connector->status.state == CONNECTOR_ASKING &&
        pairing_try_code(&connector->pairing, digits, clock_now_ms())) {
        connector->status.wrong_code = false;
        set_state(connector, CONNECTOR_CHECKING);
    }
}

// Makes the device that asked last wait before it can ask again. 0 ends its pause.
static void pause_device(Connector *connector, int64_t pause_ms)
{
    int64_t until_ms = clock_now_ms() + pause_ms;
    for (size_t i = 0; i < CONNECTOR_PAUSED_MAX; i++) {
        if (connector->paused[i].ip == connector->from.ip) {
            connector->paused[i].until_ms = until_ms;
            return;
        }
    }
    connector->paused[connector->next_paused] = (PausedDevice){connector->from.ip, until_ms};
    connector->next_paused = (connector->next_paused + 1) % CONNECTOR_PAUSED_MAX;
}

static bool is_paused(const Connector *connector, uint32_t ip)
{
    for (size_t i = 0; i < CONNECTOR_PAUSED_MAX; i++) {
        const PausedDevice *paused = &connector->paused[i];
        if (paused->ip == ip && clock_now_ms() < paused->until_ms) {
            return true;
        }
    }
    return false;
}

void connector_end(Connector *connector)
{
    switch (connector->status.state) {
    case CONNECTOR_REACHING:
        net_close(connector->reaching);
        break;
    case CONNECTOR_ASKING:
        pairing_reject(&connector->pairing);
        pause_device(connector, CONNECTOR_PAUSE_MS);
        pairing_close(&connector->pairing);
        break;
    case CONNECTOR_SHOWING_CODE:
    case CONNECTOR_CHECKING:
        pairing_close(&connector->pairing);
        break;
    case CONNECTOR_CONNECTED:
        connection_end(&connector->connection); // The state changes when everything was sent.
        return;
    default:
        return;
    }
    connector->status = (ConnectorStatus){0};
    set_state(connector, CONNECTOR_IDLE);
}

// Takes a device that connected to us. Our user hears of it only when its request arrives.
static void accept_device(Connector *connector)
{
    NetSocket socket;
    NetAddress from;
    if (net_tcp_accept(connector->listener, &socket, &from) != NET_OK) {
        return;
    }
    if (is_busy(connector) || is_paused(connector, from.ip)) {
        net_close(socket);
        return;
    }
    // One that connected earlier and still says nothing must not keep others out.
    pairing_close(&connector->pairing);
    connector->from = from;
    PairingLink link = {.socket = socket, .self = connector->self};
    pairing_respond(&connector->pairing, &link, clock_now_ms());
}

// Sends the request once the link is open.
static void update_reaching(Connector *connector)
{
    NetResult result = net_tcp_connect_result(connector->reaching);
    if (result == NET_AGAIN && clock_now_ms() < connector->reach_by_ms) {
        return;
    }
    if (result != NET_OK) {
        net_close(connector->reaching);
        set_state(connector, CONNECTOR_UNREACHABLE);
        return;
    }
    PairingLink link = {connector->reaching, connector->self, connector->status.other};
    if (!pairing_request(&connector->pairing, &link, &connector->rules, clock_now_ms())) {
        pairing_close(&connector->pairing);
        set_state(connector, CONNECTOR_FAILED);
        return;
    }
    connector->status.code = connector->pairing.code;
    set_state(connector, CONNECTOR_SHOWING_CODE);
}

// Tells why a pairing is over.
static ConnectorState reason(PairingState state)
{
    switch (state) {
    case PAIRING_REJECTED:
        return CONNECTOR_REJECTED;
    case PAIRING_EXPIRED:
        return CONNECTOR_EXPIRED;
    case PAIRING_NO_TRIES:
        return CONNECTOR_NO_TRIES;
    default:
        return CONNECTOR_FAILED;
    }
}

// Shows our user who asks, or that the last code was wrong.
static void show_request(Connector *connector)
{
    if (connector->status.state == CONNECTOR_ASKING) {
        return;
    }
    if (!connector->pairing.wrong_code) { // Not when the same request asks again.
        pause_device(connector, CONNECTOR_ASK_EVERY_MS);
    }
    connector->status = (ConnectorStatus){
        .other = connector->pairing.other,
        .code = {.expires_ms = connector->pairing.code.expires_ms},
        .wrong_code = connector->pairing.wrong_code,
    };
    connector->status.other.address = connector->from;
    set_state(connector, CONNECTOR_ASKING);
}

static void update_pairing(Connector *connector)
{
    Pairing *pairing = &connector->pairing;
    pairing_update(pairing, clock_now_ms());
    switch (pairing->state) {
    case PAIRING_WAITING:
    case PAIRING_CHECKING:
        return;
    case PAIRING_ASKING:
        show_request(connector);
        return;
    case PAIRING_APPROVED:
        if (pairing->role == CPACE_RESPONDER) {
            pause_device(connector, 0); // Our user knows it.
        }
        connector->streams.goes_first = pairing->role == CPACE_REQUESTER;
        connection_open(&connector->connection, pairing, clock_now_ms());
        connector->connection.keep_alive = connector->keep_alive;
        connector->status.code = (Code){0};
        // The address stays, because the responder does not learn it from the request.
        const Device *other = &connector->connection.other;
        connector->status.other.id = other->id;
        memcpy(connector->status.other.name, other->name, sizeof other->name);
        set_state(connector, CONNECTOR_CONNECTED);
        return;
    default:
        // Our user never heard of a device that failed before it asked.
        if (is_busy(connector)) {
            connector->status.code = (Code){0};
            set_state(connector, reason(pairing->state));
        }
        pairing_close(pairing);
    }
}

bool connector_send_files(Connector *connector, FileBatch *batch)
{
    return connector->status.state == CONNECTOR_CONNECTED &&
           file_request_start(&connector->files.sending, batch, &connector->rules);
}

void connector_try_file_code(Connector *connector, const char *digits, const FileBatchDigest *seen,
                             const Path *folder)
{
    file_request_try_code(&connector->files.receiving, digits, seen, folder);
}

void connector_end_sending(Connector *connector)
{
    keep_alive_begin(&connector->connection); // It closes files.
    file_request_end(&connector->files.sending);
    keep_alive_end(&connector->connection);
}

void connector_end_receiving(Connector *connector)
{
    keep_alive_begin(&connector->connection);
    file_request_end(&connector->files.receiving);
    keep_alive_end(&connector->connection);
}

void connector_set_quality(Connector *connector, StreamQuality quality)
{
    connector->quality = quality;
}

void connector_share(Connector *connector, ScreenSource *screen)
{
    if (connector->status.state == CONNECTOR_CONNECTED &&
        stream_requests_start(&connector->streams, &connector->rules, clock_now_ms())) {
        stream_source_clear(&connector->source);
        connector->source.screen = *screen;
        *screen = (ScreenSource){0};
    }
    screen_source_close(screen);
}

void connector_try_stream_code(Connector *connector, const char *digits)
{
    stream_request_try_code(&connector->streams.receiving, digits);
}

void connector_end_sharing(Connector *connector)
{
    stream_request_end(&connector->streams.sending);
}

void connector_end_viewing(Connector *connector)
{
    stream_request_end(&connector->streams.receiving);
}

// Streams belong to one connection only.
static void forget_streams(Connector *connector)
{
    stream_requests_clear(&connector->streams);
    stream_source_clear(&connector->source);
    stream_view_clear(&connector->view);
    connector->picture_arrived = false;
    connector->status.sharing = (StreamStatus){0};
    connector->status.viewing = (StreamStatus){0};
}

// Files belong to one connection only.
static void forget_files(Connector *connector)
{
    file_requests_clear(&connector->files);
    connector->list_arrived = false;
    connector->status.sending = (FileStatus){0};
    connector->status.receiving = (FileStatus){0};
}

// Brings one direction of the status up to date. True if something changed. Progress alone
// changes all the time, so it counts only when show_progress is true.
static bool update_file_status(FileStatus *status, const FileRequest *request, bool show_progress)
{
    if (status->state == request->state && status->number == request->number &&
        status->wrong_code == request->wrong_code &&
        (!show_progress ||
         (status->moved == request->transfer.moved && status->done == request->transfer.index))) {
        return false;
    }
    *status = (FileStatus){
        .state = request->state,
        .number = request->number,
        .code = {.expires_ms = request->code.expires_ms},
        .wrong_code = request->wrong_code,
        .count = request->batch.count,
        .total_size = file_batch_total(&request->batch),
        .moved = request->transfer.moved,
        .skipped = request->transfer.skipped,
        .done = request->transfer.index,
        .failed = request->transfer.failed,
        .failed_files = request->transfer.failed_files,
    };
    if (request->state == FILE_REQUEST_SHOWING_CODE) {
        status->code = request->code;
    }
    return true;
}

// Moves both directions forward and tells what changed.
static void update_files(Connector *connector)
{
    FileRequest *sending = &connector->files.sending;
    FileRequest *receiving = &connector->files.receiving;
    file_request_update(sending, &connector->connection, clock_now_ms());
    file_request_update(receiving, &connector->connection, clock_now_ms());
    bool show_progress = clock_now_ms() >= connector->next_progress_ms;
    if (show_progress) {
        connector->next_progress_ms = clock_now_ms() + PROGRESS_EVERY_MS;
    }
    bool changed = update_file_status(&connector->status.sending, sending, show_progress);
    if (update_file_status(&connector->status.receiving, receiving, show_progress)) {
        changed = true;
        // After a wrong code it asks again, but the list is the same.
        connector->list_arrived |= receiving->state == FILE_REQUEST_ASKING &&
                                   !receiving->wrong_code;
    }
    connector->changed |= changed;
}

// Brings one direction of the status up to date. True if something changed.
static bool update_stream_status(StreamStatus *status, const StreamRequest *request)
{
    // The time also differs if a new request came right after the last one.
    if (status->state == request->state && status->wrong_code == request->wrong_code &&
        status->code.expires_ms == request->code.expires_ms) {
        return false;
    }
    *status = (StreamStatus){
        .state = request->state,
        .code = {.expires_ms = request->code.expires_ms},
        .wrong_code = request->wrong_code,
    };
    if (request->state == STREAM_REQUEST_SHOWING_CODE) {
        status->code = request->code;
    }
    return true;
}

// Moves both directions forward and tells what changed.
static void update_streams(Connector *connector)
{
    StreamRequest *sending = &connector->streams.sending;
    StreamRequest *receiving = &connector->streams.receiving;
    if (sending->state == STREAM_REQUEST_APPROVED) {
        connector->source.quality = connector->quality;
        if (!stream_source_update(&connector->source, &sending->sender, clock_now_ms())) {
            stream_request_end(sending);
        }
    } else if (sending->state != STREAM_REQUEST_SHOWING_CODE) {
        stream_source_clear(&connector->source);
    }
    if (receiving->state != STREAM_REQUEST_APPROVED) {
        stream_view_clear(&connector->view);
        connector->picture_arrived = false;
    }
    stream_request_update(sending, &connector->connection, clock_now_ms());
    stream_request_update(receiving, &connector->connection, clock_now_ms());
    connector->changed |= update_stream_status(&connector->status.sharing, sending);
    connector->changed |= update_stream_status(&connector->status.viewing, receiving);
}

// Handles a message about a stream, and decodes a frame that is complete.
static bool receive_stream(Connector *connector, const ChannelMessage *message)
{
    VideoFrame frame;
    VideoReceiveResult result = stream_requests_receive(&connector->streams, message,
                                                        clock_now_ms(), &frame);
    if (result == VIDEO_RECEIVE_FRAME) {
        bool shown = stream_view_decode(&connector->view, &frame, &connector->picture);
        video_receiver_done(&connector->streams.receiving.receiver, shown);
        connector->picture_arrived = shown;
    }
    return result != VIDEO_RECEIVE_INVALID;
}

static bool receive_message(Connector *connector, const ChannelMessage *message)
{
    if (stream_requests_is_message(message)) {
        return receive_stream(connector, message);
    }
    keep_alive_begin(&connector->connection); // It saves files.
    bool valid = file_requests_receive(&connector->files, message, clock_now_ms());
    keep_alive_end(&connector->connection);
    return valid;
}

static void update_connection(Connector *connector)
{
    Connection *connection = &connector->connection;
    ChannelMessage message;
    for (int i = 0; i < MESSAGES_MAX; i++) {
        if (connection_receive(connection, &message, clock_now_ms()) != NET_OK) {
            break;
        }
        if (!receive_message(connector, &message)) {
            connection->state = CONNECTION_LOST; // The other device does not follow the rules.
            break;
        }
    }
    update_streams(connector); // Before files, because late pictures are worse than late files.
    update_files(connector);
    connection_update(connection, clock_now_ms());
    if (connection->state == CONNECTION_ENDED || connection->state == CONNECTION_LOST) {
        bool ended = connection->state == CONNECTION_ENDED;
        connection_close(connection);
        forget_files(connector);
        forget_streams(connector);
        set_state(connector, ended ? CONNECTOR_ENDED : CONNECTOR_LOST);
    }
}

// Tells which socket is in use besides the listener, and what to wait for. False if none is.
static bool socket_in_use(const Connector *connector, NetWaitItem *out)
{
    const Channel *channel = NULL;
    if (connector->status.state == CONNECTOR_REACHING) {
        *out = (NetWaitItem){.socket = connector->reaching, .want_write = true};
        return true;
    }
    if (connector->pairing.state != PAIRING_CLOSED) {
        channel = &connector->pairing.channel;
    } else if (connector->connection.state != CONNECTION_CLOSED) {
        channel = &connector->connection.channel;
    } else {
        return false;
    }
    *out = (NetWaitItem){
        .socket = channel->socket,
        .want_read = true,
        .want_write = channel->outgoing_size > 0 ||
                      (connector->connection.state == CONNECTION_OPEN &&
                       (file_request_wants_to_send(&connector->files.sending) ||
                        stream_request_wants_to_send(&connector->streams.sending))),
    };
    return true;
}

void connector_update(Connector *connector, int timeout_ms)
{
    NetWaitItem items[2] = {{.socket = connector->listener, .want_read = true}};
    size_t count = socket_in_use(connector, &items[1]) ? 2 : 1;
    if (connector->streams.sending.state == STREAM_REQUEST_APPROVED) {
        timeout_ms = stream_source_wait_ms(&connector->source, clock_now_ms(), timeout_ms);
    }
    net_wait(items, count, timeout_ms);
    if (connector->status.state == CONNECTOR_REACHING) {
        update_reaching(connector);
    }
    if (connector->pairing.state != PAIRING_CLOSED) {
        update_pairing(connector);
    }
    if (connector->connection.state != CONNECTION_CLOSED) {
        update_connection(connector);
    }
    if (items[0].can_read) {
        accept_device(connector);
    }
}

void connector_open(Connector *out, NetSocket listener, const Device *self, const CodeRules *rules)
{
    memset(out, 0, sizeof *out);
    out->listener = listener;
    out->self = *self;
    out->rules = *rules;
    out->quality = STREAM_QUALITY_DEFAULT;
}

void connector_close(Connector *connector)
{
    if (connector->status.state != CONNECTOR_CONNECTED) {
        connector_end(connector);
    }
    pairing_close(&connector->pairing);
    connection_close(&connector->connection);
    forget_files(connector);
    forget_streams(connector);
    net_close(connector->listener);
    connector->status = (ConnectorStatus){0};
}
