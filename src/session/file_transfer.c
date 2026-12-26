#include "file_transfer.h"

#include "keep_alive.h"
#include "message_kind.h"

#include <string.h>

// The most messages to send at once, so that receiving and the user do not have to wait.
#define SEND_MAX 256

bool file_transfer_is_message(const ChannelMessage *message)
{
    return message->kind == MESSAGE_FILE_DATA || message->kind == MESSAGE_FILE_END ||
           message->kind == MESSAGE_FILE_SKIPPED;
}

// Closes the file and goes on with the next one.
static void go_on(FileTransfer *transfer, bool failed)
{
    FailedFiles *files = &transfer->failed_files;
    if (failed) {
        transfer->failed++;
        if (files->count < FAILED_FILES_MAX) {
            files->places[files->count++] = transfer->index;
        }
    }
    transfer->open = false;
    transfer->index++;
}

// Counts bytes that will not come.
static void skip_bytes(FileTransfer *transfer, uint64_t size)
{
    transfer->moved += size;
    transfer->skipped += size;
}

// Tells the other device that the file cannot be read, and goes on.
static void skip(FileTransfer *transfer, const FileEntry *file)
{
    skip_bytes(transfer, transfer->open ? transfer->reader.left : file->size);
    if (transfer->open) {
        file_reader_close(&transfer->reader);
    }
    transfer->message = (ChannelMessage){.kind = MESSAGE_FILE_SKIPPED};
    go_on(transfer, true);
}

// Makes the next message: data, the checksum at the end of a file, or that it is skipped.
static void make_message(FileTransfer *transfer, const FileBatch *batch)
{
    const FileEntry *file = &batch->files[transfer->index];
    ChannelMessage *message = &transfer->message;
    transfer->has_message = true;
    if (!transfer->open) {
        transfer->open = file->path != NULL &&
                         file_reader_open(&transfer->reader, file->path, file->size);
        if (!transfer->open) {
            skip(transfer, file);
            return;
        }
    }
    uint64_t left = transfer->reader.left;
    if (left == 0) {
        FileChecksum checksum = file_reader_close(&transfer->reader);
        *message = (ChannelMessage){.kind = MESSAGE_FILE_END, .size = sizeof checksum.bytes};
        memcpy(message->data, checksum.bytes, sizeof checksum.bytes);
        go_on(transfer, false);
        return;
    }
    message->kind = MESSAGE_FILE_DATA;
    message->size = left < CONNECTION_DATA_SIZE ? (size_t)left : CONNECTION_DATA_SIZE;
    if (!file_reader_read(&transfer->reader, message->data, message->size)) {
        skip(transfer, file);
        return;
    }
    transfer->moved += message->size;
}

static bool is_all_sent(const FileTransfer *transfer, const FileBatch *batch)
{
    return !transfer->has_message && transfer->index == batch->count;
}

bool file_transfer_send(FileTransfer *transfer, const FileBatch *batch, Connection *connection)
{
    for (int i = 0; i < SEND_MAX && !is_all_sent(transfer, batch); i++) {
        if (!transfer->has_message) {
            keep_alive_begin(connection);
            make_message(transfer, batch);
            keep_alive_end(connection);
        }
        if (connection_send(connection, &transfer->message) != NET_OK) {
            return false;
        }
        transfer->has_message = false;
    }
    return is_all_sent(transfer, batch);
}

// Opens the file that arrives now, if that did not happen yet.
static bool open_saver(FileTransfer *transfer, const FileBatch *batch, const char *folder)
{
    if (!transfer->open) {
        transfer->open = file_saver_open(&transfer->saver, folder, &batch->files[transfer->index]);
    }
    return transfer->open;
}

static FileTransferResult receive_data(FileTransfer *transfer, const ChannelMessage *message)
{
    if (message->size == 0 || message->size > transfer->saver.left) {
        return FILE_TRANSFER_INVALID;
    }
    transfer->moved += message->size;
    bool saved = file_saver_write(&transfer->saver, message->data, message->size);
    return saved ? FILE_TRANSFER_RUNNING : FILE_TRANSFER_FAILED;
}

FileTransferResult file_transfer_receive(FileTransfer *transfer, const FileBatch *batch,
                                         const char *folder, const ChannelMessage *message)
{
    if (transfer->index == batch->count) {
        return FILE_TRANSFER_INVALID;
    }
    if (message->kind == MESSAGE_FILE_SKIPPED) {
        uint64_t size = batch->files[transfer->index].size;
        skip_bytes(transfer, transfer->open ? transfer->saver.left : size);
        if (transfer->open) {
            file_saver_cancel(&transfer->saver);
        }
        go_on(transfer, true);
    } else {
        if (!open_saver(transfer, batch, folder)) {
            return FILE_TRANSFER_FAILED;
        }
        if (message->kind == MESSAGE_FILE_DATA) {
            return receive_data(transfer, message);
        }
        FileChecksum checksum;
        if (message->size != sizeof checksum.bytes) {
            return FILE_TRANSFER_INVALID;
        }
        memcpy(checksum.bytes, message->data, sizeof checksum.bytes);
        Path saved;
        go_on(transfer, !file_saver_finish(&transfer->saver, &checksum, &saved));
    }
    return transfer->index == batch->count ? FILE_TRANSFER_DONE : FILE_TRANSFER_RUNNING;
}

void file_transfer_stop(FileTransfer *transfer)
{
    if (transfer->open && transfer->reader.file != NULL) {
        file_reader_close(&transfer->reader);
    }
    if (transfer->open) {
        file_saver_cancel(&transfer->saver);
    }
    memset(transfer, 0, sizeof *transfer);
}
