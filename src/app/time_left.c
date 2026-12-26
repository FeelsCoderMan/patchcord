#include "time_left.h"

#define SAMPLE_MS   1000
// The first data only fills the buffers of the system, which is much faster than the network.
#define SAMPLES_MIN 3
// How much one second changes the speed. A small part, so that the time does not jump.
#define WEIGHT      0.2
#define SECONDS_MAX (24 * 60 * 60)

void time_left_update(TimeLeft *time, uint64_t moved, int64_t now_ms)
{
    if (!time->started) {
        *time = (TimeLeft){.last_ms = now_ms, .last_moved = moved, .started = true};
        return;
    }
    int64_t elapsed = now_ms - time->last_ms;
    if (elapsed < SAMPLE_MS || moved < time->last_moved) {
        return;
    }
    double seconds = (double)elapsed / SAMPLE_MS;
    double speed = (double)(moved - time->last_moved) / seconds;
    double weight = seconds * WEIGHT;
    if (time->samples == 0 || weight > 1) {
        weight = 1;
    }
    time->speed += (speed - time->speed) * weight;
    time->samples++;
    time->last_ms = now_ms;
    time->last_moved = moved;
}

int time_left_seconds(const TimeLeft *time, uint64_t left)
{
    // Also true for a speed of 0.
    if (time->samples < SAMPLES_MIN || (double)left >= time->speed * SECONDS_MAX) {
        return TIME_LEFT_UNKNOWN;
    }
    return (int)((double)left / time->speed) + 1;
}
