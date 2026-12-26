#include "box.h"

#include "style.h"

#define CORNER_SEGMENTS 12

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

void box_draw_row(Rectangle row, bool selected)
{
    box_fill(row, BOX_RADIUS, COLOR_BOX);
    if (selected) {
        box_outline(row, BOX_RADIUS, 2, COLOR_ACCENT);
    } else if (CheckCollisionPointRec(GetMousePosition(), row)) {
        box_outline(row, BOX_RADIUS, 1, COLOR_BORDER);
    }
}
