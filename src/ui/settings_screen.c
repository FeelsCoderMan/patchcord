#include "settings_screen.h"

#include "box.h"
#include "page.h"
#include "style.h"
#include "text.h"

#define BOX_TOP       112
#define BOX_HEIGHT    152
#define BOX_PADDING   24
#define LINE_STEP     26
#define FIELD_TOP     84
#define FIELD_HEIGHT  44
#define FIELD_PADDING 14

void settings_screen_open(SettingsScreen *screen)
{
    if (!path_downloads(&screen->folder)) {
        screen->folder.text[0] = '\0';
    }
}

// A path that is too long loses its start, because its end tells which folder it is.
static void draw_path(const char *path, Rectangle field)
{
    int width = (int)field.width - 2 * FIELD_PADDING;
    int hidden = text_width(path, TEXT_SIZE) - width;
    int x = (int)field.x + FIELD_PADDING;
    BeginScissorMode(x, (int)field.y, width, (int)field.height);
    text_draw(path, hidden > 0 ? x - hidden : x, (int)field.y + (FIELD_HEIGHT - TEXT_SIZE) / 2,
              TEXT_SIZE, COLOR_TEXT);
    EndScissorMode();
}

void settings_screen_draw(const SettingsScreen *screen)
{
    Rectangle page = page_area();
    text_draw("Settings", (int)page.x, MARGIN, HEADING_SIZE, COLOR_TEXT);

    box_fill((Rectangle){page.x, BOX_TOP, page.width, BOX_HEIGHT}, BOX_RADIUS, COLOR_BOX);
    int x = (int)page.x + BOX_PADDING;
    int y = BOX_TOP + BOX_PADDING;
    text_draw_bold("Folder for received files", x, y, TEXT_SIZE, COLOR_TEXT);
    Rectangle field = {(float)x, BOX_TOP + FIELD_TOP, page.width - 2 * BOX_PADDING, FIELD_HEIGHT};
    if (screen->folder.text[0] == '\0') {
        text_draw("Your Downloads folder is missing, so files cannot be saved", x, y + LINE_STEP,
                  TEXT_SIZE, COLOR_ERROR);
        box_outline(field, BOX_RADIUS, 2, COLOR_ERROR);
        return;
    }
    text_draw("New files from other devices are saved here", x, y + LINE_STEP, TEXT_SIZE,
              COLOR_QUIET);
    box_outline(field, BOX_RADIUS, 1, COLOR_BORDER);
    draw_path(screen->folder.text, field);
}
