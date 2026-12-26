#include "quality_menu.h"

#include "box.h"
#include "button.h"
#include "style.h"
#include "text.h"

#define PADDING     14
#define LIST_GAP    6
#define LIST_BORDER 5
#define ROW_HEIGHT  34
#define ROW_RADIUS  8
#define ARROW_WIDTH 10.0F
#define ARROW_THICK 2

static Rectangle field_box(int x, int y)
{
    return (Rectangle){(float)x, (float)y, QUALITY_MENU_WIDTH, BUTTON_HEIGHT};
}

static Rectangle list_box(int x, int y)
{
    return (Rectangle){(float)x, (float)(y + BUTTON_HEIGHT + LIST_GAP), QUALITY_MENU_WIDTH,
                       STREAM_QUALITY_COUNT * ROW_HEIGHT + 2 * LIST_BORDER};
}

static Rectangle row_box(int x, int y, int row)
{
    Rectangle list = list_box(x, y);
    return (Rectangle){list.x + LIST_BORDER, list.y + LIST_BORDER + (float)(row * ROW_HEIGHT),
                       list.width - 2 * LIST_BORDER, ROW_HEIGHT};
}

static bool is_hovered(Rectangle box)
{
    return CheckCollisionPointRec(GetMousePosition(), box);
}

bool quality_menu_update(QualityMenu *menu, int x, int y)
{
    bool clicked = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    if (!menu->open) {
        menu->open = clicked && is_hovered(field_box(x, y));
        return menu->open;
    }
    if (!clicked && !IsKeyPressed(KEY_ESCAPE)) {
        return false;
    }
    menu->open = false; // Also after a click next to the list.
    for (int i = 0; clicked && i < STREAM_QUALITY_COUNT; i++) {
        if (is_hovered(row_box(x, y, i))) {
            menu->quality = (StreamQuality)i;
        }
    }
    return true;
}

static void draw_quality(StreamQuality quality, int x, float y, float height)
{
    VideoFormat format = stream_quality_format(quality);
    text_draw(TextFormat("%dp, %d fps", format.height, format.fps), x,
              (int)(y + (height - TEXT_SIZE) / 2), TEXT_SIZE, COLOR_TEXT);
}

static void draw_arrow(Rectangle field)
{
    float right = field.x + field.width - PADDING;
    float middle = right - ARROW_WIDTH / 2;
    float top = field.y + (field.height - ARROW_WIDTH / 2) / 2;
    Vector2 tip = {middle, top + ARROW_WIDTH / 2};
    DrawLineEx((Vector2){right - ARROW_WIDTH, top}, tip, ARROW_THICK, COLOR_TEXT);
    DrawLineEx((Vector2){right, top}, tip, ARROW_THICK, COLOR_TEXT);
}

void quality_menu_draw(const QualityMenu *menu, int x, int y)
{
    Rectangle field = field_box(x, y);
    box_fill(field, BOX_RADIUS, is_hovered(field) && !menu->open ? COLOR_FILL : COLOR_BOX);
    box_outline(field, BOX_RADIUS, 1, COLOR_BORDER);
    draw_quality(menu->quality, x + PADDING, field.y, field.height);
    draw_arrow(field);
    if (!menu->open) {
        return;
    }
    Rectangle list = list_box(x, y);
    box_fill(list, BOX_RADIUS, COLOR_FILL);
    box_outline(list, BOX_RADIUS, 1, COLOR_BORDER);
    for (int i = 0; i < STREAM_QUALITY_COUNT; i++) {
        Rectangle row = row_box(x, y, i);
        if (i == (int)menu->quality) {
            box_fill(row, ROW_RADIUS, COLOR_SELECTED);
        } else if (is_hovered(row)) {
            box_outline(row, ROW_RADIUS, 1, COLOR_BORDER);
        }
        draw_quality((StreamQuality)i, x + PADDING, row.y, row.height);
    }
}
