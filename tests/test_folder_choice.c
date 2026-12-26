#include "app/folder_choice.h"
#include "check.h"

#include <string.h>

#define SETTINGS "test-choice"
#define INBOX    "test-inbox"

// Starts again, as after a restart, and checks which folder is remembered.
static void check_remembered(const char *expected)
{
    FolderChoice choice;
    folder_choice_start(&choice, &(Path){SETTINGS});
    CHECK(strcmp(choice.settings.folder.text, expected) == 0);
    CHECK(choice.problem == FOLDER_PROBLEM_NONE && choice.dialog == NULL);
}

static void test_set(void)
{
    path_remove(SETTINGS "/settings.txt"); // From an earlier run.
    CHECK(path_make_folder(INBOX));
    FolderChoice choice;
    folder_choice_start(&choice, &(Path){SETTINGS});
    CHECK(folder_choice_set(&choice, INBOX));
    CHECK(strcmp(choice.folder.text, INBOX) == 0 && choice.state == SAVE_FOLDER_OK);
    check_remembered(INBOX);

    // A folder that does not work changes nothing.
    CHECK(!folder_choice_set(&choice, "missing"));
    CHECK(choice.problem == FOLDER_PROBLEM_REFUSED && choice.state == SAVE_FOLDER_OK);
    CHECK(strcmp(choice.folder.text, INBOX) == 0);
    check_remembered(INBOX);
    folder_choice_refresh(&choice);
    CHECK(choice.problem == FOLDER_PROBLEM_NONE);

    // Neither does one that cannot be remembered.
    choice.settings_folder = (Path){"missing/" SETTINGS};
    CHECK(!folder_choice_set(&choice, "."));
    CHECK(choice.problem == FOLDER_PROBLEM_NOT_SAVED && strcmp(choice.folder.text, INBOX) == 0);
}

static void test_downloads(void)
{
    Path downloads;
    FolderChoice choice;
    folder_choice_start(&choice, &(Path){SETTINGS});
    if (!path_downloads(&downloads)) {
        CHECK(!folder_choice_set(&choice, ""));
        return;
    }
    if (folder_choice_set(&choice, "")) {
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
