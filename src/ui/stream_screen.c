#include "stream_screen.h"

#include "box.h"
#include "button.h"
#include "code_view.h"
#include "header.h"
#include "monitor_picker.h"
#include "page.h"
#include "style.h"
#include "text.h"
#include "text_field.h"

#include <string.h>

// Everything is in the middle of a box. These are the distances from the top of it.
#define DETAIL_TOP      38
#define CONTENT_TOP     78
#define CODE_BUTTON_TOP (CONTENT_TOP + CODE_BOX_HEIGHT + 30)
#define BUTTONS_MAX     3
// The place of the menu in the row of buttons.
#define MENU            (-1)
#define VIEWER_MARGIN   20
#define NOTE_PADDING    18
// How long the buttons of the viewer stay after the mouse moved.
#define BUTTON_SECONDS  2
#define DESKTOP_STOPPED "The desktop stopped sharing."
#define NOT_CHOSEN      "You did not choose a monitor."

static bool is_typing(StreamRequestState state)
{
    return state == STREAM_REQUEST_ASKING || state == STREAM_REQUEST_CHECKING;
}

// Tells whether our window must ask which monitor to share.
static bool is_picking(const StreamScreen *screen)
{
    return screen->screen != NULL && screen_monitors(screen->screen)->count > 1 &&
           screen_update(screen->screen) == SCREEN_CHOOSING;
}

StreamScreenMode stream_screen_mode(const StreamScreen *screen, const ConnectorStatus *status)
{
    if (is_picking(screen) && !is_typing(status->viewing.state)) {
        return STREAM_SCREEN_MONITORS;
    }
    bool viewing = status->viewing.state == STREAM_REQUEST_APPROVED && !screen->hidden;
    return viewing ? STREAM_SCREEN_VIEWER : STREAM_SCREEN_PAGE;
}

// Only one device shares at a time.
static bool can_share(const ConnectorStatus *status)
{
    return !stream_request_is_open(status->sharing.state) &&
           !stream_request_is_open(status->viewing.state);
}

typedef enum {
    ACTION_NONE,
    ACTION_SHARE,
    ACTION_STOP_SHARING,
    ACTION_TRY_CODE,
    ACTION_STOP_VIEWING,
    ACTION_OPEN_VIEWER,
} Action;

// What the page shows in one situation.
typedef struct {
    const char *headline; // With %s for the name of the other device.
    const char *no_name;  // Instead of a name that is too long.
    const char *detail;
    const Code *code; // How long the code still works. NULL if nobody must type one.
    bool has_quality; // The menu for the quality is to the left of the buttons.
    struct {
        const char *text;
        ButtonLook look;
        Action action;
    } buttons[BUTTONS_MAX]; // From left to right. The last ones may be empty.
} Content;

