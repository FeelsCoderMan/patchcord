// Asks for the approval of one file batch, with a new code, and then moves its files.
// The device that wants to send files is the requester and shows the code.
#pragma once

#include "code.h"
#include "connection.h"
#include "file_batch.h"
#include "file_transfer.h"
#include "platform/path.h"

typedef enum {
    FILE_REQUEST_NONE,
    FILE_REQUEST_LISTING,      // The list is on its way.
    FILE_REQUEST_SHOWING_CODE, // Requester: the other user must type the code.
    FILE_REQUEST_ASKING,       // Responder: our user must type the code or reject.
    FILE_REQUEST_CHECKING,     // Responder: the typed code is being checked.
    FILE_REQUEST_APPROVED,     // The files are on their way.

    // It is over, and why.
    FILE_REQUEST_DONE,   // transfer.failed tells how many files are missing.
    FILE_REQUEST_FAILED, // Files cannot be saved on the receiving device.
    FILE_REQUEST_REJECTED,
    FILE_REQUEST_STOPPED, // The responder ended it after typing the right code.
    FILE_REQUEST_CANCELLED,
    FILE_REQUEST_EXPIRED,
    FILE_REQUEST_NO_TRIES,
} FileRequestState;

// One direction. Start with everything set to 0.
typedef struct {
    FileRequestState state;
    FileBatch batch;
    Code code;       // Requester: the code to show. Responder: only the time.
    bool wrong_code; // Responder: the last code was wrong. The user may try again.
    FileTransfer transfer;
    Path folder;          // Responder: where the files are saved.
    unsigned char number; // Differs from the request before. Late answers are told apart by it.

    // The rest is only for file_request.c.
    bool is_requester;
    CodeRules rules;
    size_t listed; // Requester: how many files the other device already knows.
    ChannelMessage waiting;
    bool has_waiting; // The message in waiting must still be sent.
    bool all_sent;    // Requester: only the answer of the other device is missing.
} FileRequest;

// Both directions of one connection. They do not depend on each other.
typedef struct {
    FileRequest sending;
    FileRequest receiving;
} FileRequests;

// Requester: asks to send these files. Takes over the list and leaves it empty.
// False, and nothing changes, if the list is empty or another request goes on.
bool file_request_start(FileRequest *request, FileBatch *batch, const CodeRules *rules);

// Responder: tries the digits that the user typed for the list that the user saw. False if they
// are not six digits, this is not the moment, or another list has arrived since. The files are
// saved in the folder.
bool file_request_try_code(FileRequest *request, const char *digits, const FileBatchDigest *seen,
                           const Path *folder);

// Requester: cancels. Responder: rejects. Also stops files that are on their way.
// Does nothing if there is nothing to end.
void file_request_end(FileRequest *request);

// Handles a message about files. False if it breaks the rules, so close the connection.
bool file_requests_receive(FileRequests *requests, const ChannelMessage *message, int64_t now_ms);

// Sends what is waiting and checks the time. Call it often.
void file_request_update(FileRequest *request, Connection *connection, int64_t now_ms);

// Tells whether files are ready to be sent as soon as there is room in line.
bool file_request_wants_to_send(const FileRequest *request);

// Frees the lists, deletes a file that is not complete and wipes the codes, when the connection is
// over.
void file_requests_clear(FileRequests *requests);
