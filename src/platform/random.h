#pragma once

#include <stdbool.h>
#include <stdint.h>

// Gets a random number from the system. False if the system has none.
bool random_u64(uint64_t *out);
