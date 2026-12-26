#include "cable.h"

#include "style.h"

#define THICKNESS      9
#define EDGE_THICKNESS 13
#define PLUG_RADIUS    6
#define SOCKET_RADIUS  11

#define COLOR_EDGE   (Color){176, 122, 18, 255}
#define COLOR_SOCKET (Color){15, 20, 36, 255}

// How a hanging cable bends. Across is a part of the distance, and down is in pixels.
#define LOW_ACROSS   0.58F
#define LOW_DOWN     54
#define START_ACROSS 0.38F
#define FALL_ACROSS  0.30F
#define FALL_DOWN    84
#define END_ACROSS   0.66F

// Where a loose cable ends.
#define LOOSE_ACROSS 150
#define LOOSE_DOWN   46

static void draw_plug(Vector2 center)
{
    DrawCircleV(center, SOCKET_RADIUS, COLOR_SOCKET);
    DrawCircleV(center, PLUG_RADIUS, COLOR_ACCENT);
}

// Draws the line and then the plugs over its ends.
static void draw_line(const Vector2 *points, int count)
{
    DrawSplineBezierCubic(points, count, EDGE_THICKNESS, COLOR_EDGE);
    DrawSplineBezierCubic(points, count, THICKNESS, COLOR_ACCENT);
    draw_plug(points[0]);
    draw_plug(points[count - 1]);
}

void cable_draw(Vector2 from, Vector2 to)
{
    float across = to.x - from.x;
    float bottom = from.y > to.y ? from.y : to.y;
    Vector2 low = {from.x + LOW_ACROSS * across, bottom + LOW_DOWN};
    Vector2 fall = {from.x + FALL_ACROSS * across, bottom + FALL_DOWN};
    Vector2 rise = {2 * low.x - fall.x, 2 * low.y - fall.y}; // So that there is no corner.
    const Vector2 points[] = {
        from, {from.x + START_ACROSS * across, from.y}, fall, low,
        rise, {from.x + END_ACROSS * across, to.y},     to,
    };
    draw_line(points, sizeof points / sizeof points[0]);
}

void cable_draw_loose(Vector2 from)
{
    Vector2 end = {from.x + LOOSE_ACROSS, from.y + LOOSE_DOWN};
    float middle = from.x + (float)LOOSE_ACROSS / 2;
    const Vector2 points[] = {from, {middle, from.y}, {middle, end.y}, end};
    draw_line(points, sizeof points / sizeof points[0]);
}

void cable_draw_socket(Vector2 center)
{
    DrawCircleV(center, SOCKET_RADIUS, COLOR_BORDER);
    DrawCircleV(center, PLUG_RADIUS, COLOR_BOX);
}
