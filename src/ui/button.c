#include "button.h"

#include "style.h"
#include "text.h"

#define PADDING 20

Button button_make(int x, int y, const char *text)
{
    float width = (float)(text_width(text, TEXT_SIZE) + 2 * PADDING);
    return (Button){{(float)x, (float)y, width, BUTTON_HEIGHT}, text};
}

bool button_clicked(const Button *button)
{
    return IsMouseButtonPressed(MOUSE_BUTTON_LEFT) &&
           CheckCollisionPointRec(GetMousePosition(), button->box);
}

void button_draw(const Button *button, bool enabled)
{
    bool hovered = CheckCollisionPointRec(GetMousePosition(), button->box);
    Color color = hovered ? COLOR_ACCENT_DARK : COLOR_ACCENT;
    DrawRectangleRec(button->box, enabled ? color : COLOR_BORDER);
    text_draw(button->text, (int)button->box.x + PADDING,
              (int)button->box.y + (BUTTON_HEIGHT - TEXT_SIZE) / 2, TEXT_SIZE,
              enabled ? COLOR_BOX : COLOR_QUIET);
}
