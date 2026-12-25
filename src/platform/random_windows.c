// Makes stdlib.h declare rand_s.
// Windows chose this name. NOLINTNEXTLINE(*-reserved-identifier,cert-dcl*)
#define _CRT_RAND_S
#include "random.h"

#include <stdlib.h>

bool random_u64(uint64_t *out)
{
    unsigned int high;
    unsigned int low;
    if (rand_s(&high) != 0 || rand_s(&low) != 0) {
        return false;
    }
    *out = (uint64_t)high << 32 | low;
    return true;
}
