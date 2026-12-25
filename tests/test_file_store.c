#include "check.h"
#include "session/file_store.h"

#include <string.h>

// The Makefile runs the tests inside the build folder, so files made here stay there.
#define FOLDER "."

static const unsigned char DATA[] = "some text for the file";
#define DATA_SIZE (sizeof DATA - 1)

static FileEntry make_entry(const char *name, uint64_t size)
{
    FileEntry file = {.size = size};
    CHECK(file_name_clean(file.name, name));
    return file;
}

static FileChecksum checksum_of(const unsigned char *data, size_t size)
{
    FileChecksum checksum;
    crypto_generichash(checksum.bytes, sizeof checksum.bytes, data, size, NULL, 0);
    return checksum;
}

// Saves DATA and checks the name that the file got.
static void save(const char *name, const char *expected)
{
    FileSaver saver;
    Path saved;
    FileEntry file = make_entry(name, DATA_SIZE);
    FileChecksum checksum = checksum_of(DATA, DATA_SIZE);
    CHECK(file_saver_open(&saver, FOLDER, &file));
    CHECK(file_saver_write(&saver, DATA, 5));
    CHECK(file_saver_write(&saver, DATA + 5, DATA_SIZE - 5));
    CHECK(file_saver_finish(&saver, &checksum, &saved));
    CHECK(strcmp(path_file_name(saved.text), expected) == 0);
}

static void check_content(const char *path)
{
    FileReader reader;
    unsigned char data[DATA_SIZE];
    FileChecksum expected = checksum_of(DATA, DATA_SIZE);
    CHECK(file_reader_open(&reader, path, DATA_SIZE));
    CHECK(file_reader_read(&reader, data, 3));
    CHECK(file_reader_read(&reader, data + 3, DATA_SIZE - 3));
    CHECK(reader.left == 0 && !file_reader_read(&reader, data, 1));
    FileChecksum checksum = file_reader_close(&reader);
    CHECK(memcmp(data, DATA, DATA_SIZE) == 0);
    CHECK(memcmp(&checksum, &expected, sizeof checksum) == 0);
}

static bool exists(const char *path)
{
    uint64_t size = 0;
    return path_file_size(path, &size);
}

static void test_never_overwrites(void)
{
    static const char *const names[] = {"new-\u011F.txt", "new-\u011F (1).txt",
                                        "new-\u011F (2).txt", "noending", "noending (1)"};
    for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) {
        path_remove(names[i]); // From an earlier run.
    }
    save(names[0], names[0]);
    save(names[0], names[1]);
    save(names[0], names[2]);
    check_content(names[0]);
    check_content(names[2]);
    save("noending", "noending");
    save("noending", "noending (1)");
    CHECK(!exists("patchcord-1.part"));
}

static void test_long_name(void)
{
    // 125 times the letter "ğ", which has two bytes, and ".txt". The number takes 4 bytes, so
    // letters must go.
    char name[FILE_NAME_SIZE] = "";
    for (size_t i = 0; i < 125; i++) {
        name[2 * i] = '\xC4';
        name[2 * i + 1] = '\x9F';
    }
    memcpy(name + 250, ".txt", 5);
    char second[FILE_NAME_SIZE] = "";
    memcpy(second, name, 246);
    memcpy(second + 246, " (1).txt", 9);
    path_remove(name);
    path_remove(second);
    save(name, name);
    save(name, second);
    path_remove(name);
    path_remove(second);
}

static void test_bad_data(void)
{
    FileSaver saver;
    Path saved;
    FileEntry file = make_entry("bad.txt", DATA_SIZE);
    FileChecksum right = checksum_of(DATA, DATA_SIZE);
    FileChecksum wrong = checksum_of(DATA, 1);
    path_remove("bad.txt");

    CHECK(file_saver_open(&saver, FOLDER, &file));
    CHECK(file_saver_write(&saver, DATA, DATA_SIZE));
    CHECK(!file_saver_finish(&saver, &wrong, &saved));

    // Not everything arrived.
    CHECK(file_saver_open(&saver, FOLDER, &file));
    CHECK(file_saver_write(&saver, DATA, 4));
    CHECK(!file_saver_finish(&saver, &right, &saved));

    // More than what the user approved.
    CHECK(file_saver_open(&saver, FOLDER, &file));
    CHECK(file_saver_write(&saver, DATA, DATA_SIZE));
    CHECK(!file_saver_write(&saver, DATA, 1));
    CHECK(exists("patchcord-1.part"));
    file_saver_cancel(&saver);
    file_saver_cancel(&saver);

    CHECK(!exists("patchcord-1.part") && !exists("bad.txt"));
    CHECK(!file_saver_open(&saver, "missing-folder", &file));
}

static void test_reader(void)
{
    FileReader reader;
    path_remove("read.txt");
    save("read.txt", "read.txt");
    CHECK(!file_reader_open(&reader, "read.txt", DATA_SIZE + 1)); // Changed after choosing it.
    CHECK(!file_reader_open(&reader, "missing.txt", 0));
}

static void test_empty(void)
{
    FileSaver saver;
    Path saved;
    FileReader reader;
    FileEntry file = make_entry("empty.txt", 0);
    path_remove("empty.txt");
    CHECK(file_saver_open(&saver, FOLDER, &file));
    FileChecksum checksum = checksum_of(DATA, 0);
    CHECK(file_saver_finish(&saver, &checksum, &saved));
    CHECK(file_reader_open(&reader, saved.text, 0));
    FileChecksum read = file_reader_close(&reader);
    CHECK(memcmp(&read, &checksum, sizeof read) == 0);
}

int main(void)
{
    CHECK(sodium_init() >= 0);
    test_never_overwrites();
    test_long_name();
    test_bad_data();
    test_reader();
    test_empty();
    return 0;
}
