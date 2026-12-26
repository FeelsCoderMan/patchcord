#include "button.h"

#include "box.h"
#include "style.h"
#include "text.h"

#define PADDING 18
#define RADIUS  (BUTTON_HEIGHT / 2.0F)

Button button_make(int x, int y, const char *text)
{
    float width = (float)(text_width_bold(text, TEXT_SIZE) + 2 * PADDING);
    return (Button){{(float)x, (float)y, width, BUTTON_HEIGHT}, text, BUTTON_PLAIN};
}

Button button_with_look(Button button, ButtonLook look)
{
    button.look = look;
    return button;
}

static bool is_hovered(const Button *button)
{
    return CheckCollisionPointRec(GetMousePosition(), button->box);
}

bool button_clicked(const Button *button)
{
    return IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && is_hovered(button);
}

// Draws the shape and returns the color for the text.
static Color draw_shape(const Button *button, bool enabled)
{
    bool hovered = is_hovered(button);
    if (!enabled) {
        box_fill(button->box, RADIUS, COLOR_FILL);
        return COLOR_BORDER;
    }
    if (button->look == BUTTON_PLAIN) {
        box_fill(button->box, RADIUS, hovered ? COLOR_FILL : COLOR_BOX);
        box_outline(button->box, RADIUS, 1, COLOR_BORDER);
        return COLOR_TEXT;
    }
    Color accent = hovered ? COLOR_ACCENT_HOVER : COLOR_ACCENT;
    Color screen = hovered ? COLOR_SCREEN_HOVER : COLOR_SCREEN;
    box_fill(button->box, RADIUS, button->look == BUTTON_MAIN ? accent : screen);
    return COLOR_ON_ACCENT;
}

void button_draw(const Button *button, bool enabled)
{
    Color color = draw_shape(button, enabled);
    text_draw_bold(button->text, (int)button->box.x + PADDING,
                   (int)button->box.y + (BUTTON_HEIGHT - TEXT_SIZE) / 2, TEXT_SIZE, color);
}
