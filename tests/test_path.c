#include "check.h"
#include "platform/path.h"

#include <string.h>

// A check mark, which is in no old Windows character set.
#define UNICODE_NAME "file-\u2713.txt"

// The Makefile runs the tests inside the build folder, so files made here stay there.
static void write_file(const char *path, const char *text)
{
    FILE *file = path_open(path, "wb");
    CHECK(file != NULL);
    CHECK(fputs(text, file) >= 0);
    CHECK(fclose(file) == 0);
}

static void test_open(void)
{
    char text[8] = {0};
    write_file(UNICODE_NAME, "hello");
    FILE *file = path_open(UNICODE_NAME, "rb");
    CHECK(file != NULL);
    CHECK(fread(text, 1, sizeof text, file) == 5 && strcmp(text, "hello") == 0);
    CHECK(fclose(file) == 0);
    CHECK(path_open("missing/file.txt", "rb") == NULL);
}

static void test_open_new(void)
{
    path_remove("new.txt"); // From an earlier run.
    FILE *file = path_open_new("new.txt");
    CHECK(file != NULL);
    CHECK(path_open_new("new.txt") == NULL);
    CHECK(fclose(file) == 0);
    CHECK(path_open_new("new.txt") == NULL);
    CHECK(path_open_new("missing/new.txt") == NULL);
}

// With the folder in front, these names pass the 260 characters that Windows normally allows.
static void test_long_names(void)
{
    char first[245];
    char second[245];
    memset(first, 'a', sizeof first - 1);
    memset(second, 'b', sizeof second - 1);
    first[sizeof first - 1] = '\0';
    second[sizeof second - 1] = '\0';
    path_remove(first); // From an earlier run.
    path_remove(second);

    FILE *file = path_open_new(first);
    CHECK(file != NULL && fclose(file) == 0);
    write_file(first, "hello");
    CHECK(path_rename_new(first, second) == PATH_OK);
    uint64_t size = 0;
    CHECK(!path_file_size(first, &size));
    CHECK(path_file_size(second, &size) && size == 5);
    write_file(first, "other");
    CHECK(path_rename_new(first, second) == PATH_EXISTS);
    CHECK(path_remove(first) && path_remove(second));
}

static void test_file_info(void)
{
    uint64_t size = 0;
    write_file(UNICODE_NAME, "hello");
    CHECK(path_file_size(UNICODE_NAME, &size) && size == 5);
    write_file(UNICODE_NAME, "");
    CHECK(path_file_size(UNICODE_NAME, &size) && size == 0);
    CHECK(!path_file_size("missing.txt", &size));
    CHECK(!path_file_size(".", &size)); // A folder.

    CHECK(strcmp(path_file_name("/home/me/a.txt"), "a.txt") == 0);
    CHECK(strcmp(path_file_name("a.txt"), "a.txt") == 0);
    CHECK(strcmp(path_file_name("/home/me/"), "") == 0);
#ifdef _WIN32
    CHECK(strcmp(path_file_name("C:\\Users\\me\\a.txt"), "a.txt") == 0);
#endif
}

#ifdef __linux__
#include <errno.h>
#include <sys/stat.h>
#include <unistd.h>

static void make_folder(const char *path)
{
    CHECK(mkdir(path, 0700) == 0 || errno == EEXIST);
}

// Makes the current folder the user's home.
static void use_test_home(void)
{
    Path home;
    CHECK(getcwd(home.text, sizeof home.text) != NULL);
    CHECK(setenv("HOME", home.text, 1) == 0);
    CHECK(setenv("XDG_CONFIG_HOME", home.text, 1) == 0);
}

// The expected folder is inside the test home. NULL means that none may be found.
static void check_downloads(const char *user_dirs, const char *expected)
{
    write_file("user-dirs.dirs", user_dirs);
    Path found;
    CHECK(path_downloads(&found) == (expected != NULL));
    if (expected != NULL) {
        Path full;
        CHECK(snprintf(full.text, sizeof full.text, "%s/%s", getenv("HOME"), expected) > 0);
        CHECK(strcmp(found.text, full.text) == 0);
    }
}