static Content content_for(const StreamScreen *screen, const ConnectorStatus *status)
{
    const StreamStatus *sharing = &status->sharing;
    const StreamStatus *viewing = &status->viewing;
    if (is_typing(viewing->state)) {
        const char *detail = viewing->wrong_code ? "That code is wrong. Try again."
                                                 : "Type the code it shows.";
        bool checking = viewing->state == STREAM_REQUEST_CHECKING;
        return (Content){"%s wants to share its screen",
                         "The other device",
                         checking ? "Checking the code" : detail,
                         checking ? NULL : &viewing->code,
                         false,
                         {{"View", BUTTON_MAIN, ACTION_TRY_CODE},
                          {"Reject", BUTTON_PLAIN, ACTION_STOP_VIEWING}}};
    }
    if (viewing->state == STREAM_REQUEST_APPROVED) {
        return (Content){"%s is sharing its screen",
                         "The other device",
                         "You can share yours when it stops",
                         NULL,
                         false,
                         {{"Share screen", BUTTON_PLAIN, ACTION_SHARE},
                          {"Stop", BUTTON_PLAIN, ACTION_STOP_VIEWING},
                          {"Open viewer", BUTTON_SCREEN, ACTION_OPEN_VIEWER}}};
    }
    if (sharing->state == STREAM_REQUEST_SHOWING_CODE) {
        return (Content){"Type this code on %s",
                         "the other device",
                         "It can then watch your screen.",
                         &sharing->code,
                         false,
                         {{"Cancel", BUTTON_PLAIN, ACTION_STOP_SHARING}}};
    }
    if (sharing->state == STREAM_REQUEST_APPROVED) {
        return (Content){"%s is watching your screen",
                         "The other device",
                         "You can change the quality at any time",
                         NULL,
                         true,
                         {{"Stop sharing", BUTTON_SCREEN, ACTION_STOP_SHARING}}};
    }
    if (screen->screen != NULL) {
        return (Content){"Choose a monitor",
                         "",
                         "Your desktop asks you in a dialog",
                         NULL,
                         false,
                         {{"Cancel", BUTTON_PLAIN, ACTION_STOP_SHARING}}};
    }
    return (Content){"Share your screen",
                     "",
                     "The other device can watch it, not control it",
                     NULL,
                     true,
                     {{"Share screen", BUTTON_MAIN, ACTION_SHARE}}};
}

static Rectangle page_box(void)
{
    Rectangle area = page_area();
    return (Rectangle){area.x, HEADER_BOTTOM, area.width,
                       (float)(GetScreenHeight() - MARGIN - HEADER_BOTTOM)};
}

static int button_top(const Content *content)
{
    return content->code != NULL ? CODE_BUTTON_TOP : CONTENT_TOP;
}

static int content_top(const Content *content)
{
    Rectangle box = page_box();
    return (int)(box.y + (box.height - (float)(button_top(content) + BUTTON_HEIGHT)) / 2);
}

static int row_y(const Content *content)
{
    return content_top(content) + button_top(content);
}

// Where one of the buttons or the MENU starts. All of them together are in the middle.
static int row_x(const Content *content, int place)
{
    float left = 0;
    float width = content->has_quality ? QUALITY_MENU_WIDTH : -GAP;
    for (int i = 0; i < BUTTONS_MAX && content->buttons[i].text != NULL; i++) {
        if (i == place) {
            left = width + GAP;
        }
        width += GAP + button_make(0, 0, content->buttons[i].text).box.width;
    }
    return page_center() + (int)(left - width / 2);
}

static Button content_button(const Content *content, int place)
{
    return button_with_look(
        button_make(row_x(content, place), row_y(content), content->buttons[place].text),
        content->buttons[place].look);
}

static bool is_enabled(const StreamScreen *screen, const ConnectorStatus *status, Action action)
{
    if (action == ACTION_TRY_CODE) {
        return status->viewing.state == STREAM_REQUEST_ASKING &&
               strlen(screen->digits) == CODE_LENGTH;
    }
    return action != ACTION_SHARE || can_share(status);
}

static Button back_button(void)
{
    return button_make(VIEWER_MARGIN, VIEWER_MARGIN, "Back to Patchcord");
}

static Button stop_button(void)
{
    Button back = back_button();
    return button_make((int)(back.box.x + back.box.width) + GAP, VIEWER_MARGIN, "Stop");
}

// Tells our user what happened to the stream in one direction. NULL if there is nothing to say.
static const char *notice_for(StreamRequestState state, bool sharing)
{
    switch (state) {
    case STREAM_REQUEST_REJECTED:
        return sharing ? "The other user said no." : NULL;
    case STREAM_REQUEST_STOPPED:
        return sharing ? "The other user stopped viewing." : NULL;
    case STREAM_REQUEST_CANCELLED:
        return sharing ? NULL : "The other user stopped sharing.";
    case STREAM_REQUEST_EXPIRED:
        return "The code for the screen has expired.";
    case STREAM_REQUEST_NO_TRIES:
        return "Too many wrong codes for the screen.";
    default:
        return NULL;
    }
}

