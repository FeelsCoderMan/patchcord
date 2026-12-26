// Uses libcurl, which looks at "stopping" often. So Patchcord can close at any time.
#include "web_lookup.h"

#include <curl/curl.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#define WAIT_MS 50

struct WebLookup {
    const char *url;
    pthread_t thread;
    atomic_bool stopping;
    atomic_int state;
    char target[WEB_TARGET_SIZE]; // Belongs to the thread until the state changes.
};

static bool set_options(CURL *request, const char *url)
{
    return curl_easy_setopt(request, CURLOPT_URL, url) == CURLE_OK &&
           curl_easy_setopt(request, CURLOPT_NOBODY, 1L) == CURLE_OK &&
           curl_easy_setopt(request, CURLOPT_USERAGENT, WEB_USER_AGENT) == CURLE_OK &&
           curl_easy_setopt(request, CURLOPT_TIMEOUT, (long)WEB_LOOKUP_SECONDS) == CURLE_OK &&
           curl_easy_setopt(request, CURLOPT_NOSIGNAL, 1L) == CURLE_OK &&
           // Otherwise, stopping would wait for the search for the server.
           curl_easy_setopt(request, CURLOPT_QUICK_EXIT, 1L) == CURLE_OK;
}

// Waits for the answer. False if there is none or our user closes Patchcord.
static bool wait_for_answer(const WebLookup *lookup, CURLM *requests)
{
    int running = 1;
    while (running > 0) {
        if (atomic_load(&lookup->stopping) || curl_multi_perform(requests, &running) != CURLM_OK ||
            (running > 0 && curl_multi_poll(requests, NULL, 0, WAIT_MS, NULL) != CURLM_OK)) {
            return false;
        }
    }
    int left;
    const CURLMsg *message = curl_multi_info_read(requests, &left);
    return message != NULL && message->msg == CURLMSG_DONE && message->data.result == CURLE_OK;
}

static bool read_target(WebLookup *lookup, CURL *request)
{
    const char *target = NULL;
    if (curl_easy_getinfo(request, CURLINFO_REDIRECT_URL, &target) != CURLE_OK || target == NULL ||
        strlen(target) >= sizeof lookup->target) {
        return false;
    }
    memcpy(lookup->target, target, strlen(target) + 1);
    return true;
}

static void *run(void *data)
{
    WebLookup *lookup = data;
    CURL *request = curl_easy_init();
    CURLM *requests = curl_multi_init();
    bool ok = request != NULL && requests != NULL && set_options(request, lookup->url) &&
              curl_multi_add_handle(requests, request) == CURLM_OK;
    ok = ok && wait_for_answer(lookup, requests) && read_target(lookup, request);
    if (request != NULL && requests != NULL) {
        curl_multi_remove_handle(requests, request);
    }
    curl_easy_cleanup(request);
    curl_multi_cleanup(requests);
    atomic_store(&lookup->state, ok ? WEB_LOOKUP_DONE : WEB_LOOKUP_FAILED);
    return NULL;
}

WebLookup *web_lookup_start(const char *url)
{
    WebLookup *lookup = calloc(1, sizeof *lookup);
    if (lookup == NULL || curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK) {
        free(lookup);
        return NULL;
    }
    lookup->url = url;
    if (pthread_create(&lookup->thread, NULL, run, lookup) != 0) {
        curl_global_cleanup();
        free(lookup);
        return NULL;
    }
    return lookup;
}

WebLookupState web_lookup_state(const WebLookup *lookup)
{
    return (WebLookupState)atomic_load(&lookup->state);
}

const char *web_lookup_target(const WebLookup *lookup)
{
    return lookup->target;
}

void web_lookup_stop(WebLookup *lookup)
{
    if (lookup != NULL) {
        atomic_store(&lookup->stopping, true);
        pthread_join(lookup->thread, NULL);
        curl_global_cleanup();
        free(lookup);
    }
}
