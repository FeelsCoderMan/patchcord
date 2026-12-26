#include "screen.h"
#include "screen_capture.h"

#include <windows.h>
#include <stdlib.h>

struct Screen {
    HMONITOR monitor;
    ScreenSource source;
};

bool screen_is_supported(void)
{
    return true;
}

Screen *screen_open(void)
{
    Screen *screen = screen_capture_is_possible() ? calloc(1, sizeof *screen) : NULL;
    if (screen != NULL) {
        screen->monitor = MonitorFromPoint((POINT){0, 0}, MONITOR_DEFAULTTOPRIMARY);
        screen->source = (ScreenSource){.chosen = true, .monitor = screen->monitor};
    }
    return screen;
}

ScreenState screen_update(Screen *screen)
{
    MONITORINFO info = {.cbSize = sizeof info};
    return GetMonitorInfoW(screen->monitor, &info) ? SCREEN_CHOSEN : SCREEN_CLOSED;
}

ScreenSource *screen_source(Screen *screen)
{
    return &screen->source;
}

void screen_source_close(ScreenSource *source)
{
    *source = (ScreenSource){0}; // There is nothing to close.
}

void screen_close(Screen *screen)
{
    free(screen);
}
