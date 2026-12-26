#include "portal_linux.h"

#include <string.h>

bool portal_listen(sd_bus *bus, sd_bus_message_handler_t on_response, void *data)
{
    return sd_bus_match_signal_async(bus, NULL, PORTAL, NULL, "org.freedesktop.portal.Request",
                                     "Response", on_response, NULL, data) >= 0;
}

bool portal_find_value(sd_bus_message *message, const char *name)
{
    if (sd_bus_message_enter_container(message, 'a', "{sv}") < 0) {
        return false;
    }
    while (sd_bus_message_enter_container(message, 'e', "sv") > 0) {
        const char *key;
        if (sd_bus_message_read(message, "s", &key) < 0) {
            return false;
        }
        if (strcmp(key, name) == 0) {
            return true;
        }
        if (sd_bus_message_skip(message, "v") < 0 || sd_bus_message_exit_container(message) < 0) {
            return false;
        }
    }
    return false;
}

bool portal_process(sd_bus *bus)
{
    int result;
    do {
        result = sd_bus_process(bus, NULL);
    } while (result > 0);
    return result == 0;
}
