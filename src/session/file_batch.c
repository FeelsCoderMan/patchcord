#include "file_batch.h"

#include <sodium.h>
#include <stdlib.h>
#include <string.h>

#define FIRST_CAPACITY 16
#define SIZE_BYTES     sizeof(uint64_t)

// One character of a text, and how many bytes it has there.
typedef struct {
    uint32_t value;
    size_t size;
} Character;

// Reads the first character of a text. The size is 0 if it is not valid UTF-8.
static Character read_character(const char *text)
{
    // How characters of 1 to 4 bytes start, and the smallest one that needs so many.
    static const struct {
        unsigned char mask;
        unsigned char start;
        uint32_t smallest;
    } kinds[] = {{0x80, 0x00, 0}, {0xE0, 0xC0, 0x80}, {0xF0, 0xE0, 0x800}, {0xF8, 0xF0, 0x10000}};
    // The bytes after the first one start with the bits 10 and hold 6 bits each.
    static const unsigned char next_mask = 0xC0;
    static const int next_bits = 6;

    unsigned char first = (unsigned char)text[0];
    for (size_t more = 0; more < sizeof kinds / sizeof kinds[0]; more++) {
        if ((first & kinds[more].mask) != kinds[more].start) {
            continue;
        }
        uint32_t value = first & (unsigned char)~kinds[more].mask;
        for (size_t i = 1; i <= more; i++) {
            unsigned char next = (unsigned char)text[i];
            if ((next & next_mask) != 0x80) {
                return (Character){0};
            }
            value = value << next_bits | (next & (unsigned char)~next_mask);
        }
        return value >= kinds[more].smallest ? (Character){value, more + 1} : (Character){0};
    }
    return (Character){0};
}

// Tells whether a character may be in a file name on both systems.
static bool is_allowed(uint32_t value)
{
    // Control characters, halves of characters, and those that change the direction of text.
    // With the last ones, "photo[...]gpj.exe" would look like "photoexe.jpg".
    static const struct {
        uint32_t first;
        uint32_t last;
    } forbidden[] = {{0x00, 0x1F},     {0x7F, 0x9F},     {0x200E, 0x200F},      {0x202A, 0x202E},
                     {0x2066, 0x2069}, {0xD800, 0xDFFF}, {0x110000, UINT32_MAX}};
    for (size_t i = 0; i < sizeof forbidden / sizeof forbidden[0]; i++) {
        if (value >= forbidden[i].first && value <= forbidden[i].last) {
            return false;
        }
    }
    return value > '~' || strchr("<>:\"/\\|?*", (int)value) == NULL;
}

// Compares two texts of plain letters: "con" and "CON" are the same.
static bool same_letters(const char *a, const char *b, size_t size)
{
    for (size_t i = 0; i < size; i++) {
        char upper = a[i] >= 'a' && a[i] <= 'z' ? (char)(a[i] - 'a' + 'A') : a[i];
        if (upper != b[i]) {
            return false;
        }
    }
    return true;
}

// Tells whether Windows keeps a name for a device: "nul", "COM1.txt".
static bool is_reserved(const char *name)
{
    static const char *const words[] = {"CON", "PRN", "AUX", "NUL", "COM", "LPT"};
    static const size_t first_with_number = 4;
    size_t length = strcspn(name, ". ");
    for (size_t i = 0; i < sizeof words / sizeof words[0]; i++) {
        size_t word = strlen(words[i]);
        bool numbered = i >= first_with_number;
        if (length == word + (numbered ? 1 : 0) && same_letters(name, words[i], word)) {
            return !numbered || (name[word] >= '0' && name[word] <= '9');
        }
    }
    return false;
}

bool file_name_clean(char out[FILE_NAME_SIZE], const char *name)
{
    size_t size = 0;
    if (is_reserved(name)) {
        out[size++] = '_';
    }
    while (*name != '\0') {
        Character character = read_character(name);
        bool allowed = character.size > 0 && is_allowed(character.value);
        size_t added = allowed ? character.size : 1;
        if (size + added >= FILE_NAME_SIZE) {
            return false;
        }
        if (allowed) {
            memcpy(out + size, name, added);
        } else {
            out[size] = '_';
        }
        size += added;
        name += character.size > 0 ? character.size : 1;
    }
    out[size] = '\0';
    // Windows drops a dot or a space at the end. This also covers "." and "..".
    if (size > 0 && (out[size - 1] == '.' || out[size - 1] == ' ')) {
        out[size - 1] = '_';
    }
    return size > 0;
}

