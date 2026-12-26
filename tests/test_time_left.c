#include "app/time_left.h"
#include "check.h"

#define MB ((uint64_t)1000000)

// Moves this many bytes in each second, in ten steps like the real progress.
static uint64_t run(TimeLeft *time, uint64_t moved, int64_t *now_ms, int seconds, uint64_t speed)
{
    for (int i = 0; i < seconds * 10; i++) {
        *now_ms += 100;
        moved += speed / 10;
        time_left_update(time, moved, *now_ms);
    }
    return moved;
}

static void test_steady(void)
{
    TimeLeft time = {0};
    int64_t now = 5000;
    CHECK(time_left_seconds(&time, MB) == TIME_LEFT_UNKNOWN);
    time_left_update(&time, 0, now);
    uint64_t moved = run(&time, 0, &now, 2, 10 * MB);
    CHECK(time_left_seconds(&time, 100 * MB) == TIME_LEFT_UNKNOWN);
    run(&time, moved, &now, 1, 10 * MB);
    int seconds = time_left_seconds(&time, 100 * MB);
    CHECK(seconds >= 10 && seconds <= 11);
    CHECK(time_left_seconds(&time, 0) == 1);
}

static void test_changes(void)
{
    TimeLeft time = {0};
    int64_t now = 0;
    time_left_update(&time, 0, now);
    // The buffers fill first. After some seconds, that no longer matters.
    uint64_t moved = run(&time, 0, &now, 1, 200 * MB);
    moved = run(&time, moved, &now, 25, 10 * MB);
    int seconds = time_left_seconds(&time, 100 * MB);
    CHECK(seconds >= 9 && seconds <= 11);

    // One slow second changes it only a little.
    moved = run(&time, moved, &now, 1, 0);
    CHECK(time_left_seconds(&time, 100 * MB) <= 14);

    // Nobody looked for a minute, at half the speed. Only that counts now.
    now += 60000;
    moved += 300 * MB;
    time_left_update(&time, moved, now);
    seconds = time_left_seconds(&time, 100 * MB);
    CHECK(seconds >= 20 && seconds <= 21);

    // It stands still.
    run(&time, moved, &now, 120, 0);
    CHECK(time_left_seconds(&time, 100 * MB) == TIME_LEFT_UNKNOWN);
}

int main(void)
{
    test_steady();
    test_changes();
    return 0;
}
