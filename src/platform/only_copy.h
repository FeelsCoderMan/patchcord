// Finds out whether Patchcord is already running.
#pragma once

#include <stdbool.h>

// Tells whether no other program of this user has taken this name. Then we have it until our
// program ends, also after a crash. If the system cannot tell, this is true, so the app still
// opens.
bool only_copy_take(const char *name);
