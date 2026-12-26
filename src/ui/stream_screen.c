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

#define NOTICE_BOTTOM   28 // Below the panels.
#define PANEL_TOP       HEADER_BOTTOM
#define PANEL_HEIGHT    230
#define CODE_SIZE       60
#define FIELD_WIDTH     170
#define FIELD_HEIGHT    50
#define FIELD_TEXT_SIZE 40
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
    if (status->sharing.state == STREAM_REQUEST_SHOWING_CODE || is_typing(status->viewing.state)) {
        return STREAM_SCREEN_CODES;
    }
    if (is_picking(screen)) {
        return STREAM_SCREEN_MONITORS;
    }
    bool viewing = status->viewing.state == STREAM_REQUEST_APPROVED && !screen->hidden;
    return viewing ? STREAM_SCREEN_VIEWER : STREAM_SCREEN_BAR;
}

static Button button_left_of(const Button *right, const char *text)
{
    Button button = button_make(0, (int)right->box.y, text);
    button.box.x = right->box.x - GAP - button.box.width;
    return button;
}

static Button button_right_of(const Button *left, const char *text)
{
    return button_make((int)(left->box.x + left->box.width) + GAP, (int)left->box.y, text);
}

// Tells whether our user is choosing a monitor, waiting for the other user, or sharing.
static bool is_sharing(const StreamScreen *screen, const ConnectorStatus *status)
{
    return screen->screen != NULL || stream_request_is_open(status->sharing.state);
}

// Only one device shares at a time.
static bool can_share(const ConnectorStatus *status)
{
    return !stream_request_is_open(status->sharing.state) &&
           !stream_request_is_open(status->viewing.state);
}

static Button share_button(const StreamScreen *screen, const ConnectorStatus *status)
{
    Button disconnect = header_disconnect_button();
    bool sharing = is_sharing(screen, status);
    Button button = button_right_of(&disconnect, sharing ? "Stop sharing" : "Share screen");
    return button_with_look(button, sharing ? BUTTON_SCREEN : BUTTON_PLAIN);
}

static Button open_button(void)
{
    Button disconnect = header_disconnect_button();
    return button_with_look(button_left_of(&disconnect, "Open viewer"), BUTTON_SCREEN);
}

static Button back_button(void)
{
    return button_make(MARGIN, MARGIN, "Back");
}

static Button stop_button(void)
{
    Button back = back_button();
    return button_make((int)(back.box.x + back.box.width) + GAP, MARGIN, "Stop");
}

// Our code is on the left, the field for the other one on the right.
static Rectangle panel_box(bool right)
{
    Rectangle area = page_area();
    float width = (area.width - 2 * GAP) / 2;
    float x = right ? area.x + width + 2 * GAP : area.x;
    return (Rectangle){x, PANEL_TOP, width, PANEL_HEIGHT};
}

static int code_top(void)
{
    return PANEL_TOP + 3 * GAP + 2 * TEXT_SIZE;
}

// At the bottom of a panel: "Cancel" or "Reject".
static Button end_button(bool right)
{
    return button_make((int)panel_box(right).x + GAP,
                       PANEL_TOP + PANEL_HEIGHT - GAP - BUTTON_HEIGHT, right ? "Reject" : "Cancel");
}

static Button view_button(void)
{
    int x = (int)panel_box(true).x + GAP + FIELD_WIDTH + GAP;
    int y = code_top() + (FIELD_HEIGHT - BUTTON_HEIGHT) / 2;
    return button_with_look(button_make(x, y, "View"), BUTTON_MAIN);
}

