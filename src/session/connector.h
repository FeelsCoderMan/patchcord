// Requests, accepts and keeps a connection with another device, one at a time.
#pragma once

#include "connection.h"
#include "file_request.h"
#include "keep_alive.h"
#include "stream.h"
#include "stream_request.h"

// After our user rejects a device, it cannot ask again for this long.
#define CONNECTOR_PAUSE_MS     30000
// How often a device may ask at most, so that it cannot take over the window.
#define CONNECTOR_ASK_EVERY_MS 10000
#define CONNECTOR_PAUSED_MAX   8

// A device that must wait, by its address, because it can change its name and id.
typedef struct {
    uint32_t ip;
    int64_t until_ms;
} PausedDevice;

typedef enum {
    CONNECTOR_IDLE,
    CONNECTOR_REACHING,     // Requester: opening the link to the other device.
    CONNECTOR_SHOWING_CODE, // Requester: the other user must type the code.
    CONNECTOR_ASKING,       // Responder: our user must type the code or reject.
    CONNECTOR_CHECKING,     // Responder: the typed code is being checked.
    CONNECTOR_CONNECTED,

    // It is over, and why. The next request can start.
    CONNECTOR_UNREACHABLE,
    CONNECTOR_REJECTED,
    CONNECTOR_EXPIRED,
    CONNECTOR_NO_TRIES,
    CONNECTOR_FAILED,
    CONNECTOR_ENDED,
    CONNECTOR_LOST,
} ConnectorState;

// What the UI shows about files in one direction.
typedef struct {
    FileRequestState state;
    unsigned char number; // Differs from the request before.
    Code code;            // The digits only in FILE_REQUEST_SHOWING_CODE.
    bool wrong_code;
    size_t count;
    uint64_t total_size;
    uint64_t moved;   // How many bytes of it are done in FILE_REQUEST_APPROVED.
    uint64_t skipped; // The part of them that did not really move.
    size_t done;      // How many files are done, also those that failed.
    size_t failed;    // How many files are missing in FILE_REQUEST_DONE.
    FailedFiles failed_files;
} FileStatus;

// What the UI shows about the stream in one direction.
typedef struct {
    StreamRequestState state;
    Code code; // The digits only in STREAM_REQUEST_SHOWING_CODE.
    bool wrong_code;
} StreamStatus;

// Everything the UI needs to show.
typedef struct {
    ConnectorState state;
    Device other;
    Code code; // The digits only in CONNECTOR_SHOWING_CODE, the time also in CONNECTOR_ASKING.
    bool wrong_code;    // Only in CONNECTOR_ASKING: the last code was wrong.
    FileStatus sending; // These four only in CONNECTOR_CONNECTED.
    FileStatus receiving;
    StreamStatus sharing; // Our screen, on the other device.
    StreamStatus viewing;
} ConnectorStatus;

typedef struct {
    FileRequests files;
    StreamRequests streams;
    ConnectorStatus status;
    VideoPicture picture;  // The newest one of the stream that we view, until the next update.
    bool changed;          // The status changed. Whoever reads the status sets this back to false.
    bool list_arrived;     // The user can now see files.receiving.batch. Set it back to false too.
    bool picture_arrived;  // There is a new picture. Set it back to false too.
    KeepAlive *keep_alive; // May be NULL. Set it after connector_open. The caller stops it.

    // The rest is only for connector.c.
    NetSocket listener;
    Device self;
    CodeRules rules;
    NetSocket reaching; // Only in CONNECTOR_REACHING.
    int64_t reach_by_ms;
    int64_t next_progress_ms; // When to tell again how many bytes are done.
    NetAddress from;          // Where the last request came from.
    PausedDevice paused[CONNECTOR_PAUSED_MAX];
    size_t next_paused;    // The place that is used next, the oldest one.
    StreamQuality quality; // Of our screen, also for the next streams.
    StreamSource source;
    StreamView view;
    Pairing pairing;
    Connection connection;
} Connector;

// Accepts requests on a listening socket from now on. connector_close also closes the socket.
void connector_open(Connector *out, NetSocket listener, const Device *self, const CodeRules *rules);

// Ends whatever goes on and tells the other device.
void connector_close(Connector *connector);

// Asks a device for a connection. Does nothing while something else goes on.
// If only the address is known, the id is 0 and the name is empty.
void connector_request(Connector *connector, const Device *to);

// Tries the digits that our user typed.
void connector_try_code(Connector *connector, const char *digits);

// Rejects a request, cancels our own, or ends the connection.
void connector_end(Connector *connector);

// Asks to send files over the connection. Takes over the list and leaves it empty.
// False, and nothing changes, if this is not possible now.
bool connector_send_files(Connector *connector, FileBatch *batch);

// Tries the digits that our user typed to receive the files of the list that the user saw.
// They are saved in the folder.
void connector_try_file_code(Connector *connector, const char *digits, const FileBatchDigest *seen,
                             const Path *folder);

// Cancels our request to send files, or rejects the one of the other device.
void connector_end_sending(Connector *connector);
void connector_end_receiving(Connector *connector);

// Shares our screen in this quality from now on, also a stream that is already running.
void connector_set_quality(Connector *connector, StreamQuality quality);

// Asks to share our screen. Takes over the source, which stays empty. Does nothing while the other
// device shares or asks to.
void connector_share(Connector *connector, ScreenSource *screen);

// Tries the digits that our user typed to view the stream of the other device.
void connector_try_stream_code(Connector *connector, const char *digits);

// Ends the stream or the request for it. The first is for our screen.
void connector_end_sharing(Connector *connector);
void connector_end_viewing(Connector *connector);

// Waits up to timeout_ms for something to arrive, then moves everything forward. Call it often.
void connector_update(Connector *connector, int timeout_ms);