static void forget_screen(StreamScreen *screen)
{
    screen_close(screen->screen);
    screen->screen = NULL;
    screen->asked = false;
}

static void start_sharing(StreamScreen *screen)
{
    screen->screen = screen_open();
    screen->monitor = 0;
    screen->notice = screen->screen != NULL ? NULL : "Your desktop cannot share the screen.";
}

static void stop_sharing(StreamScreen *screen, ConnectorThread *thread)
{
    if (screen->asked) {
        connector_thread_end_sharing(thread);
    }
    forget_screen(screen);
    screen->notice = NULL;
}

// Asks the other device as soon as our user has chosen a monitor.
static void update_screen_choice(StreamScreen *screen, const ConnectorStatus *status,
                                 ConnectorThread *thread)
{
    if (screen->screen == NULL) {
        return;
    }
    if (stream_request_is_open(status->viewing.state)) {
        stop_sharing(screen, thread);
        screen->notice = "The other user asked first.";
        return;
    }
    ScreenState state = screen_update(screen->screen);
    if (state == SCREEN_CHOOSING) {
        return;
    }
    if (state == SCREEN_CHOSEN) {
        if (!screen->asked) {
            screen->notice = NULL;
            screen->asked = connector_thread_set_quality(thread, screen->quality.quality) &&
                            connector_thread_share(thread, screen_source(screen->screen));
        }
        return;
    }
    stop_sharing(screen, thread);
    if (state == SCREEN_CANCELLED) {
        screen->notice = NOT_CHOSEN;
    } else {
        screen->notice = state == SCREEN_CLOSED ? DESKTOP_STOPPED
                                                : "Your desktop cannot share the screen.";
    }
}

static void notice_changes(StreamScreen *screen, const ConnectorStatus *status)
{
    if (screen->sharing != status->sharing.state) {
        screen->sharing = status->sharing.state;
        const char *notice = notice_for(screen->sharing, true);
        if (notice != NULL) {
            screen->notice = notice;
        }
        if (screen->sharing == STREAM_REQUEST_CANCELLED && screen->screen != NULL) {
            screen->notice = DESKTOP_STOPPED; // Our user did not do it.
        }
        if (!stream_request_is_open(screen->sharing)) {
            forget_screen(screen);
        }
    }
    if (screen->viewing != status->viewing.state) {
        screen->viewing = status->viewing.state;
        screen->notice = notice_for(screen->viewing, false);
        screen->hidden = false;
        screen->digits[0] = '\0';
        viewer_clear(&screen->viewer);
    }
}

// Gives the newest picture to the viewer. The older ones are too late.
static void take_pictures(StreamScreen *screen, ConnectorThread *thread)
{
    VideoPicture newest = {0};
    VideoPicture picture;
    while (connector_thread_next_picture(thread, &picture)) {
        video_picture_free(&newest);
        newest = picture;
    }
    // One of a stream that is already over may still have been in line.
    if (newest.width > 0 && screen->viewing == STREAM_REQUEST_APPROVED) {
        viewer_show(&screen->viewer, &newest);
    }
    video_picture_free(&newest);
}

// Tells what our user wants to do now.
static Action find_action(const StreamScreen *screen, const ConnectorStatus *status)
{
    if ((IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER)) &&
        is_enabled(screen, status, ACTION_TRY_CODE)) {
        return ACTION_TRY_CODE;
    }
    Content content = content_for(screen, status);
    for (int i = 0; i < BUTTONS_MAX && content.buttons[i].text != NULL; i++) {
        Button button = content_button(&content, i);
        Action action = content.buttons[i].action;
        if (button_clicked(&button) && is_enabled(screen, status, action)) {
            return action;
        }
    }
    return ACTION_NONE;
}

void stream_screen_set_quality(StreamScreen *screen, ConnectorThread *thread, StreamQuality quality)
{
    if (connector_thread_set_quality(thread, quality)) {
        screen->quality.quality = quality;
    }
}

