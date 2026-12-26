#include "column.h"

#include "box.h"
#include "page.h"
#include "style.h"
#include "text.h"

#define SPACE      14
#define TOP        24
#define ROW_HEIGHT 44
#define ROW_STEP   50
#define PADDING    16

static const char *const NAMES[PAGE_COUNT] = {
    [PAGE_DEVICES] = "Devices",
    [PAGE_FILES] = "Files",
};

static Rectangle row_box(int page)
{
    return (Rectangle){SPACE, (float)(TOP + page * ROW_STEP), COLUMN_WIDTH - 2 * SPACE, ROW_HEIGHT};
}

static bool can_open(const Column *column, int page)
{
    return column->connected || page == PAGE_DEVICES;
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
        text_draw(NAMES[page], x, y, TEXT_SIZE, can_open(column, page) ? COLOR_TEXT : COLOR_BORDER);
    }
}

void column_draw(const Column *column)
{
    DrawRectangle(0, 0, COLUMN_WIDTH, GetScreenHeight(), COLOR_BOX);
    for (int page = 0; page < PAGE_COUNT; page++) {
        draw_row(column, page);
    }
}