static bool is_clean(const char *name)
{
    char clean[FILE_NAME_SIZE];
    return file_name_clean(clean, name) && strcmp(clean, name) == 0;
}

// Makes room for one more file. False if there is no memory.
static bool make_room(FileBatch *batch)
{
    if (batch->count < batch->capacity) {
        return true;
    }
    size_t capacity = batch->capacity == 0 ? FIRST_CAPACITY : 2 * batch->capacity;
    FileEntry *files = realloc(batch->files, capacity * sizeof *files);
    if (files == NULL) {
        return false;
    }
    batch->files = files;
    batch->capacity = capacity;
    return true;
}

// Returns a copy that must be freed. NULL if there is no memory.
static char *copy_text(const char *text)
{
    size_t size = strlen(text) + 1;
    char *copy = malloc(size);
    if (copy != NULL) {
        memcpy(copy, text, size);
    }
    return copy;
}

bool file_batch_add(FileBatch *batch, const FileEntry *file)
{
    if (batch->count >= FILE_BATCH_MAX || !is_clean(file->name) || !make_room(batch)) {
        return false;
    }
    FileEntry copy = *file;
    if (file->path != NULL) {
        copy.path = copy_text(file->path);
        if (copy.path == NULL) {
            return false;
        }
    }
    batch->files[batch->count++] = copy;
    return true;
}

bool file_batch_copy(FileBatch *out, const FileBatch *batch)
{
    for (size_t i = 0; i < batch->count; i++) {
        if (!file_batch_add(out, &batch->files[i])) {
            file_batch_clear(out);
            return false;
        }
    }
    return true;
}

uint64_t file_batch_total(const FileBatch *batch)
{
    uint64_t total = 0;
    for (size_t i = 0; i < batch->count; i++) {
        uint64_t size = batch->files[i].size;
        total = size > UINT64_MAX - total ? UINT64_MAX : total + size;
    }
    return total;
}

void file_batch_clear(FileBatch *batch)
{
    for (size_t i = 0; i < batch->count; i++) {
        free((char *)batch->files[i].path);
    }
    free(batch->files);
    *batch = (FileBatch){0};
}

void file_entry_write(ChannelMessage *out, const FileEntry *file)
{
    for (size_t i = 0; i < SIZE_BYTES; i++) {
        out->data[i] = (unsigned char)(file->size >> (8 * (SIZE_BYTES - 1 - i)));
    }
    size_t length = strlen(file->name);
    memcpy(out->data + SIZE_BYTES, file->name, length);
    out->size = SIZE_BYTES + length;
}

bool file_entry_read(FileEntry *out, const ChannelMessage *message)
{
    if (message->size <= SIZE_BYTES || message->size >= SIZE_BYTES + FILE_NAME_SIZE) {
        return false;
    }
    size_t length = message->size - SIZE_BYTES;
    *out = (FileEntry){0};
    for (size_t i = 0; i < SIZE_BYTES; i++) {
        out->size = out->size << 8 | message->data[i];
    }
    memcpy(out->name, message->data + SIZE_BYTES, length);
    // A zero inside the name would hide what comes after it.
    return strlen(out->name) == length && is_clean(out->name);
}

FileBatchDigest file_batch_digest(const FileBatch *batch)
{
    FileBatchDigest digest;
    crypto_generichash_state state;
    crypto_generichash_init(&state, NULL, 0, sizeof digest.bytes);
    for (size_t i = 0; i < batch->count; i++) {
        ChannelMessage entry;
        file_entry_write(&entry, &batch->files[i]);
        // The zero marks the end of the name, because no name has one inside.
        entry.data[entry.size++] = 0;
        crypto_generichash_update(&state, entry.data, entry.size);
    }
    crypto_generichash_final(&state, digest.bytes, sizeof digest.bytes);
    return digest;
}
