#include "check.h"
#include "session/file_batch.h"

#include <string.h>

static void check_clean(const char *name, const char *expected)
{
    char clean[FILE_NAME_SIZE];
    CHECK(file_name_clean(clean, name));
    CHECK(strcmp(clean, expected) == 0);
    // Cleaning again changes nothing, so the other device accepts the name.
    char again[FILE_NAME_SIZE];
    CHECK(file_name_clean(again, clean) && strcmp(again, clean) == 0);
}

static void test_names(void)
{
    check_clean("report.pdf", "report.pdf");
    check_clean(".bashrc", ".bashrc");
    check_clean("r\xC3\xA9sum\xC3\xA9 \xE2\x82\xAC \xF0\x9F\x98\x80.txt",
                "r\xC3\xA9sum\xC3\xA9 \xE2\x82\xAC \xF0\x9F\x98\x80.txt");

    // Nothing that leaves the folder, or that Windows does not allow.
    check_clean("../../etc/passwd", ".._.._etc_passwd");
    check_clean("C:\\a", "C__a");
    check_clean("..", "._");
    check_clean(".", "_");
    check_clean("a<>\"|?*\n\x7F", "a________");
    check_clean("dot.", "dot_");
    check_clean("space ", "space_");

    check_clean("nul", "_nul");
    check_clean("Com1.txt", "_Com1.txt");
    check_clean("CON .txt", "_CON .txt");
    check_clean("console", "console");
    check_clean("COMB", "COMB");

    // Text that runs backwards, and bytes that are not valid UTF-8.
    static const char backwards[] = {'a', '\xE2', '\x80', '\xAE', 'b', '\0'};
    check_clean(backwards, "a_b");
    check_clean("a\xFF", "a_");
    check_clean("a\xC0\xAF", "a__");        // A hidden "/".
    check_clean("a\xED\xA0\x80", "a_");     // Half of a character.
    check_clean("a\xF4\x90\x80\x80", "a_"); // Beyond the last character.
    check_clean("a\xE2\x82", "a__");        // Cut off.
}

static void test_name_length(void)
{
    char name[FILE_NAME_SIZE + 1];
    char clean[FILE_NAME_SIZE];
    memset(name, 'a', sizeof name);
    name[FILE_NAME_SIZE] = '\0';
    CHECK(!file_name_clean(clean, name));
    name[FILE_NAME_SIZE - 1] = '\0';
    CHECK(file_name_clean(clean, name) && strcmp(clean, name) == 0);
    CHECK(!file_name_clean(clean, ""));
}

static void test_entries(void)
{
    FileEntry file = {.name = "movie.mkv", .size = 0x0102030405060708};
    ChannelMessage message;
    FileEntry read;
    file_entry_write(&message, &file);
    CHECK(message.size == 17 && message.data[0] == 1 && message.data[7] == 8);
    CHECK(file_entry_read(&read, &message));
    CHECK(read.size == file.size && strcmp(read.name, file.name) == 0);

    ChannelMessage bad = message;
    bad.data[9] = '/';
    CHECK(!file_entry_read(&read, &bad));
    bad.data[9] = '\0';
    CHECK(!file_entry_read(&read, &bad));
    bad = message;
    bad.size = 8;
    CHECK(!file_entry_read(&read, &bad));
    memset(bad.data, 'a', sizeof bad.data);
    bad.size = 8 + FILE_NAME_SIZE;
    CHECK(!file_entry_read(&read, &bad));
    bad.size--;
    CHECK(file_entry_read(&read, &bad));
}

static FileBatchDigest digest_of(const FileEntry *files, size_t count)
{
    FileBatch batch = {0};
    for (size_t i = 0; i < count; i++) {
        CHECK(file_batch_add(&batch, &files[i]));
    }
    FileBatchDigest digest = file_batch_digest(&batch);
    file_batch_clear(&batch);
    CHECK(batch.count == 0 && batch.files == NULL);
    return digest;
}

static bool same(FileBatchDigest a, FileBatchDigest b)
{
    return memcmp(&a, &b, sizeof a) == 0;
}

static void test_digest(void)
{
    static const FileEntry files[] = {{.name = "a", .size = 1}, {.name = "b", .size = 2}};
    static const FileEntry swapped[] = {{.name = "b", .size = 2}, {.name = "a", .size = 1}};
    static const FileEntry renamed[] = {{.name = "a", .size = 1}, {.name = "c", .size = 2}};
    static const FileEntry resized[] = {{.name = "a", .size = 1}, {.name = "b", .size = 3}};
    FileBatchDigest digest = digest_of(files, 2);
    CHECK(same(digest, digest_of(files, 2)));
    CHECK(!same(digest, digest_of(files, 1)));
    CHECK(!same(digest, digest_of(swapped, 2)));
    CHECK(!same(digest, digest_of(renamed, 2)));
    CHECK(!same(digest, digest_of(resized, 2)));
}

static void test_limits(void)
{
    FileBatch batch = {0};
    CHECK(!file_batch_add(&batch, &(FileEntry){.name = "a/b"}));
    CHECK(!file_batch_add(&batch, &(FileEntry){.name = ""}));
    for (size_t i = 0; i < FILE_BATCH_MAX; i++) {
        CHECK(file_batch_add(&batch, &(FileEntry){.name = "a", .size = i}));
    }
    CHECK(!file_batch_add(&batch, &(FileEntry){.name = "a"}));
    CHECK(batch.files[FILE_BATCH_MAX - 1].size == FILE_BATCH_MAX - 1);
    file_batch_clear(&batch);
}

static void test_copy_and_total(void)
{
    FileBatch batch = {0};
    FileBatch copy = {0};
    CHECK(file_batch_copy(&copy, &batch) && copy.count == 0);
    CHECK(file_batch_total(&batch) == 0);
    CHECK(file_batch_add(&batch, &(FileEntry){.name = "a", .size = 5}));
    CHECK(file_batch_add(&batch, &(FileEntry){.name = "b", .size = 7}));
    CHECK(file_batch_total(&batch) == 12);
    CHECK(file_batch_add(&batch, &(FileEntry){.name = "d", .path = "/home/me/d"}));
    CHECK(file_batch_copy(&copy, &batch));
    CHECK(copy.files[2].path != batch.files[2].path);
    CHECK(strcmp(copy.files[2].path, "/home/me/d") == 0);
    CHECK(same(file_batch_digest(&copy), file_batch_digest(&batch)));
    CHECK(file_batch_add(&copy, &(FileEntry){.name = "c", .size = UINT64_MAX}));
    CHECK(batch.count == 3 && file_batch_total(&copy) == UINT64_MAX);
    file_batch_clear(&batch);
    file_batch_clear(&copy);
}

int main(void)
{
    test_names();
    test_name_length();
    test_entries();
    test_digest();
    test_limits();
    test_copy_and_total();
    return 0;
}
