#pragma once

#include <stdint.h>

// Milliseconds since some fixed moment. It never jumps when the user changes the time.
int64_t clock_now_ms(void);
