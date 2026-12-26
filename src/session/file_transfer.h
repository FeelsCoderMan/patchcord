// Moves the files of an approved batch over the connection, one after the other.
#pragma once

#include "connection.h"
#include "file_store.h"

// Which files failed, by their places in the list. Only the first ones, because there may be very
// many, and only those that failed on this device.
#define FAILED_FILES_MAX 16

typedef struct {
    size_t places[FAILED_FILES_MAX];
    size_t count;
} FailedFiles;

// One direction. Start with everything set to 0, and use it only for sending or only for receiving.
typedef struct {
    FileReader reader; // Only for sending.
    FileSaver saver;   // Only for receiving.
    size_t index;  // The file that is on its way. All are done when it reaches the end of the list.
    size_t failed; // Files that could not be read, or that arrived wrong.
    FailedFiles failed_files;
    uint64_t moved;   // Bytes so far. A skipped file counts as a whole, so this reaches the total.
    uint64_t skipped; // The part of them that did not really move.
    ChannelMessage message; // Sending: what is ready, but did not fit in line yet.
    bool has_message;
    bool open; // The file is open.
} FileTransfer;

typedef enum {
    FILE_TRANSFER_RUNNING,
    FILE_TRANSFER_DONE,
    FILE_TRANSFER_FAILED,  // Files cannot be saved here, for example because the disk is full.
    FILE_TRANSFER_INVALID, // The other device does not follow the rules.
} FileTransferResult;

// Tells whether a message is for file_transfer_receive.
bool file_transfer_is_message(const ChannelMessage *message);

// Sends as much as fits in line now. True once everything was sent.
bool file_transfer_send(FileTransfer *transfer, const FileBatch *batch, Connection *connection);

// Handles one message, and saves files in the folder.
FileTransferResult file_transfer_receive(FileTransfer *transfer, const FileBatch *batch,
                                         const char *folder, const ChannelMessage *message);

// Ends it, deletes a file that is not complete, and sets everything to 0.
void file_transfer_stop(FileTransfer *transfer);
