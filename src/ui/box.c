#include "box.h"

#include "style.h"

#define CORNER_SEGMENTS 12
#define DASH            5
#define DASH_STEP       9

// Raylib wants a part of the shorter side instead of pixels.
static float roundness(Rectangle box, float radius)
{
    float shorter = box.width < box.height ? box.width : box.height;
    return shorter > 0 ? 2 * radius / shorter : 0;
}

void box_fill(Rectangle box, float radius, Color color)
{
    DrawRectangleRounded(box, roundness(box, radius), CORNER_SEGMENTS, color);
}

void box_outline(Rectangle box, float radius, float thickness, Color color)
{
    DrawRectangleRoundedLinesEx(box, roundness(box, radius), CORNER_SEGMENTS, thickness, color);
}

// Draws from left to right, or from top to bottom.
static void draw_dashes(Vector2 from, Vector2 to, Color color)
{
    bool down = to.y > from.y;
    int length = (int)(down ? to.y - from.y : to.x - from.x);
    for (int at = 0; at < length; at += DASH_STEP) {
        float start = (float)at;
        float dash = (float)(length - at < DASH ? length - at : DASH);
        DrawRectangleRec(down ? (Rectangle){from.x, from.y + start, 1, dash}
                              : (Rectangle){from.x + start, from.y, dash, 1},
                         color);
    }
}

void box_outline_dashed(Rectangle box, Color color)
{
    float right = box.x + box.width - 1;
    float bottom = box.y + box.height - 1;
    draw_dashes((Vector2){box.x, box.y}, (Vector2){right, box.y}, color);
    draw_dashes((Vector2){box.x, bottom}, (Vector2){right, bottom}, color);
    draw_dashes((Vector2){box.x, box.y}, (Vector2){box.x, bottom}, color);
    draw_dashes((Vector2){right, box.y}, (Vector2){right, bottom}, color);
}

void box_draw_row(Rectangle row, bool selected)
{
    box_fill(row, BOX_RADIUS, COLOR_BOX);
    if (selected) {
        box_outline(row, BOX_RADIUS, 2, COLOR_ACCENT);
    } else if (CheckCollisionPointRec(GetMousePosition(), row)) {
        box_outline(row, BOX_RADIUS, 1, COLOR_BORDER);
    }
}
