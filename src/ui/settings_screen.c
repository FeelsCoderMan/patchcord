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

void settings_screen_open(SettingsScreen *screen, const Settings *settings)
{
    screen->folder = settings_save_folder(settings);
    screen->folder_state = save_folder_check(screen->folder.text);
}

static const char *folder_words(const SettingsScreen *screen)
{
    switch (screen->folder_state) {
    case SAVE_FOLDER_MISSING:
        return screen->folder.text[0] == '\0' ? "Your Downloads folder is missing"
                                              : "This folder no longer exists";
    case SAVE_FOLDER_REFUSED:
        return "Patchcord cannot save files here";
    default:
        return "New files from other devices are saved here";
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
    bool ok = screen->folder_state == SAVE_FOLDER_OK;
    text_draw(folder_words(screen), x, y + LINE_STEP, TEXT_SIZE, ok ? COLOR_QUIET : COLOR_ERROR);
    box_outline(field, BOX_RADIUS, ok ? 1 : 2, ok ? COLOR_BORDER : COLOR_ERROR);
    draw_path(screen->folder.text, field);
}
