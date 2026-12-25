// Reads the files to send and saves the ones that arrive, each with a checksum.
#pragma once

#include "file_batch.h"
#include "platform/path.h"

#include <sodium.h>

#define FILE_CHECKSUM_SIZE 32

typedef struct {
    unsigned char bytes[FILE_CHECKSUM_SIZE];
} FileChecksum;

typedef struct {
    FILE *file;
    uint64_t left; // How many bytes still have to be read.
    crypto_generichash_state hash;
} FileReader;

typedef struct {
    FILE *file;
    uint64_t left; // How many bytes still have to arrive.
    crypto_generichash_state hash;
    Path folder;
    Path part; // Where the data goes until the file is complete.
    char name[FILE_NAME_SIZE];
} FileSaver;

// Opens a file to send. False if it is gone or its size is no longer the approved one.
bool file_reader_open(FileReader *out, const char *path, uint64_t size);

// Reads exactly this many bytes, at most reader->left. False if the file became shorter.
bool file_reader_read(FileReader *reader, unsigned char *out, size_t size);

// Closes the file and gives the checksum of everything that was read.
FileChecksum file_reader_close(FileReader *reader);

// Starts to save a file in a folder. It has another name until it is complete.
bool file_saver_open(FileSaver *out, const char *folder, const FileEntry *file);

// Adds data. False if it is more than the approved size or the disk is full.
bool file_saver_write(FileSaver *saver, const unsigned char *data, size_t size);

// Ends saving and gives the file its real name, or "photo (1).jpg" if that one is taken.
// False if data is missing or wrong. Nothing stays on the disk then.
bool file_saver_finish(FileSaver *saver, const FileChecksum *expected, Path *saved);

// Stops and deletes what has arrived. Call it after a failed write too.
void file_saver_cancel(FileSaver *saver);
