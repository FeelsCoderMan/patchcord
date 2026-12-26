// Asks a web server where an address leads to, on its own thread. Nothing else is downloaded, and
// the answer comes from the network, so do not trust it.
#pragma once

#define WEB_TARGET_SIZE    256
#define WEB_LOOKUP_SECONDS 10
#define WEB_USER_AGENT     "Patchcord"

typedef enum {
    WEB_LOOKUP_RUNNING,
    WEB_LOOKUP_DONE,
    WEB_LOOKUP_FAILED, // No internet, or the address leads nowhere else.
} WebLookupState;

typedef struct WebLookup WebLookup;

// Asks once. The address must stay valid. NULL if there is no memory or no thread.
WebLookup *web_lookup_start(const char *url);

// Call it often. It never waits.
WebLookupState web_lookup_state(const WebLookup *lookup);

// The other address, after WEB_LOOKUP_DONE. Valid until web_lookup_stop.
const char *web_lookup_target(const WebLookup *lookup);

// Ends it, also if there is no answer yet. NULL does nothing.
void web_lookup_stop(WebLookup *lookup);