static void test_downloads(void)
{
    use_test_home();
    make_folder("Incoming");
    rmdir("Downloads");

    // Without ~/Downloads, only an existing folder from user-dirs.dirs counts.
    check_downloads("# comment\nXDG_DOWNLOAD_DIR=\"$HOME/Incoming\"\n", "Incoming");
    check_downloads("XDG_DOWNLOAD_DIR=\"$HOME/Missing\"\n", NULL);
    check_downloads("XDG_DOWNLOAD_DIR=\"$HOME/user-dirs.dirs\"\n", NULL);
    check_downloads("", NULL);

    // With it, ~/Downloads replaces a folder that is missing or badly written.
    make_folder("Downloads");
    check_downloads("XDG_DOWNLOAD_DIR=\"$HOME/Incoming\"\n", "Incoming");
    check_downloads("XDG_DOWNLOAD_DIR=\"$HOME/Missing\"\n", "Downloads");
    check_downloads("XDG_DOWNLOAD_DIR=\"$HOME/\"\n", "Downloads");
    check_downloads("XDG_DOWNLOAD_DIR=\"\n", "Downloads");
    check_downloads("", "Downloads");

    Path line;
    CHECK(snprintf(line.text, sizeof line.text, "XDG_DOWNLOAD_DIR=\"%.2000s/Incoming\"\n",
                   getenv("HOME")) > 0);
    check_downloads(line.text, "Incoming");
}

// A new user may not have the folder for the settings of all programs yet.
static void test_settings_folder(void)
{
    Path config;
    CHECK(path_join(&config, getenv("HOME"), "new-config"));
    rmdir("new-config/patchcord"); // From an earlier run.
    rmdir(config.text);
    CHECK(setenv("XDG_CONFIG_HOME", config.text, 1) == 0);
    Path folder;
    CHECK(path_settings_folder(&folder) && path_make_folder(folder.text));
    CHECK(path_folder_exists("new-config/patchcord"));
}
#else
static void test_downloads(void)
{
    Path path;
    CHECK(path_downloads(&path));
    CHECK(strlen(path.text) > 1);
}

static void test_settings_folder(void)
{
    Path folder;
    CHECK(path_settings_folder(&folder) && strlen(folder.text) > 1);
}
#endif

static void test_from_uri(void)
{
    Path path;
    CHECK(path_from_uri(&path, "file:///home/me/a%20b%25.txt"));
    CHECK(strcmp(path.text, "/home/me/a b%.txt") == 0);
    CHECK(path_from_uri(&path, "file:///%C5%9Farki.txt") &&
          strcmp(path.text, "/\u015farki.txt") == 0);
    CHECK(path_from_uri(&path, "file:///%c5%9f") && strcmp(path.text, "/\u015f") == 0);
    CHECK(!path_from_uri(&path, "file://server/a.txt"));
    CHECK(!path_from_uri(&path, "https://example.com/a.txt"));
    CHECK(!path_from_uri(&path, "/home/me/a.txt"));
    CHECK(!path_from_uri(&path, "file:///a%2"));
    CHECK(!path_from_uri(&path, "file:///a%"));
    CHECK(!path_from_uri(&path, "file:///a%zz"));
    CHECK(!path_from_uri(&path, "file:///a%00b"));

    char uri[PATH_SIZE + 64] = "file:///";
    memset(uri + strlen(uri), 'a', PATH_SIZE - 2);
    CHECK(path_from_uri(&path, uri) && strlen(path.text) == PATH_SIZE - 1);
    uri[strlen(uri)] = 'a';
    CHECK(!path_from_uri(&path, uri));
}

int main(void)
{
    test_from_uri();
    test_open();
    test_open_new();
    test_long_names();
    test_file_info();
    test_downloads();
    test_settings_folder();
    return 0;
}
