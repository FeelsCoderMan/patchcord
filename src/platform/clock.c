#include "clock.h"

// On Windows, clock_gettime comes with pthread.
#include <pthread.h>
#include <time.h>

int64_t clock_now_ms(void)
{
    struct timespec now = {0};
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (int64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}
