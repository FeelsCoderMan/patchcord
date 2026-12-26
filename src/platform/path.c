#include "path.h"

#include <string.h>

bool path_join(Path *out, const char *folder, const char *name)
{
    int length = snprintf(out->text, sizeof out->text, "%s/%s", folder, name);
    return length > 0 && (size_t)length < sizeof out->text;
}

// Reads two hexadecimal digits. 0 if they are not valid, because no path has a byte 0.
static char read_byte(const char *digits)
{
    static const char all[] = "0123456789abcdef0123456789ABCDEF";
    unsigned value = 0;
    for (int i = 0; i < 2; i++) {
        const char *place = digits[i] == '\0' ? NULL : strchr(all, digits[i]);
        if (place == NULL) {
            return 0;
        }
        value = value * 16 + (unsigned)(place - all) % 16;
    }
    return (char)value;
}

bool path_from_uri(Path *out, const char *uri)
{
    static const char start[] = "file:///";
    if (strncmp(uri, start, strlen(start)) != 0) {
        return false;
    }
    const char *at = uri + strlen(start) - 1; // The path starts with the last slash.
    size_t length = 0;
    while (*at != '\0' && length + 1 < sizeof out->text) {
        char byte = *at++;
        if (byte == '%') {
            byte = read_byte(at);
            if (byte == '\0') {
                return false;
            }
            at += 2;
        }
        out->text[length++] = byte;
    }
    out->text[length] = '\0';
    return *at == '\0';
}
