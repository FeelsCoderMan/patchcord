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

void screen_close(Screen *screen)
{
    (void)screen;
}
