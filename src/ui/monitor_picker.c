#include "monitor_picker.h"

#include "button.h"
#include "style.h"
#include "text.h"

#define HEADING_TOP 110
#define LIST_TOP    140
// Small enough that SCREEN_MONITORS_MAX rows fit in the smallest window.
#define ROW_HEIGHT  36
#define ROW_STEP    42

static Rectangle row_box(int place)
{
    return (Rectangle){MARGIN, (float)(LIST_TOP + place * ROW_STEP),
                       (float)(GetScreenWidth() - 2 * MARGIN), ROW_HEIGHT};
}

// The buttons are at the top right, next to the title.
static Button share_button(void)
{
    Button button = button_make(0, MARGIN, "Share screen");
    button.box.x = (float)(GetScreenWidth() - MARGIN) - button.box.width;
    return button;
}

static Button cancel_button(void)
{
    Button share = share_button();
    Button button = button_make(0, MARGIN, "Cancel");
    button.box.x = share.box.x - GAP - button.box.width;
    return button;
}

MonitorPickerAction monitor_picker_update(const ScreenMonitors *monitors, int *selected)
{
    for (int i = 0; i < monitors->count; i++) {
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) &&
            CheckCollisionPointRec(GetMousePosition(), row_box(i))) {
            *selected = i;
        }
    }
    if (IsKeyPressed(KEY_DOWN) && *selected + 1 < monitors->count) {
        ++*selected;
    } else if (IsKeyPressed(KEY_UP) && *selected > 0) {
        --*selected;
    }
    Button cancel = cancel_button();
    if (IsKeyPressed(KEY_ESCAPE) || button_clicked(&cancel)) {
        return MONITOR_PICKER_CANCEL;
    }
    Button share = share_button();
    if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER) || button_clicked(&share)) {
        return MONITOR_PICKER_SHARE;
    }
    return MONITOR_PICKER_STAY;
}

// Draws one monitor: its number on the left and its size on the right.
static void draw_row(const ScreenMonitor *monitor, int place, bool selected)
{
    Rectangle row = row_box(place);
    bool hovered = CheckCollisionPointRec(GetMousePosition(), row);
    DrawRectangleRec(row, selected ? COLOR_SELECTED : COLOR_BOX);
    DrawRectangleLinesEx(row, selected ? 2 : 1, selected || hovered ? COLOR_ACCENT : COLOR_BORDER);

    int y = (int)row.y + (ROW_HEIGHT - TEXT_SIZE) / 2;
    text_draw(TextFormat("Monitor %d%s", place + 1, monitor->main ? ", main" : ""),
              (int)row.x + GAP, y, TEXT_SIZE, COLOR_TEXT);
    const char *size = TextFormat("%d x %d", monitor->width, monitor->height);
    text_draw(size, (int)(row.x + row.width) - GAP - text_width(size, TEXT_SIZE), y, TEXT_SIZE,
              COLOR_QUIET);
}

void monitor_picker_draw(const ScreenMonitors *monitors, int selected)
{
    text_draw("Which monitor do you want to share?", MARGIN, HEADING_TOP, TEXT_SIZE, COLOR_QUIET);
    for (int i = 0; i < monitors->count; i++) {
        draw_row(&monitors->items[i], i, i == selected);
    }
    Button share = share_button();
    Button cancel = cancel_button();
    button_draw(&share, true);
    button_draw(&cancel, true);
}
