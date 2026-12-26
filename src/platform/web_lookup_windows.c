// Uses WinHTTP. Its functions wait for the network, and nobody can end them safely from another
// thread. So web_lookup_stop leaves the thread alone, and Windows ends it with Patchcord.
#include "web_lookup.h"

#include <windows.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdlib.h>
#include <winhttp.h>

// Makes the text of a macro wide.
#define WIDE_TEXT(text) L##text
#define WIDE(text)      WIDE_TEXT(text)

struct WebLookup {
    const char *url;
    atomic_int users; // The caller and the thread. The last one frees it.
    atomic_int state;
    char target[WEB_TARGET_SIZE]; // Belongs to the thread until the state changes.
};

static void release(WebLookup *lookup)
{
    if (atomic_fetch_sub(&lookup->users, 1) == 1) {
        free(lookup);
    }
}

static void close_handle(HINTERNET handle)
{
    if (handle != NULL) {
        WinHttpCloseHandle(handle);
    }
}

static HINTERNET open_session(void)
{
    const int wait_ms = WEB_LOOKUP_SECONDS * 1000;
    HINTERNET session = WinHttpOpen(WIDE(WEB_USER_AGENT), WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (session != NULL) {
        WinHttpSetTimeouts(session, wait_ms, wait_ms, wait_ms, wait_ms);
    }
    return session;
}

// Sends the request and reads where the address leads to.
static bool send_request(HINTERNET request, char *target)
{
    DWORD stay = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
    wchar_t wide[WEB_TARGET_SIZE];
    DWORD size = sizeof wide;
    return WinHttpSetOption(request, WINHTTP_OPTION_REDIRECT_POLICY, &stay, sizeof stay) &&
           WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0,
                              0, 0) &&
           WinHttpReceiveResponse(request, NULL) &&
           WinHttpQueryHeaders(request, WINHTTP_QUERY_LOCATION, WINHTTP_HEADER_NAME_BY_INDEX, wide,
                               &size, WINHTTP_NO_HEADER_INDEX) &&
           WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide, -1, target, WEB_TARGET_SIZE,
                               NULL, NULL) > 0;
}

static bool ask(const char *url, char *target)
{
    wchar_t wide[WEB_TARGET_SIZE];
    wchar_t host[WEB_TARGET_SIZE];
    URL_COMPONENTS parts = {
        .dwStructSize = sizeof parts,
        .lpszHostName = host,
        .dwHostNameLength = WEB_TARGET_SIZE,
        .dwUrlPathLength = (DWORD)-1, // Only a pointer into the address.
    };
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, url, -1, wide, WEB_TARGET_SIZE) == 0 ||
        !WinHttpCrackUrl(wide, 0, 0, &parts)) {
        return false;
    }
    DWORD secure = parts.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET session = open_session();
    HINTERNET server = session == NULL ? NULL : WinHttpConnect(session, host, parts.nPort, 0);
    HINTERNET request = server == NULL ? NULL
                                       : WinHttpOpenRequest(server, L"HEAD", parts.lpszUrlPath,
                                                            NULL, WINHTTP_NO_REFERER,
                                                            WINHTTP_DEFAULT_ACCEPT_TYPES, secure);
    bool ok = request != NULL && send_request(request, target);
    close_handle(request);
    close_handle(server);
    close_handle(session);
    return ok;
}

static void *run(void *data)
{
    WebLookup *lookup = data;
    bool ok = ask(lookup->url, lookup->target);
    atomic_store(&lookup->state, ok ? WEB_LOOKUP_DONE : WEB_LOOKUP_FAILED);
    release(lookup);
    return NULL;
}

WebLookup *web_lookup_start(const char *url)
{
    WebLookup *lookup = calloc(1, sizeof *lookup);
    if (lookup == NULL) {
        return NULL;
    }
    lookup->url = url;
    atomic_store(&lookup->users, 2);
    pthread_t thread;
    if (pthread_create(&thread, NULL, run, lookup) != 0) {
        free(lookup);
        return NULL;
    }
    pthread_detach(thread);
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
        release(lookup);
    }
}
