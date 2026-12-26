#include "monitor_picker.h"

#include "box.h"
#include "button.h"
#include "style.h"
#include "text.h"

#define WIDTH       420
#define PADDING     24
#define LIST_TOP    64
// Small enough that SCREEN_MONITORS_MAX rows fit in the smallest window.
#define ROW_HEIGHT  42
#define ROW_STEP    50
#define ROW_PADDING 16
#define BUTTON_TOP  12 // Below the list.
#define COLOR_SHADE (Color){15, 20, 36, 200}

static int list_height(const ScreenMonitors *monitors)
{
    return monitors->count * ROW_STEP;
}

// The dialog is in the middle of the window.
static Rectangle dialog_box(const ScreenMonitors *monitors)
{
    int height = LIST_TOP + list_height(monitors) + BUTTON_TOP + BUTTON_HEIGHT + PADDING;
    return (Rectangle){(float)(GetScreenWidth() - WIDTH) / 2,
                       (float)(GetScreenHeight() - height) / 2, WIDTH, (float)height};
}

static Rectangle row_box(const ScreenMonitors *monitors, int place)
{
    Rectangle box = dialog_box(monitors);
    return (Rectangle){box.x + PADDING, box.y + (float)(LIST_TOP + place * ROW_STEP),
                       WIDTH - 2 * PADDING, ROW_HEIGHT};
}

// The buttons are at the bottom right.
static Button share_button(const ScreenMonitors *monitors, int selected)
{
    Rectangle box = dialog_box(monitors);
    int y = (int)box.y + LIST_TOP + list_height(monitors) + BUTTON_TOP;
    Button button = button_make(0, y, TextFormat("Share monitor %d", selected + 1));
    button.box.x = box.x + WIDTH - PADDING - button.box.width;
    return button_with_look(button, BUTTON_MAIN);
}

static Button cancel_button(const Button *share)
{
    Button button = button_make(0, (int)share->box.y, "Cancel");
    button.box.x = share->box.x - GAP - button.box.width;
    return button;
}

MonitorPickerAction monitor_picker_update(const ScreenMonitors *monitors, int *selected)
{
    for (int i = 0; i < monitors->count; i++) {
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) &&
            CheckCollisionPointRec(GetMousePosition(), row_box(monitors, i))) {
            *selected = i;
        }
    }
    if (IsKeyPressed(KEY_DOWN) && *selected + 1 < monitors->count) {
        ++*selected;
    } else if (IsKeyPressed(KEY_UP) && *selected > 0) {
        --*selected;
    }
    Button share = share_button(monitors, *selected);
    Button cancel = cancel_button(&share);
    if (IsKeyPressed(KEY_ESCAPE) || button_clicked(&cancel)) {
        return MONITOR_PICKER_CANCEL;
    }
    if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER) || button_clicked(&share)) {
        return MONITOR_PICKER_SHARE;
    }
    return MONITOR_PICKER_STAY;
}

// Draws one monitor: its number on the left and its size on the right.
static void draw_row(const ScreenMonitors *monitors, int place, bool selected)
{
    const ScreenMonitor *monitor = &monitors->items[place];
    Rectangle row = row_box(monitors, place);
    box_draw_row(row, selected);

    int y = (int)row.y + (ROW_HEIGHT - TEXT_SIZE) / 2;
    text_draw_bold(TextFormat("Monitor %d%s", place + 1, monitor->main ? ", main" : ""),
                   (int)row.x + ROW_PADDING, y, TEXT_SIZE, COLOR_TEXT);
    const char *size = TextFormat("%d x %d", monitor->width, monitor->height);
    text_draw(size, (int)(row.x + row.width) - ROW_PADDING - text_width(size, TEXT_SIZE), y,
              TEXT_SIZE, COLOR_QUIET);
}

void monitor_picker_draw(const ScreenMonitors *monitors, int selected)
{
    DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), COLOR_SHADE);
    Rectangle box = dialog_box(monitors);
    box_fill(box, BOX_RADIUS, COLOR_FILL);
    text_draw_bold("Which monitor do you want to share?", (int)box.x + PADDING,
                   (int)box.y + PADDING, TEXT_SIZE, COLOR_TEXT);
    for (int i = 0; i < monitors->count; i++) {
        draw_row(monitors, i, i == selected);
    }
    Button share = share_button(monitors, selected);
    Button cancel = cancel_button(&share);
    button_draw(&share, true);
    button_draw(&cancel, true);
}
