#include "already_open.h"

#include "button.h"
#include "style.h"
#include "text.h"

static Button close_button(void)
{
    Button button = button_make(0, GetScreenHeight() - MARGIN - BUTTON_HEIGHT, "Close");
    button.box.x = ((float)GetScreenWidth() - button.box.width) / 2;
    return button_with_look(button, BUTTON_MAIN);
}

bool already_open_update(void)
{
    Button button = close_button();
    return button_clicked(&button) || IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER) ||
           IsKeyPressed(KEY_ESCAPE);
}

void already_open_draw(void)
{
    int middle = GetScreenWidth() / 2;
    text_draw_centered("Patchcord is already open", middle, MARGIN, HEADING_SIZE, COLOR_TEXT);
    text_draw_centered("Look for its window on your desktop or taskbar", middle,
                       MARGIN + HEADING_SIZE + GAP, TEXT_SIZE, COLOR_QUIET);
    Button button = close_button();
    button_draw(&button, true);
}
