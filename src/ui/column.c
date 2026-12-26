#include "column.h"

#include "app/version.h"
#include "box.h"
#include "button.h"
#include "page.h"
#include "style.h"
#include "text.h"

#define SPACE         14
#define TOP           24
#define ROW_HEIGHT    44
#define ROW_STEP      50
#define PADDING       16
#define DOT_RADIUS    6
// The notice about a new version, above the settings.
#define NOTICE_HEIGHT 118
#define NOTICE_LINE   24
#define NOTICE_BUTTON 58

static const char *const NAMES[PAGE_COUNT] = {
    [PAGE_DEVICES] = "Devices",
    [PAGE_FILES] = "Files",
    [PAGE_SCREEN] = "Screen",
    [PAGE_SETTINGS] = "Settings",
};

static Rectangle row_box(int page)
{
    int y = page == PAGE_SETTINGS ? GetScreenHeight() - TOP - ROW_HEIGHT : TOP + page * ROW_STEP;
    return (Rectangle){SPACE, (float)y, COLUMN_WIDTH - 2 * SPACE, ROW_HEIGHT};
}

static bool can_open(const Column *column, int page)
{
    return column->connected || page == PAGE_DEVICES || page == PAGE_SETTINGS;
}

static bool is_hovered(const Column *column, int page)
{
    return can_open(column, page) && CheckCollisionPointRec(GetMousePosition(), row_box(page));
}

Page column_update(const Column *column)
{
    for (int page = 0; page < PAGE_COUNT; page++) {
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && is_hovered(column, page)) {
            return (Page)page;
        }
    }
    return column->selected;
}

static int notice_y(void)
{
    return (int)row_box(PAGE_SETTINGS).y - NOTICE_HEIGHT;
}

static Button update_button(void)
{
    return button_make(SPACE, notice_y() + NOTICE_BUTTON, "Get update");
}

bool column_update_clicked(const Column *column)
{
    Button button = update_button();
    return column->new_version[0] != '\0' && button_clicked(&button);
}

static void draw_notice(const char *version)
{
    int x = SPACE + PADDING;
    text_draw("New version", x, notice_y(), TEXT_SIZE, COLOR_TEXT);
    text_draw(version, x, notice_y() + NOTICE_LINE, TEXT_SIZE, COLOR_QUIET);
    Button button = update_button();
    button_draw(&button, true);
}

static void draw_row(const Column *column, int page)
{
    Rectangle row = row_box(page);
    int x = (int)row.x + PADDING;
    int y = (int)row.y + (ROW_HEIGHT - TEXT_SIZE) / 2;
    if (page == (int)column->selected) {
        box_fill(row, BOX_RADIUS, COLOR_FILL);
        text_draw_bold(NAMES[page], x, y, TEXT_SIZE, COLOR_TEXT);
    } else {
        if (is_hovered(column, page)) {
            box_outline(row, BOX_RADIUS, 1, COLOR_BORDER);
        }
        text_draw(NAMES[page], x, y, TEXT_SIZE, can_open(column, page) ? COLOR_TEXT : COLOR_BORDER);
    }
    if (page == PAGE_SETTINGS) {
        int right = (int)(row.x + row.width) - PADDING;
        text_draw(APP_VERSION, right - text_width(APP_VERSION, TEXT_SIZE), y, TEXT_SIZE,
                  COLOR_QUIET);
    }
    if (column->waiting[page]) {
        Vector2 dot = {row.x + row.width - PADDING, row.y + row.height / 2};
        DrawCircleV(dot, DOT_RADIUS, COLOR_ACCENT);
    }
}

void column_draw(const Column *column)
{
    DrawRectangle(0, 0, COLUMN_WIDTH, GetScreenHeight(), COLOR_BOX);
    for (int page = 0; page < PAGE_COUNT; page++) {
        draw_row(column, page);
    }
    if (column->new_version[0] != '\0') {
        draw_notice(column->new_version);
    }
}