// True if the mouse was only for the menu.
static bool update_quality(StreamScreen *screen, const ConnectorStatus *status,
                           ConnectorThread *thread)
{
    Content content = content_for(screen, status);
    if (!content.has_quality) {
        screen->quality.open = false;
        return false;
    }
    QualityMenu menu = screen->quality;
    bool used = quality_menu_update(&menu, row_x(&content, MENU), row_y(&content));
    screen->quality.open = menu.open;
    if (menu.quality != screen->quality.quality) {
        stream_screen_set_quality(screen, thread, menu.quality);
    }
    return used;
}

static void update_page(StreamScreen *screen, const ConnectorStatus *status,
                        ConnectorThread *thread)
{
    if (update_quality(screen, status, thread)) {
        return;
    }
    // Always there, so that a device that asks again and again cannot hold our user here.
    Button disconnect = header_disconnect_button();
    if (button_clicked(&disconnect)) {
        connector_thread_end(thread);
        return;
    }
    if (status->viewing.state == STREAM_REQUEST_ASKING) {
        text_field_edit(screen->digits, sizeof screen->digits, "0123456789");
    }
    switch (find_action(screen, status)) {
    case ACTION_NONE:
        break;
    case ACTION_SHARE:
        start_sharing(screen);
        break;
    case ACTION_STOP_SHARING:
        stop_sharing(screen, thread);
        break;
    case ACTION_TRY_CODE:
        connector_thread_try_stream_code(thread, screen->digits);
        screen->digits[0] = '\0';
        break;
    case ACTION_STOP_VIEWING:
        connector_thread_end_viewing(thread);
        break;
    case ACTION_OPEN_VIEWER:
        screen->hidden = false;
        break;
    }
}

static void update_monitors(StreamScreen *screen, ConnectorThread *thread)
{
    switch (monitor_picker_update(screen_monitors(screen->screen), &screen->monitor)) {
    case MONITOR_PICKER_STAY:
        break;
    case MONITOR_PICKER_SHARE:
        screen_choose(screen->screen, screen->monitor);
        break;
    case MONITOR_PICKER_CANCEL:
        stop_sharing(screen, thread);
        screen->notice = NOT_CHOSEN;
        break;
    }
}

static bool is_full_screen(void)
{
    return IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE);
}

static Button full_screen_button(void)
{
    Button stop = stop_button();
    return button_make((int)(stop.box.x + stop.box.width) + GAP, VIEWER_MARGIN,
                       is_full_screen() ? "Exit full screen" : "Full screen");
}

// Covers the whole monitor, or goes back. It stays a normal window without a title, so that a call
// can still share it.
static void set_full_screen(StreamScreen *screen, bool full)
{
    if (full == is_full_screen()) {
        return;
    }
    if (full) {
        screen->maximized = IsWindowMaximized();
        if (screen->maximized) {
            RestoreWindow(); // Otherwise the large size would stay as the normal one.
        }
    }
    ToggleBorderlessWindowed();
    if (!full && screen->maximized) {
        MaximizeWindow();
    }
}

static void update_viewer(StreamScreen *screen, ConnectorThread *thread)
{
    Vector2 moved = GetMouseDelta();
    if (moved.x != 0 || moved.y != 0) {
        screen->show_buttons = GetTime() + BUTTON_SECONDS;
    }
    bool visible = GetTime() < screen->show_buttons;
    Button back = back_button();
    Button stop = stop_button();
    Button full = full_screen_button();
    if ((visible && button_clicked(&full)) || (is_full_screen() && IsKeyPressed(KEY_ESCAPE))) {
        set_full_screen(screen, !is_full_screen());
    } else if (IsKeyPressed(KEY_ESCAPE) || (visible && button_clicked(&back))) {
        screen->hidden = true;
    } else if (visible && button_clicked(&stop)) {
        connector_thread_end_viewing(thread);
    }
}

