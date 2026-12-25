#include "random.h"

#include <sys/random.h>

bool random_u64(uint64_t *out)
{
    return getrandom(out, sizeof *out, 0) == (ssize_t)sizeof *out;
}
