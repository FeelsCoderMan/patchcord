// Guesses how long a transfer still takes, from its speed so far.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define TIME_LEFT_UNKNOWN (-1)

// Start with everything set to 0 for each transfer.
typedef struct {
    int64_t last_ms; // When the speed was measured last.
    uint64_t last_moved;
    double speed; // In bytes per second.
    int samples;  // How often it was measured. 0 also before the first call.
    bool started;
} TimeLeft;

// Tells how many bytes have moved so far. Call it often. Pauses between the calls do no harm.
void time_left_update(TimeLeft *time, uint64_t moved, int64_t now_ms);

// The seconds until these bytes have moved too. TIME_LEFT_UNKNOWN at the start, and if it takes
// longer than a day.
int time_left_seconds(const TimeLeft *time, uint64_t left);
