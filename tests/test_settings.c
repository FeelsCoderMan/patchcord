#include "app/save_folder.h"
#include "app/settings.h"
#include "check.h"

#include <string.h>

#define FOLDER "test-settings"
#define NAME   FOLDER "/settings.txt"

static void write_settings(const char *text)
{
    FILE *file = path_open(NAME, "wb");
    CHECK(file != NULL && fputs(text, file) >= 0 && fclose(file) == 0);
}

static void check_folder(const char *expected)
{
    Settings settings;
    settings_load(&settings, FOLDER);
    CHECK(strcmp(settings.folder.text, expected) == 0);
}

static void test_save_and_load(void)
{
    path_remove(NAME); // From an earlier run.
    check_folder("");
    CHECK(settings_save(&(Settings){.folder.text = "/home/me/\u015farki = 1"}, FOLDER));
    check_folder("/home/me/\u015farki = 1");
    CHECK(settings_save(&(Settings){.folder.text = "/b"}, FOLDER));
    check_folder("/b");

    // What cannot be saved leaves the old file alone.
    CHECK(!settings_save(&(Settings){.folder.text = "/a\nfolder=/c"}, FOLDER));
    check_folder("/b");
    CHECK(!settings_save(&(Settings){0}, "missing/" FOLDER));

    static Settings longest;
    memset(longest.folder.text, 'a', PATH_SIZE - 1);
    CHECK(settings_save(&longest, FOLDER));
    check_folder(longest.folder.text);
}

static void check_quality(StreamQuality expected)
{
    Settings settings;
    settings_load(&settings, FOLDER);
    CHECK(settings.quality == expected);
}

static void test_quality(void)
{
    path_remove(NAME);
    check_quality(STREAM_QUALITY_DEFAULT);
    Settings settings = {.folder.text = "/a"};
    for (int i = 0; i < STREAM_QUALITY_COUNT; i++) {
        CHECK(settings_set_quality(&settings, (StreamQuality)i, FOLDER));
        CHECK(settings.quality == (StreamQuality)i);
        check_quality((StreamQuality)i);
        check_folder("/a"); // It stays.
    }
    CHECK(!settings_set_quality(&settings, STREAM_QUALITY_480P, "missing/" FOLDER));
    CHECK(settings.quality == STREAM_QUALITY_1080P);
    write_settings("quality=720\r\n");
    check_quality(STREAM_QUALITY_720P);
    write_settings("quality=999\nquality=\nquality=480");
    check_quality(STREAM_QUALITY_DEFAULT);
}

static void test_updates(void)
{
    Settings settings;
    path_remove(NAME);
    settings_load(&settings, FOLDER);
    CHECK(settings.updates);
    CHECK(settings_set_updates(&settings, false, FOLDER) && !settings.updates);
    settings_load(&settings, FOLDER);
    CHECK(!settings.updates);
    CHECK(!settings_set_updates(&settings, true, "missing/" FOLDER) && !settings.updates);
    CHECK(settings_set_updates(&settings, true, FOLDER));
    settings_load(&settings, FOLDER);
    CHECK(settings.updates);
}

static void test_other_content(void)
{
    write_settings("color=blue\r\nfolder=/a\r\n\r\n");
    check_folder("/a");
    write_settings("folder=/not complete");
    check_folder("");
    write_settings("folder\n=/a\n");
    check_folder("");

    static char text[PATH_SIZE + 64] = "folder=";
    memset(text + strlen(text), 'a', PATH_SIZE);
    text[strlen(text)] = '\n';
    write_settings(text);
    check_folder("");
}

static void test_check(void)
{
    CHECK(save_folder_check(FOLDER) == SAVE_FOLDER_OK);
    CHECK(path_open(FOLDER "/patchcord-test-1.tmp", "rb") == NULL);
    CHECK(save_folder_check("") == SAVE_FOLDER_MISSING);
    CHECK(save_folder_check("missing") == SAVE_FOLDER_MISSING);
    CHECK(save_folder_check(NAME) == SAVE_FOLDER_MISSING); // A file.

    // A file of the user with that name stays.
    FILE *file = path_open_new(FOLDER "/patchcord-test-1.tmp");
    CHECK(file != NULL && fclose(file) == 0);
    CHECK(save_folder_check(FOLDER) == SAVE_FOLDER_OK);
    CHECK(path_remove(FOLDER "/patchcord-test-1.tmp"));
#ifdef __linux__
    CHECK(save_folder_check("/proc") == SAVE_FOLDER_REFUSED);
#endif
}

int main(void)
{
    CHECK(path_make_folder(FOLDER) && path_make_folder(FOLDER));
    CHECK(!path_make_folder("missing/" FOLDER));
    Path folder;
    CHECK(path_settings_folder(&folder));
    test_save_and_load();
    test_other_content();
    test_quality();
    test_updates();
    test_check();
    return 0;
}
