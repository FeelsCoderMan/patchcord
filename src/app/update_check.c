#include "update_check.h"

#include "version.h"

#include <stdio.h>
#include <string.h>

#define NUMBERS    3
#define NUMBER_MAX 999
#define TAG        "/releases/tag/"

// Reads a version such as "v1.2.0". Anything before or after it is not allowed.
static bool read_version(int out[NUMBERS], const char *text)
{
    if (*text != 'v') {
        return false;
    }
    for (int i = 0; i < NUMBERS; i++) {
        text++; // The "v" or a point.
        int number = 0;
        const char *start = text;
        for (; *text >= '0' && *text <= '9'; text++) {
            number = number * 10 + (*text - '0');
            if (number > NUMBER_MAX) {
                return false;
            }
        }
        if (text == start || *text != (i + 1 < NUMBERS ? '.' : '\0')) {
            return false;
        }
        out[i] = number;
    }
    return true;
}

bool update_find_newer(char out[UPDATE_VERSION_SIZE], const char *address, const char *current)
{
    int new_version[NUMBERS];
    int old_version[NUMBERS];
    const char *tag = strstr(address, TAG);
    if (tag == NULL || !read_version(new_version, tag + strlen(TAG)) ||
        !read_version(old_version, current)) {
        return false;
    }
    int i = 0;
    while (i < NUMBERS - 1 && new_version[i] == old_version[i]) {
        i++;
    }
    if (new_version[i] <= old_version[i]) {
        return false;
    }
    (void)snprintf(out, UPDATE_VERSION_SIZE, "v%d.%d.%d", new_version[0], new_version[1],
                   new_version[2]);
    return true;
}

void update_check_start(UpdateCheck *check)
{
    if (check->lookup == NULL) {
        check->lookup = web_lookup_start(UPDATE_PAGE);
    }
}

void update_check_update(UpdateCheck *check)
{
    if (check->lookup == NULL || web_lookup_state(check->lookup) == WEB_LOOKUP_RUNNING) {
        return;
    }
    char version[UPDATE_VERSION_SIZE] = "";
    if (web_lookup_state(check->lookup) == WEB_LOOKUP_DONE) {
        (void)update_find_newer(version, web_lookup_target(check->lookup), APP_VERSION);
    }
    update_check_stop(check);
    memcpy(check->version, version, sizeof version);
}

void update_check_stop(UpdateCheck *check)
{
    web_lookup_stop(check->lookup);
    *check = (UpdateCheck){0};
}
