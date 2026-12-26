#include "app/folder_choice.h"
#include "check.h"
#include "platform/clock.h"

#include <pthread.h> // nanosleep comes with it on Windows.
#include <string.h>
#include <time.h>

#define SETTINGS "test-choice"
#define INBOX    "test-inbox"

#define WAIT_MS 10000

static void wait_for_check(FolderChoice *choice)
{
    int64_t end = clock_now_ms() + WAIT_MS;
    while (folder_choice_is_checking(choice)) {
        CHECK(clock_now_ms() < end);
        nanosleep(&(struct timespec){.tv_nsec = 1000000}, NULL);
        folder_choice_update(choice);
    }
}

static void set_folder(FolderChoice *choice, const char *folder)
{
    folder_choice_set(choice, folder);
    wait_for_check(choice);
}

// Starts again, as after a restart, and checks which folder is remembered.
static void check_remembered(const char *expected)
{
    FolderChoice choice;
    folder_choice_start(&choice, &(Path){SETTINGS});
    CHECK(strcmp(choice.settings.folder.text, expected) == 0);
    CHECK(choice.problem == FOLDER_PROBLEM_NONE && choice.dialog == NULL);
    CHECK(choice.state == SAVE_FOLDER_UNKNOWN);
    folder_choice_stop(&choice); // Does not wait for the check.
}

static void test_set(void)
{
    path_remove(SETTINGS "/settings.txt"); // From an earlier run.
    CHECK(path_make_folder(INBOX));
    FolderChoice choice;
    folder_choice_start(&choice, &(Path){SETTINGS});
    set_folder(&choice, INBOX);
    CHECK(choice.problem == FOLDER_PROBLEM_NONE);
    CHECK(strcmp(choice.folder.text, INBOX) == 0 && choice.state == SAVE_FOLDER_OK);
    check_remembered(INBOX);

    // A folder that does not work changes nothing.
    set_folder(&choice, "missing");
    CHECK(choice.problem == FOLDER_PROBLEM_REFUSED && choice.state == SAVE_FOLDER_OK);
    CHECK(strcmp(choice.folder.text, INBOX) == 0);
    check_remembered(INBOX);
    folder_choice_refresh(&choice);
    CHECK(choice.problem == FOLDER_PROBLEM_NONE);
    wait_for_check(&choice);
    CHECK(choice.state == SAVE_FOLDER_OK);

    // A setting that changes during the check stays.
    folder_choice_set(&choice, ".");
    CHECK(settings_set_updates(&choice.settings, false, SETTINGS));
    wait_for_check(&choice);
    CHECK(strcmp(choice.folder.text, ".") == 0 && !choice.settings.updates);
    set_folder(&choice, INBOX);

    // Neither does one that cannot be remembered.
    choice.settings_folder = (Path){"missing/" SETTINGS};
    set_folder(&choice, ".");
    CHECK(choice.problem == FOLDER_PROBLEM_NOT_SAVED && strcmp(choice.folder.text, INBOX) == 0);
}

static void test_downloads(void)
{
    Path downloads;
    FolderChoice choice;
    folder_choice_start(&choice, &(Path){SETTINGS});
    if (!path_downloads(&downloads)) {
        set_folder(&choice, "");
        CHECK(choice.problem == FOLDER_PROBLEM_REFUSED);
        return;
    }
    set_folder(&choice, "");
    if (choice.problem == FOLDER_PROBLEM_NONE) {
        CHECK(strcmp(choice.folder.text, downloads.text) == 0);
        check_remembered("");
    }
}

int main(void)
{
    test_set();
    test_downloads();
    return 0;
}
