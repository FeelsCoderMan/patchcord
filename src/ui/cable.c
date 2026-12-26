#include "cable.h"

#include "style.h"

#define THICKNESS      9
#define EDGE_THICKNESS 13
#define PLUG_RADIUS    6
#define SOCKET_RADIUS  11

#define COLOR_SOCKET (Color){15, 20, 36, 255}

// How a hanging cable bends. Across is a part of the distance, and down is in pixels.
#define LOW_ACROSS   0.58F
#define LOW_DOWN     54
#define START_ACROSS 0.38F
#define FALL_ACROSS  0.30F
#define FALL_DOWN    84
#define END_ACROSS   0.66F

// The same for a tight cable. It bends down, runs flat and goes up again.
#define TIGHT_DOWN 16
#define BEND_START 0.18F
#define BEND_END   0.32F

typedef struct {
    Color color;
    Color edge;
} Look;

static const Look CONNECTION = {COLOR_ACCENT, {176, 122, 18, 255}};
static const Look SCREEN = {COLOR_SCREEN, {63, 143, 103, 255}};

static void draw_plug(Vector2 center, Color color)
{
    DrawCircleV(center, SOCKET_RADIUS, COLOR_SOCKET);
    DrawCircleV(center, PLUG_RADIUS, color);
}

// Draws the line and then the plugs over its ends.
static void draw_line(const Vector2 *points, int count, const Look *look)
{
    DrawSplineBezierCubic(points, count, EDGE_THICKNESS, look->edge);
    DrawSplineBezierCubic(points, count, THICKNESS, look->color);
    draw_plug(points[0], look->color);
    draw_plug(points[count - 1], look->color);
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
    draw_line(points, sizeof points / sizeof points[0], &CONNECTION);
}

static void draw_tight(Vector2 from, Vector2 to, const Look *look)
{
    float across = to.x - from.x;
    float bottom = from.y + TIGHT_DOWN;
    const Vector2 points[] = {
        from,
        {from.x + BEND_START * across, from.y},
        {from.x + BEND_END * across, bottom},
        {from.x + across / 2, bottom},
        {to.x - BEND_END * across, bottom},
        {to.x - BEND_START * across, to.y},
        to,
    };
    draw_line(points, sizeof points / sizeof points[0], look);
}

void cable_draw_tight(Vector2 from, Vector2 to)
{
    draw_tight(from, to, &CONNECTION);
}

void cable_draw_screen(Vector2 from, Vector2 to)
{
    draw_tight(from, to, &SCREEN);
}

void cable_draw_loose(Vector2 from, Vector2 end)
{
    float middle = (from.x + end.x) / 2;
    const Vector2 points[] = {from, {middle, from.y}, {middle, end.y}, end};
    draw_line(points, sizeof points / sizeof points[0], &CONNECTION);
}

void cable_draw_socket(Vector2 center)
{
    DrawCircleV(center, SOCKET_RADIUS, COLOR_BORDER);
    DrawCircleV(center, PLUG_RADIUS, COLOR_BOX);
}
