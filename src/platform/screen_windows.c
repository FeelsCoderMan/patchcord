#include "screen.h"
#include "screen_capture.h"

#include <windows.h>
#include <stdlib.h>

struct Screen {
    ScreenMonitors monitors;
    HMONITOR handles[SCREEN_MONITORS_MAX]; // In the same order.
    HMONITOR chosen;                       // NULL until there is a choice.
    ScreenSource source;
};

bool screen_is_supported(void)
{
    return true;
}

// Windows calls this for each monitor. The main one goes to the top of the list.
static BOOL CALLBACK add_monitor(HMONITOR handle, HDC context, RECT *box, LPARAM data)
{
    (void)context;
    (void)box;
    // NOLINTNEXTLINE(performance-no-int-to-ptr): Windows passes our pointer as a number.
    Screen *screen = (Screen *)data;
    ScreenMonitors *monitors = &screen->monitors;
    MONITORINFO info = {.cbSize = sizeof info};
    if (!GetMonitorInfoW(handle, &info)) {
        return TRUE;
    }
    bool main = (info.dwFlags & MONITORINFOF_PRIMARY) != 0;
    if (monitors->count == SCREEN_MONITORS_MAX) {
        if (!main) {
            return TRUE;
        }
        monitors->count--; // The main one must never be missing.
    }
    int place = monitors->count++;
    if (main) { // The first one makes room for it.
        monitors->items[place] = monitors->items[0];
        screen->handles[place] = screen->handles[0];
        place = 0;
    }
    monitors->items[place] = (ScreenMonitor){
        .width = (int)(info.rcMonitor.right - info.rcMonitor.left),
        .height = (int)(info.rcMonitor.bottom - info.rcMonitor.top),
        .main = main,
    };
    screen->handles[place] = handle;
    return TRUE;
}

Screen *screen_open(void)
{
    Screen *screen = screen_capture_is_possible() ? calloc(1, sizeof *screen) : NULL;
    if (screen == NULL) {
        return NULL;
    }
    EnumDisplayMonitors(NULL, NULL, add_monitor, (LPARAM)screen);
    if (screen->monitors.count == 0) {
        screen_close(screen);
        return NULL;
    }
    if (screen->monitors.count == 1) {
        screen_choose(screen, 0);
    }
    return screen;
}

const ScreenMonitors *screen_monitors(const Screen *screen)
{
    return &screen->monitors;
}

void screen_choose(Screen *screen, int place)
{
    if (screen->chosen == NULL && place >= 0 && place < screen->monitors.count) {
        screen->chosen = screen->handles[place];
        screen->source = (ScreenSource){.chosen = true, .monitor = screen->chosen};
    }
}

ScreenState screen_update(Screen *screen)
{
    if (screen->chosen == NULL) {
        return SCREEN_CHOOSING;
    }
    MONITORINFO info = {.cbSize = sizeof info};
    return GetMonitorInfoW(screen->chosen, &info) ? SCREEN_CHOSEN : SCREEN_CLOSED;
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
