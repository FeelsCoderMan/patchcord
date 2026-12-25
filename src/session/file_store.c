#include "file_store.h"

#include <string.h>

// How many names to try: "photo (1).jpg", "photo (2).jpg" and so on.
#define NUMBER_MAX       9999
// Longer endings are no file type, so the number goes behind them.
#define ENDING_MAX       16
// Enough for " (9999)" with the zero at the end.
#define NUMBER_TEXT_SIZE 16

// In UTF-8, bytes that start with the bits 10 belong to the letter before them.
#define UTF8_MASK 0xC0
#define UTF8_MORE 0x80

_Static_assert(FILE_CHECKSUM_SIZE == crypto_generichash_BYTES, "checksum size");

static void start_checksum(crypto_generichash_state *hash)
{
    crypto_generichash_init(hash, NULL, 0, FILE_CHECKSUM_SIZE);
}

static FileChecksum finish_checksum(crypto_generichash_state *hash)
{
    FileChecksum checksum;
    crypto_generichash_final(hash, checksum.bytes, sizeof checksum.bytes);
    return checksum;
}

bool file_reader_open(FileReader *out, const char *path, uint64_t size)
{
    uint64_t now = 0;
    if (!path_file_size(path, &now) || now != size) {
        return false;
    }
    out->file = path_open(path, "rb");
    out->left = size;
    start_checksum(&out->hash);
    return out->file != NULL;
}

bool file_reader_read(FileReader *reader, unsigned char *out, size_t size)
{
    if (size > reader->left || fread(out, 1, size, reader->file) != size) {
        return false;
    }
    reader->left -= size;
    crypto_generichash_update(&reader->hash, out, size);
    return true;
}

FileChecksum file_reader_close(FileReader *reader)
{
    (void)fclose(reader->file); // Nothing was written, so nothing can be lost.
    reader->file = NULL;
    return finish_checksum(&reader->hash);
}

bool file_saver_open(FileSaver *out, const char *folder, const FileEntry *file)
{
    *out = (FileSaver){.left = file->size};
    memcpy(out->name, file->name, sizeof out->name);
    if (folder[0] == '\0' || strlen(folder) >= sizeof out->folder.text) {
        return false;
    }
    memcpy(out->folder.text, folder, strlen(folder) + 1);
    start_checksum(&out->hash);
    for (int i = 1; i <= NUMBER_MAX && out->file == NULL; i++) {
        char name[FILE_NAME_SIZE];
        (void)snprintf(name, sizeof name, "patchcord-%d.part", i);
        if (!path_join(&out->part, folder, name)) {
            return false;
        }
        out->file = path_open_new(out->part.text);
    }
    return out->file != NULL;
}

bool file_saver_write(FileSaver *saver, const unsigned char *data, size_t size)
{
    if (size > saver->left || fwrite(data, 1, size, saver->file) != size) {
        return false;
    }
    saver->left -= size;
    crypto_generichash_update(&saver->hash, data, size);
    return true;
}

// Returns where the type of a file starts: ".jpg" in "photo.jpg". The end if it has none.
static const char *find_ending(const char *name)
{
    const char *end = name + strlen(name);
    const char *dot = strrchr(name, '.');
    return dot == NULL || dot == name || end - dot > ENDING_MAX ? end : dot;
}

// Adds a number: "photo.jpg" gives "photo (1).jpg". Shortens names that would get too long.
static void add_number(char out[FILE_NAME_SIZE], const char *name, int number)
{
    char text[NUMBER_TEXT_SIZE] = "";
    if (number > 0) {
        (void)snprintf(text, sizeof text, " (%d)", number);
    }
    const char *ending = find_ending(name);
    size_t room = FILE_NAME_SIZE - 1 - strlen(text) - strlen(ending);
    size_t length = (size_t)(ending - name);
    if (length > room) {
        length = room;
        // Do not cut a letter in half.
        while (length > 0 && ((unsigned char)name[length] & UTF8_MASK) == UTF8_MORE) {
            length--;
        }
    }
    (void)snprintf(out, FILE_NAME_SIZE, "%.*s%s%s", (int)length, name, text, ending);
}

// Gives the complete file the first name that is not taken.
static bool give_name(const FileSaver *saver, Path *saved)
{
    for (int i = 0; i <= NUMBER_MAX; i++) {
        char name[FILE_NAME_SIZE];
        add_number(name, saver->name, i);
        if (!path_join(saved, saver->folder.text, name)) {
            return false;
        }
        PathResult result = path_rename_new(saver->part.text, saved->text);
        if (result != PATH_EXISTS) {
            return result == PATH_OK;
        }
    }
    return false;
}

bool file_saver_finish(FileSaver *saver, const FileChecksum *expected, Path *saved)
{
    FileChecksum checksum = finish_checksum(&saver->hash);
    // Closing writes the last bytes, so a full disk may show up only here.
    bool written = fclose(saver->file) == 0;
    saver->file = NULL;
    bool right = written && saver->left == 0 &&
                 sodium_memcmp(checksum.bytes, expected->bytes, sizeof checksum.bytes) == 0;
    if (right && give_name(saver, saved)) {
        return true;
    }
    path_remove(saver->part.text);
    return false;
}

void file_saver_cancel(FileSaver *saver)
{
    if (saver->file != NULL) {
        (void)fclose(saver->file); // The file is deleted anyway.
        saver->file = NULL;
        path_remove(saver->part.text);
    }
}
