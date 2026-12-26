#include "web_page.h"

#include <spawn.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>

#define URL_SIZE 256

extern char **environ; // POSIX has it in no header.

void web_page_open(const char *url)
{
    char address[URL_SIZE]; // The arguments must not be constant.
    if (snprintf(address, sizeof address, "%s", url) >= URL_SIZE) {
        return;
    }
    // Some browsers keep xdg-open waiting until they close. With "&", the shell ends at once.
    // The address is an argument, so the shell never reads it as a command.
    char shell[] = "sh";
    char option[] = "-c";
    char command[] = "xdg-open \"$1\" >/dev/null 2>&1 &";
    char *const arguments[] = {shell, option, command, shell, address, NULL};
    pid_t process;
    if (posix_spawnp(&process, shell, NULL, NULL, arguments, environ) == 0) {
        waitpid(process, NULL, 0);
    }
}
