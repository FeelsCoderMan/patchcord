#include "screen.h"

#include <stddef.h>

// See docs/adr/0003-windows-does-not-share-its-screen-in-v1.md.
bool screen_is_supported(void)
{
    return false;
}

Screen *screen_open(void)
{
    return NULL;
}

ScreenState screen_update(Screen *screen)
{
    (void)screen;
    return SCREEN_FAILED;
}

ScreenSource *screen_source(Screen *screen)
{
    (void)screen;
    return NULL;
}

void screen_source_close(ScreenSource *source)
{
    *source = (ScreenSource){0};
}

void screen_close(Screen *screen)
{
    (void)screen;
}