void stream_screen_update(StreamScreen *screen, const ConnectorStatus *status,
                          ConnectorThread *thread, bool open)
{
    notice_changes(screen, status);
    update_screen_choice(screen, status, thread);
    take_pictures(screen, thread);
    StreamScreenMode mode = stream_screen_mode(screen, status);
    if (mode == STREAM_SCREEN_VIEWER) {
        update_viewer(screen, thread);
    } else if (open && mode == STREAM_SCREEN_MONITORS) {
        update_monitors(screen, thread);
    } else if (open) {
        update_page(screen, status, thread);
    }
    if (!open || mode != STREAM_SCREEN_PAGE) {
        screen->quality.open = false;
    }
    if (stream_screen_mode(screen, status) != STREAM_SCREEN_VIEWER) {
        set_full_screen(screen, false); // Only the viewer covers the monitor.
    }
}

void stream_screen_draw(const StreamScreen *screen, const ConnectorStatus *status, int64_t now_ms)
{
    box_fill(page_box(), BOX_RADIUS, COLOR_BOX);
    if (stream_screen_mode(screen, status) == STREAM_SCREEN_MONITORS) {
        monitor_picker_draw(screen_monitors(screen->screen), screen->monitor);
        return;
    }
    Content content = content_for(screen, status);
    int top = content_top(&content);
    page_draw_headline(content.headline, status->other.name, content.no_name, top);

    bool typing = is_typing(status->viewing.state);
    const char *detail = content.detail;
    Color color = typing && status->viewing.wrong_code ? COLOR_ERROR : COLOR_QUIET;
    if (content.code != NULL) {
        detail = TextFormat("%s %d seconds left", detail, code_seconds_left(content.code, now_ms));
        code_draw_boxes(typing ? screen->digits : content.code->digits, page_center(),
                        top + CONTENT_TOP);
    } else if (screen->notice != NULL && can_share(status) && screen->screen == NULL) {
        detail = screen->notice;
        color = COLOR_TEXT;
    }
    text_draw_centered(detail, page_center(), top + DETAIL_TOP, TEXT_SIZE, color);

    for (int i = 0; i < BUTTONS_MAX && content.buttons[i].text != NULL; i++) {
        Button button = content_button(&content, i);
        button_draw(&button, is_enabled(screen, status, content.buttons[i].action));
    }
    if (content.has_quality) {
        quality_menu_draw(&screen->quality, row_x(&content, MENU), row_y(&content));
    }
}

void stream_screen_draw_viewer(const StreamScreen *screen, const ConnectorStatus *status)
{
    viewer_draw(&screen->viewer);
    if (GetTime() < screen->show_buttons) {
        Button back = back_button();
        Button stop = stop_button();
        button_draw(&back, true);
        button_draw(&stop, true);
        Button full = full_screen_button();
        button_draw(&full, true);
    }
    if (status->receiving.state == FILE_REQUEST_ASKING) {
        // No name and no files, because others may see this window in a call.
        const char *text = "Request waiting";
        int y = GetScreenHeight() - VIEWER_MARGIN - BUTTON_HEIGHT;
        Rectangle box = {VIEWER_MARGIN, (float)y,
                         (float)(text_width(text, TEXT_SIZE) + 2 * NOTE_PADDING), BUTTON_HEIGHT};
        box_fill(box, BOX_RADIUS, COLOR_BOX);
        text_draw(text, VIEWER_MARGIN + NOTE_PADDING, y + (BUTTON_HEIGHT - TEXT_SIZE) / 2,
                  TEXT_SIZE, COLOR_TEXT);
    }
}

void stream_screen_clear(StreamScreen *screen)
{
    set_full_screen(screen, false);
    viewer_clear(&screen->viewer);
    screen_close(screen->screen);
    *screen = (StreamScreen){.quality.quality = screen->quality.quality};
}
