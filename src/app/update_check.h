// Finds out whether there is a newer version of Patchcord. It asks GitHub where the page of the
// newest release is, and the address of that page ends with its version.
#pragma once

#include "platform/web_lookup.h"

#include <stdbool.h>

// Leads to the page of the newest release, where the user can download it.
#define UPDATE_PAGE "https://github.com/FeelsCoderMan/patchcord/releases/latest"

#define UPDATE_VERSION_SIZE 16

// Start with everything set to 0.
typedef struct {
    WebLookup *lookup;                 // NULL if we do not ask.
    char version[UPDATE_VERSION_SIZE]; // The newer one, such as "v1.2.0". Empty if there is none.
} UpdateCheck;

// Asks once. Without internet, nothing happens.
void update_check_start(UpdateCheck *check);

// Takes the answer. Call it often.
void update_check_update(UpdateCheck *check);

// Also forgets the newer version.
void update_check_stop(UpdateCheck *check);

// Writes the version at the end of the address, if it is newer than the current one. Otherwise
// false. Everything but the numbers is dropped, because the address comes from the network.
bool update_find_newer(char out[UPDATE_VERSION_SIZE], const char *address, const char *current);
