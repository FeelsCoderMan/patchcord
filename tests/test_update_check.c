#include "app/update_check.h"
#include "check.h"

#include <string.h>

#define PAGE "https://github.com/FeelsCoderMan/patchcord/releases/tag/"

static void check_newer(const char *address, const char *current, const char *expected)
{
    char version[UPDATE_VERSION_SIZE] = "";
    CHECK(update_find_newer(version, address, current) == (expected[0] != '\0'));
    CHECK(strcmp(version, expected) == 0);
}

int main(void)
{
    check_newer(PAGE "v1.0.1", "v1.0.0", "v1.0.1");
    check_newer(PAGE "v1.10.0", "v1.9.9", "v1.10.0"); // By number, not by letter.
    check_newer(PAGE "v2.0.0", "v1.5.3", "v2.0.0");
    check_newer(PAGE "v999.999.999", "v1.0.0", "v999.999.999");
    check_newer(PAGE "v1.0.0", "v1.0.0", "");
    check_newer(PAGE "v1.9.9", "v2.0.0", "");
    check_newer(PAGE "v1.0.9", "v1.1.0", "");

    // Not a version, or more than one.
    static const char *const INVALID[] = {
        "",
        "v",
        "v2",
        "v2.0",
        "v2.0.",
        "v2..0",
        "2.0.0",
        "v2.0.0-rc",
        "v2.0.0/x",
        "v2.0.0 ",
        "v-2.0.0",
        "v1000.0.0",
        "v2.0.99999999999",
        "vv2.0.0",
        "v2.0.0.0",
    };
    for (size_t i = 0; i < sizeof INVALID / sizeof INVALID[0]; i++) {
        char address[WEB_TARGET_SIZE];
        (void)snprintf(address, sizeof address, "%s%s", PAGE, INVALID[i]);
        check_newer(address, "v1.0.0", "");
    }
    check_newer("https://github.com/FeelsCoderMan/patchcord/releases", "v1.0.0", "");
    check_newer("", "v1.0.0", "");
    return 0;
}
