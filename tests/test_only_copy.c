#include "check.h"
#include "platform/clock.h"
#include "platform/only_copy.h"

#include <stdio.h>

int main(void)
{
    // Another name each time, because tests may run at the same time.
    char first[64];
    char second[64];
    CHECK(snprintf(first, sizeof first, "patchcord-test-%lld", (long long)clock_now_ms()) > 0);
    CHECK(snprintf(second, sizeof second, "%s-b", first) > 0);
    CHECK(only_copy_take(first));
    CHECK(!only_copy_take(first));
    CHECK(!only_copy_take(first)); // Asking does not change it.
    CHECK(only_copy_take(second));
    return 0;
}
