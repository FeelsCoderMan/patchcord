#include "header.h"

#include "box.h"
#include "cable.h"
#include "page.h"
#include "style.h"
#include "text.h"

#define BUTTON_Y       104
#define TOP            24
#define WIDTH          166
#define HEIGHT         72
#define PADDING        18
#define LABEL_Y        14
#define NAME_Y         40
#define SOCKET_Y       36
// The same for two cables.
#define UPPER_SOCKET_Y 22
#define LOWER_SOCKET_Y 48
// Where the cable ends that nobody has plugged in.
#define LOOSE_ACROSS   200
#define LOOSE_DOWN     22

static void draw_side(const HeaderSide *side, float x)
{
    box_fill((Rectangle){x, TOP, WIDTH, HEIGHT}, BOX_RADIUS, COLOR_BOX);
    int text_x = (int)x + PADDING;
    text_draw(side->label, text_x, TOP + LABEL_Y, TEXT_SIZE, COLOR_QUIET);
    text_draw_cut(side->name, text_x, TOP + NAME_Y, WIDTH - 2 * PADDING, COLOR_TEXT);
}

void header_draw_apart(const HeaderSide *left, const HeaderSide *right)
{
    float left_x = page_area().x;
    float right_x = page_right(WIDTH);
    draw_side(left, left_x);
    draw_side(right, right_x);
    Vector2 plug = {left_x + WIDTH, TOP + SOCKET_Y};
    cable_draw_loose(plug, (Vector2){plug.x + LOOSE_ACROSS, plug.y + LOOSE_DOWN});
    cable_draw_socket((Vector2){right_x, TOP + SOCKET_Y});
}

Button header_disconnect_button(void)
{
    Rectangle area = page_area();
    Button button = button_make(0, BUTTON_Y, "Disconnect");
    button.box.x = area.x + (area.width - button.box.width) / 2;
    return button;
}

void header_draw_joined(const HeaderSide *left, const HeaderSide *right, bool shared)
{
    float left_x = page_area().x;
    float right_x = page_right(WIDTH);
    draw_side(left, left_x);
    draw_side(right, right_x);
    float cable_y = TOP + (shared ? UPPER_SOCKET_Y : SOCKET_Y);
    cable_draw_tight((Vector2){left_x + WIDTH, cable_y}, (Vector2){right_x, cable_y});
    if (shared) {
        float screen_y = TOP + LOWER_SOCKET_Y;
        cable_draw_screen((Vector2){left_x + WIDTH, screen_y}, (Vector2){right_x, screen_y});
    }
    Button disconnect = header_disconnect_button();
    button_draw(&disconnect, true);
}
