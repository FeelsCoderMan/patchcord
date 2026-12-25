#include "clock.h"

// On Windows, clock_gettime comes with pthread.
#include <pthread.h>
#include <time.h>

// On Linux, only this clock also counts the time that the computer sleeps.
#ifdef CLOCK_BOOTTIME
#define CLOCK CLOCK_BOOTTIME
#else
#define CLOCK CLOCK_MONOTONIC
#endif

int64_t clock_now_ms(void)
{
    struct timespec now = {0};
    clock_gettime(CLOCK, &now);
    return (int64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}