// Tells our user what happened to the stream in one direction. NULL if there is nothing to say.
static const char *notice_for(StreamRequestState state, bool sharing)
{
    switch (state) {
    case STREAM_REQUEST_APPROVED:
        return sharing ? "You are sharing your screen." : NULL;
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
    screen->notice = screen->screen != NULL ? "Choose a monitor in the dialog."
                                            : "Your desktop cannot share the screen.";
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
            screen->asked = connector_thread_share(thread, screen_source(screen->screen));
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

static void update_codes(StreamScreen *screen, const ConnectorStatus *status,
                         ConnectorThread *thread)
{
    // Always there, so that a device that asks again and again cannot hold our user here.
    Button disconnect = header_disconnect_button();
    if (button_clicked(&disconnect)) {
        connector_thread_end(thread);
        return;
    }
    Button cancel = end_button(false);
    if (status->sharing.state == STREAM_REQUEST_SHOWING_CODE && button_clicked(&cancel)) {
        stop_sharing(screen, thread);
    }
    Button reject = end_button(true);
    if (is_typing(status->viewing.state) && button_clicked(&reject)) {
        connector_thread_end_viewing(thread);
    }
    if (status->viewing.state != STREAM_REQUEST_ASKING) {
        return;
    }
    text_field_edit(screen->digits, sizeof screen->digits, "0123456789");
    Button view = view_button();
    bool enter = IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER);
    if (strlen(screen->digits) == CODE_LENGTH && (enter || button_clicked(&view))) {
        connector_thread_try_stream_code(thread, screen->digits);
        screen->digits[0] = '\0';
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

static void update_viewer(StreamScreen *screen, ConnectorThread *thread)
{
    Vector2 moved = GetMouseDelta();
    if (moved.x != 0 || moved.y != 0) {
        screen->show_buttons = GetTime() + BUTTON_SECONDS;
    }
    bool visible = GetTime() < screen->show_buttons;
    Button back = back_button();
    Button stop = stop_button();
    if (IsKeyPressed(KEY_ESCAPE) || (visible && button_clicked(&back))) {
        screen->hidden = true;
    } else if (visible && button_clicked(&stop)) {
        connector_thread_end_viewing(thread);
    }
}

// True if the click was for one of the buttons above the files.
static bool update_bar(StreamScreen *screen, const ConnectorStatus *status, ConnectorThread *thread)
{
    Button share = share_button(screen, status);
    if (screen_is_supported() && button_clicked(&share)) {
        if (screen->screen != NULL) {
            stop_sharing(screen, thread);
        } else if (can_share(status)) {
            start_sharing(screen);
        }
        return true;
    }
    Button open = open_button();
    if (status->viewing.state == STREAM_REQUEST_APPROVED && button_clicked(&open)) {
        screen->hidden = false;
        return true;
    }
    return false;
}

bool stream_screen_update(StreamScreen *screen, const ConnectorStatus *status,
                          ConnectorThread *thread, bool open)
{
    notice_changes(screen, status);
    update_screen_choice(screen, status, thread);
    take_pictures(screen, thread);
    StreamScreenMode mode = stream_screen_mode(screen, status);
    if (!open && mode != STREAM_SCREEN_VIEWER) {
        return true;
    }
    switch (mode) {
    case STREAM_SCREEN_CODES:
        update_codes(screen, status, thread);
        return true;
    case STREAM_SCREEN_MONITORS:
        update_monitors(screen, thread);
        return true;
    case STREAM_SCREEN_VIEWER:
        update_viewer(screen, thread);
        return true;
    default:
        return update_bar(screen, status, thread);
    }
}

void stream_screen_draw_bar(const StreamScreen *screen, const ConnectorStatus *status)
{
    if (screen_is_supported()) {
        Button share = share_button(screen, status);
        button_draw(&share, is_sharing(screen, status) || can_share(status));
    }
    if (status->viewing.state == STREAM_REQUEST_APPROVED) {
        Button open = open_button();
        button_draw(&open, true);
    }
    if (screen->notice != NULL) {
        Rectangle area = page_area();
        text_draw_centered(screen->notice, (int)(area.x + area.width / 2),
                           GetScreenHeight() - NOTICE_BOTTOM, TEXT_SIZE, COLOR_TEXT);
    }
}

static void draw_panel(bool right, const char *heading, const char *text, Color color)
{
    Rectangle box = panel_box(right);
    int x = (int)box.x + GAP;
    box_fill(box, BOX_RADIUS, COLOR_BOX);
    text_draw_bold(heading, x, PANEL_TOP + GAP, TEXT_SIZE, COLOR_TEXT);
    text_draw(text, x, PANEL_TOP + 2 * GAP + TEXT_SIZE, TEXT_SIZE, color);
    Button end = end_button(right);
    button_draw(&end, true);
}

void stream_screen_draw_codes(const StreamScreen *screen, const ConnectorStatus *status,
                              int64_t now_ms)
{
    const StreamStatus *sharing = &status->sharing;
    const StreamStatus *viewing = &status->viewing;
    if (sharing->state == STREAM_REQUEST_SHOWING_CODE) {
        draw_panel(false, "Share your screen",
                   TextFormat("Type it on the other device: %d s",
                              code_seconds_left(&sharing->code, now_ms)),
                   COLOR_QUIET);
        code_draw(&sharing->code, (int)panel_box(false).x + GAP, code_top(), CODE_SIZE);
    }
    if (viewing->state == STREAM_REQUEST_CHECKING) {
        draw_panel(true, "View the other screen", "Checking the code.", COLOR_QUIET);
    } else if (viewing->state == STREAM_REQUEST_ASKING) {
        draw_panel(true, "View the other screen",
                   TextFormat("%s %d s",
                              viewing->wrong_code ? "Wrong code. Try again:" : "Type its code:",
                              code_seconds_left(&viewing->code, now_ms)),
                   viewing->wrong_code ? COLOR_ERROR : COLOR_QUIET);
        text_field_draw(
            (Rectangle){panel_box(true).x + GAP, (float)code_top(), FIELD_WIDTH, FIELD_HEIGHT},
            screen->digits, FIELD_TEXT_SIZE);
        Button view = view_button();
        button_draw(&view, strlen(screen->digits) == CODE_LENGTH);
    }
}

void stream_screen_draw_monitors(const StreamScreen *screen)
{
    monitor_picker_draw(screen_monitors(screen->screen), screen->monitor);
}

void stream_screen_draw_viewer(const StreamScreen *screen, const ConnectorStatus *status)
{
    viewer_draw(&screen->viewer);
    if (GetTime() < screen->show_buttons) {
        Button back = back_button();
        Button stop = stop_button();
        button_draw(&back, true);
        button_draw(&stop, true);
    }
    if (status->receiving.state == FILE_REQUEST_ASKING) {
        // No name and no files, because others may see this window in a call.
        const char *text = "Request waiting";
        int y = GetScreenHeight() - MARGIN - TEXT_SIZE;
        DrawRectangle(MARGIN - GAP, y - GAP, text_width(text, TEXT_SIZE) + 2 * GAP,
                      TEXT_SIZE + 2 * GAP, COLOR_BOX);
        text_draw(text, MARGIN, y, TEXT_SIZE, COLOR_TEXT);
    }
}

void stream_screen_clear(StreamScreen *screen)
{
    viewer_clear(&screen->viewer);
    screen_close(screen->screen);
    *screen = (StreamScreen){0};
}
