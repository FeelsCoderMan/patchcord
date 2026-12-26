#include "only_copy.h"

#include <errno.h>
#include <stddef.h>
#include <stdio.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

bool only_copy_take(const char *name)
{
    // A socket whose name starts with a zero byte has no file, so nothing is left after a crash.
    struct sockaddr_un address = {.sun_family = AF_UNIX};
    int length = snprintf(address.sun_path + 1, sizeof address.sun_path - 1, "%s-%u", name,
                          (unsigned)getuid());
    if (length < 0 || (size_t)length >= sizeof address.sun_path - 1) {
        return true;
    }
    // The browser that we start must not keep it.
    int file = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    if (file < 0) {
        return true;
    }
    socklen_t size = (socklen_t)(offsetof(struct sockaddr_un, sun_path) + 1 + (size_t)length);
    if (bind(file, (struct sockaddr *)&address, size) == 0) {
        return true; // Open until the program ends.
    }
    bool taken = errno == EADDRINUSE;
    close(file);
    return !taken;
}
