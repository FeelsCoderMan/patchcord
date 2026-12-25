// The list of files, with names and sizes, that one code approves.
#pragma once

#include "transport/channel.h"

// The longest file name in bytes, with the zero at the end.
#define FILE_NAME_SIZE 256
// Keeps another device from filling our memory with an endless list.
#define FILE_BATCH_MAX 100000

#define FILE_BATCH_DIGEST_SIZE 32

typedef struct {
    char name[FILE_NAME_SIZE]; // Without folders.
    uint64_t size;
    const char *path; // Where a file to send is. NULL for a file of the other device.
} FileEntry;

// Start with everything set to 0.
typedef struct {
    FileEntry *files;
    size_t count;
    size_t capacity;
} FileBatch;

// Stands for the whole list. It differs if any name, size or place in the list differs.
typedef struct {
    unsigned char bytes[FILE_BATCH_DIGEST_SIZE];
} FileBatchDigest;

// Makes a name that is safe on both systems: "a:b?.txt" gives "a_b_.txt".
// False if it is empty or too long.
bool file_name_clean(char out[FILE_NAME_SIZE], const char *name);

// Adds a file to the end, with its own copy of the path. False if its name is not clean, the list
// is full or memory is out.
bool file_batch_add(FileBatch *batch, const FileEntry *file);

// Copies the whole list to an empty one. False if there is no memory.
bool file_batch_copy(FileBatch *out, const FileBatch *batch);

// Adds up all sizes. Stops at the largest number instead of starting again at 0.
uint64_t file_batch_total(const FileBatch *batch);

// Frees the list and makes it empty.
void file_batch_clear(FileBatch *batch);

FileBatchDigest file_batch_digest(const FileBatch *batch);

// Writes one file of the list as the data of a message, and reads it again. The kind is not set.
// Reading gives false if the message is not valid or the name is not clean.
void file_entry_write(ChannelMessage *out, const FileEntry *file);
bool file_entry_read(FileEntry *out, const ChannelMessage *message);
