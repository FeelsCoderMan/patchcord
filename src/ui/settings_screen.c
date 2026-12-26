#include "settings_screen.h"

#include "box.h"
#include "button.h"
#include "page.h"
#include "quality_menu.h"
#include "style.h"
#include "text.h"

#define BOX_TOP        112
#define BOX_HEIGHT     178
#define BOX_PADDING    24
#define LINE_STEP      26
#define FIELD_TOP      84
#define FIELD_HEIGHT   44
#define FIELD_PADDING  14
#define STATE_TOP      140
#define QUALITY_TOP    (BOX_TOP + BOX_HEIGHT + 16)
#define QUALITY_HEIGHT 96

#define NOT_SAVED "Patchcord cannot save this setting"

// Where everything about the folder is.
typedef struct {
    Rectangle box;
    int x;
    Rectangle field;
    Button choose;
    Button downloads;
} FolderBox;

static FolderBox make_folder_box(void)
{
    Rectangle page = page_area();
    FolderBox box = {.box = {page.x, BOX_TOP, page.width, BOX_HEIGHT}};
    box.x = (int)page.x + BOX_PADDING;
    int y = BOX_TOP + FIELD_TOP;
    int button_y = y + (FIELD_HEIGHT - BUTTON_HEIGHT) / 2;
    box.downloads = button_make(0, button_y, "Use Downloads");
    box.downloads.box.x = page_right(box.downloads.box.width) - BOX_PADDING;
    box.choose = button_make(0, button_y, "Choose folder");
    box.choose.box.x = box.downloads.box.x - GAP - box.choose.box.width;
    float width = box.choose.box.x - GAP - (float)box.x;
    box.field = (Rectangle){(float)box.x, (float)y, width, FIELD_HEIGHT};
    return box;
}

static bool is_downloads(const FolderChoice *folder)
{
    return folder->settings.folder.text[0] == '\0';
}

static Rectangle quality_box(void)
{
    Rectangle page = page_area();
    return (Rectangle){page.x, QUALITY_TOP, page.width, QUALITY_HEIGHT};
}

static int menu_x(void)
{
    return (int)page_right(QUALITY_MENU_WIDTH) - BOX_PADDING;
}

static int menu_y(void)
{
    return QUALITY_TOP + (QUALITY_HEIGHT - BUTTON_HEIGHT) / 2;
}

bool settings_screen_update(SettingsScreen *screen, FolderChoice *folder)
{
    Settings *settings = &folder->settings;
    QualityMenu menu = {settings->quality, screen->menu_open};
    bool used = quality_menu_update(&menu, menu_x(), menu_y());
    screen->menu_open = menu.open;
    if (menu.quality != settings->quality) {
        bool saved = settings_set_quality(settings, menu.quality, folder->settings_folder.text);
        screen->not_saved = !saved;
        return saved;
    }
    if (used) {
        return false;
    }
    FolderBox box = make_folder_box();
    if (button_clicked(&box.choose)) {
        folder_choice_ask(folder, GetWindowHandle());
    } else if (!is_downloads(folder) && button_clicked(&box.downloads)) {
        folder_choice_set(folder, "");
    }
    return false;
}

// Tells why the last choice did not work. NULL if it did.
static const char *problem_words(FolderProblem problem)
{
    switch (problem) {
    case FOLDER_PROBLEM_NO_DIALOG:
        return "The dialog did not open";
    case FOLDER_PROBLEM_REFUSED:
        return "Patchcord cannot save files in that folder. Choose another one";
    case FOLDER_PROBLEM_NOT_SAVED:
        return NOT_SAVED;
    default:
        return NULL;
    }
}

static const char *state_words(const FolderChoice *folder)
{
    switch (folder->state) {
    case SAVE_FOLDER_MISSING:
        return is_downloads(folder) ? "Your Downloads folder is missing. Choose another one"
                                    : "This folder no longer exists. Choose another one";
    case SAVE_FOLDER_REFUSED:
        return "Patchcord cannot save files here. Choose another one";
    default:
        return "Patchcord can save files here";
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

static void draw_folder(const FolderChoice *folder)
{
    FolderBox box = make_folder_box();
    bool ok = folder->state == SAVE_FOLDER_OK;
    int y = BOX_TOP + BOX_PADDING;
    box_fill(box.box, BOX_RADIUS, COLOR_BOX);
    text_draw_bold("Folder for received files", box.x, y, TEXT_SIZE, COLOR_TEXT);
    text_draw("New files from other devices are saved here", box.x, y + LINE_STEP, TEXT_SIZE,
              COLOR_QUIET);
    box_outline(box.field, BOX_RADIUS, ok ? 1 : 2, ok ? COLOR_BORDER : COLOR_ERROR);
    draw_path(folder->folder.text, box.field);
    Button choose = button_with_look(box.choose, ok ? BUTTON_PLAIN : BUTTON_MAIN);
    button_draw(&choose, true);
    button_draw(&box.downloads, !is_downloads(folder));
    const char *problem = problem_words(folder->problem);
    text_draw(problem != NULL ? problem : state_words(folder), box.x, BOX_TOP + STATE_TOP,
              TEXT_SIZE, ok && problem == NULL ? COLOR_QUIET : COLOR_ERROR);
}

static void draw_quality(const SettingsScreen *screen, StreamQuality quality)
{
    Rectangle box = quality_box();
    int x = (int)box.x + BOX_PADDING;
    int y = QUALITY_TOP + BOX_PADDING;
    box_fill(box, BOX_RADIUS, COLOR_BOX);
    text_draw_bold("Stream quality", x, y, TEXT_SIZE, COLOR_TEXT);
    text_draw(screen->not_saved ? NOT_SAVED : "Screen can change it until Patchcord closes", x,
              y + LINE_STEP, TEXT_SIZE, screen->not_saved ? COLOR_ERROR : COLOR_QUIET);
    QualityMenu menu = {quality, screen->menu_open};
    quality_menu_draw(&menu, menu_x(), menu_y());
}

void settings_screen_draw(const SettingsScreen *screen, const FolderChoice *folder)
{
    text_draw("Settings", (int)page_area().x, MARGIN, HEADING_SIZE, COLOR_TEXT);
    draw_folder(folder);
    draw_quality(screen, folder->settings.quality);
}
