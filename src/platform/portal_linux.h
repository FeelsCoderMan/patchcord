// The desktop portal, which opens the dialogs of the desktop for us. It answers each request later,
// with the signal "Response".
#pragma once

#include <stdbool.h>
#include <systemd/sd-bus.h>

#define PORTAL      "org.freedesktop.portal.Desktop"
#define PORTAL_PATH "/org/freedesktop/portal/desktop"

// The number at the start of an answer.
#define PORTAL_OK        0U
#define PORTAL_CANCELLED 1U

// Calls a function for each answer. Do this before the first request, so that none gets lost.
bool portal_listen(sd_bus *bus, sd_bus_message_handler_t on_response, void *data);

// Goes to a value in the answer. The message then stands before it.
bool portal_find_value(sd_bus_message *message, const char *name);

// Handles what the portal sent, without waiting. False if the link to it is broken.
bool portal_process(sd_bus *bus);
