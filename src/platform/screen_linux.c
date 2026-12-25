// Talks to the desktop portal. Three requests follow each other: make a session, tell what we
// want, open the dialog. The portal answers each one later, with the signal "Response".
#include "screen.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <systemd/sd-bus.h>

#define PORTAL       "org.freedesktop.portal.Desktop"
#define PORTAL_PATH  "/org/freedesktop/portal/desktop"
#define SCREEN_CAST  "org.freedesktop.portal.ScreenCast"
#define SESSION_SIZE 256

// Values of the portal.
#define SOURCE_MONITOR     1U
#define CURSOR_IN_PICTURE  2U
#define RESPONSE_OK        0U
#define RESPONSE_CANCELLED 1U

typedef enum {
    REQUEST_SESSION,
    REQUEST_SOURCES,
    REQUEST_START,
} Request;

struct Screen {
    sd_bus *bus; // Only for this screen. Closing it also ends the session.
    char session[SESSION_SIZE];
    Request request; // The one that the portal must answer next.
    ScreenState state;
};

// The portal took a request, or could not. What the user chose comes later.
static int on_reply(sd_bus_message *reply, void *data, sd_bus_error *error)
{
    (void)error;
    Screen *screen = data;
    if (sd_bus_message_is_method_error(reply, NULL) > 0) {
        screen->state = SCREEN_FAILED;
    }
    return 0;
}

static bool request_session(Screen *screen)
{
    screen->request = REQUEST_SESSION;
    return sd_bus_call_method_async(screen->bus, NULL, PORTAL, PORTAL_PATH, SCREEN_CAST,
                                    "CreateSession", on_reply, screen, "a{sv}", 1,
                                    "session_handle_token", "s", "patchcord") >= 0;
}

static bool request_sources(Screen *screen)
{
    screen->request = REQUEST_SOURCES;
    return sd_bus_call_method_async(screen->bus, NULL, PORTAL, PORTAL_PATH, SCREEN_CAST,
                                    "SelectSources", on_reply, screen, "oa{sv}", screen->session, 2,
                                    "types", "u", SOURCE_MONITOR, "cursor_mode", "u",
                                    CURSOR_IN_PICTURE) >= 0;
}

static bool request_start(Screen *screen)
{
    screen->request = REQUEST_START;
    // The empty text is our window, which the dialog could stay above.
    return sd_bus_call_method_async(screen->bus, NULL, PORTAL, PORTAL_PATH, SCREEN_CAST, "Start",
                                    on_reply, screen, "osa{sv}", screen->session, "", 0) >= 0;
}

// Finds the name of the new session in the answer.
static bool read_session(Screen *screen, sd_bus_message *message)
{
    if (sd_bus_message_enter_container(message, 'a', "{sv}") < 0) {
        return false;
    }
    while (sd_bus_message_enter_container(message, 'e', "sv") > 0) {
        const char *key;
        const char *value;
        if (sd_bus_message_read(message, "s", &key) < 0) {
            return false;
        }
        if (strcmp(key, "session_handle") == 0) {
            if (sd_bus_message_read(message, "v", "s", &value) < 0 ||
                strlen(value) >= sizeof screen->session) {
                return false;
            }
            memcpy(screen->session, value, strlen(value) + 1);
            return true;
        }
        if (sd_bus_message_skip(message, "v") < 0 || sd_bus_message_exit_container(message) < 0) {
            return false;
        }
    }
    return false;
}

// Goes on with the next request.
static bool take_answer(Screen *screen, sd_bus_message *message)
{
    switch (screen->request) {
    case REQUEST_SESSION:
        return read_session(screen, message) && request_sources(screen);
    case REQUEST_SOURCES:
        return request_start(screen);
    case REQUEST_START:
        screen->state = SCREEN_CHOSEN;
        return true;
    }
    return false;
}

static int on_response(sd_bus_message *message, void *data, sd_bus_error *error)
{
    (void)error;
    Screen *screen = data;
    uint32_t response;
    if (screen->state != SCREEN_CHOOSING) {
        return 0;
    }
    bool valid = sd_bus_message_read(message, "u", &response) >= 0;
    if (valid && response == RESPONSE_CANCELLED) {
        screen->state = SCREEN_CANCELLED;
    } else if (!valid || response != RESPONSE_OK || !take_answer(screen, message)) {
        screen->state = SCREEN_FAILED;
    }
    return 0;
}

static int on_closed(sd_bus_message *message, void *data, sd_bus_error *error)
{
    (void)message;
    (void)error;
    Screen *screen = data;
    if (screen->state == SCREEN_CHOSEN) {
        screen->state = SCREEN_CLOSED;
    } else if (screen->state == SCREEN_CHOOSING) {
        screen->state = SCREEN_FAILED;
    }
    return 0;
}

// Listens before the first request, so that no answer gets lost.
static bool listen_to_portal(Screen *screen)
{
    return sd_bus_match_signal_async(screen->bus, NULL, PORTAL, NULL,
                                     "org.freedesktop.portal.Request", "Response", on_response,
                                     NULL, screen) >= 0 &&
           sd_bus_match_signal_async(screen->bus, NULL, PORTAL, NULL,
                                     "org.freedesktop.portal.Session", "Closed", on_closed, NULL,
                                     screen) >= 0;
}

bool screen_is_supported(void)
{
    return true;
}

Screen *screen_open(void)
{
    Screen *screen = calloc(1, sizeof *screen);
    if (screen == NULL) {
        return NULL;
    }
    if (sd_bus_open_user(&screen->bus) < 0 || !listen_to_portal(screen) ||
        !request_session(screen)) {
        screen_close(screen);
        return NULL;
    }
    return screen;
}

ScreenState screen_update(Screen *screen)
{
    int result;
    do {
        result = sd_bus_process(screen->bus, NULL);
    } while (result > 0);
    if (result < 0 && (screen->state == SCREEN_CHOOSING || screen->state == SCREEN_CHOSEN)) {
        screen->state = SCREEN_FAILED;
    }
    return screen->state;
}

void screen_close(Screen *screen)
{
    if (screen != NULL) {
        sd_bus_close_unref(screen->bus);
        free(screen);
    }
}
