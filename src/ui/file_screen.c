#include "file_screen.h"

#include "box.h"

#include "code_view.h"
#include "file_list.h"
#include "platform/path.h"
#include "style.h"
#include "text.h"
#include "text_field.h"

#include <string.h>

#define DEVICE_TOP      95
#define PANEL_TOP       130
#define CODE_SIZE       60
#define FIELD_WIDTH     200
#define FIELD_HEIGHT    50
#define FIELD_TEXT_SIZE 40
#define BAR_HEIGHT      12
#define BAR_RADIUS      (BAR_HEIGHT / 2.0F)
#define PERCENT         100

// Where everything is in one half of the window.
typedef struct {
    Rectangle box;
    int x;
    int heading_y;
    int text_y;
    int code_y;
    int button_y;
    Rectangle list;
} Panel;

// How much room a code or the progress takes above the list.
static int height_above_list(FileRequestState state, FileRequestState with_code)
{
    if (state == with_code) {
        return CODE_SIZE + GAP;
    }
    return state == FILE_REQUEST_APPROVED ? BAR_HEIGHT + GAP : 0;
}

// Makes the left or the right half. The list starts lower if something is above it.
static Panel make_panel(bool right, int above_list)
{
    float width = (float)(GetScreenWidth() - 2 * MARGIN - 2 * GAP) / 2;
    float height = (float)(GetScreenHeight() - PANEL_TOP - MARGIN);
    Panel panel = {.box = {MARGIN, PANEL_TOP, width, height}};
    if (right) {
        panel.box.x += width + 2 * GAP;
    }
    panel.x = (int)panel.box.x + GAP;
    panel.heading_y = PANEL_TOP + GAP;
    panel.text_y = panel.heading_y + TEXT_SIZE + GAP;
    panel.code_y = panel.text_y + TEXT_SIZE + GAP;
    panel.button_y = GetScreenHeight() - MARGIN - GAP - BUTTON_HEIGHT;
    int list_y = panel.code_y + above_list;
    panel.list = (Rectangle){(float)panel.x, (float)list_y, width - 2 * GAP,
                             (float)(panel.button_y - GAP - list_y)};
    return panel;
}

static Panel sending_panel(const ConnectorStatus *status)
{
    return make_panel(false, height_above_list(status->sending.state, FILE_REQUEST_SHOWING_CODE));
}

static Panel receiving_panel(const ConnectorStatus *status)
{
    return make_panel(true, height_above_list(status->receiving.state, FILE_REQUEST_ASKING));
}

Button file_screen_disconnect_button(void)
{
    Button button = button_make(0, MARGIN, "Disconnect");
    button.box.x = (float)(GetScreenWidth() - MARGIN) - button.box.width;
    return button;
}

// The main button at the bottom of a panel.
static Button first_button(const Panel *panel, const char *text)
{
    return button_make(panel->x, panel->button_y, text);
}

// The button to the right of the main one.
static Button second_button(const Button *first, const char *text)
{
    return button_make((int)(first->box.x + first->box.width) + GAP, (int)first->box.y, text);
}

static Button accept_button(const Panel *panel)
{
    int y = panel->code_y + (FIELD_HEIGHT - BUTTON_HEIGHT) / 2;
    return button_with_look(button_make(panel->x + FIELD_WIDTH + GAP, y, "Accept"), BUTTON_MAIN);
}

// Tells whether our user can choose files now, because no request goes on.
static bool can_choose(FileRequestState state)
{
    return state == FILE_REQUEST_NONE || state > FILE_REQUEST_APPROVED;
}

static bool can_cancel(FileRequestState state)
{
    return state == FILE_REQUEST_LISTING || state == FILE_REQUEST_SHOWING_CODE ||
           state == FILE_REQUEST_APPROVED;
}

// Tells whether the list of the other device is worth showing.
static bool shows_offer(FileRequestState state)
{
    return state >= FILE_REQUEST_ASKING && state <= FILE_REQUEST_DONE;
}

// Adds a dropped file. False for folders, and for names that are too long.
static bool choose_file(FileScreen *screen, const char *path)
{
    FileEntry file;
    file.path = path;
    return path_file_size(path, &file.size) && file_name_clean(file.name, path_file_name(path)) &&
           file_batch_add(&screen->chosen, &file);
}

static void take_dropped_files(FileScreen *screen, bool allowed)
{
    if (!IsFileDropped()) {
        return;
    }
    FilePathList dropped = LoadDroppedFiles();
    if (allowed) {
        screen->skipped = 0;
        for (unsigned i = 0; i < dropped.count; i++) {
            screen->skipped += choose_file(screen, dropped.paths[i]) ? 0 : 1;
        }
    }
    UnloadDroppedFiles(dropped);
}

static void update_sending(FileScreen *screen, const ConnectorStatus *status,
                           ConnectorThread *thread)
{
    FileRequestState state = status->sending.state;
    Panel panel = sending_panel(status);
    take_dropped_files(screen, can_choose(state));
    file_list_update(&screen->chosen_row, &screen->chosen, panel.list);
    if (can_cancel(state)) {
        Button cancel = first_button(&panel, "Cancel");
        if (button_clicked(&cancel)) {
            connector_thread_end_sending(thread);
        }
        return;
    }
    Button send = first_button(&panel, "Send");
    Button clear = second_button(&send, "Clear");
    if (!can_choose(state) || screen->chosen.count == 0) {
        return;
    }
    if (button_clicked(&send)) {
        screen->skipped = 0; // From now on, the text tells how sending goes.
        // The window keeps its own list to show it.
        FileBatch copy = {0};
        if (!file_batch_copy(&copy, &screen->chosen) ||
            !connector_thread_send_files(thread, &copy)) {
            file_batch_clear(&copy);
        }
    } else if (button_clicked(&clear)) {
        file_batch_clear(&screen->chosen);
        screen->skipped = 0;
    }
}

// Takes the newest list of the other device. A code typed for an older one is dropped.
static void take_offer(FileScreen *screen, ConnectorThread *thread)
{
    FileBatch list;
    while (connector_thread_next_list(thread, &list)) {
        file_batch_clear(&screen->offered);
        screen->offered = list;
        screen->offered_row = 0;
        screen->digits[0] = '\0';
    }
}

static void update_receiving(FileScreen *screen, const ConnectorStatus *status,
                             ConnectorThread *thread)
{
    take_offer(screen, thread);
    Panel panel = receiving_panel(status);
    file_list_update(&screen->offered_row, &screen->offered, panel.list);
    if (status->receiving.state == FILE_REQUEST_APPROVED) {
        Button stop = first_button(&panel, "Stop");
        if (button_clicked(&stop)) {
            connector_thread_end_receiving(thread);
        }
    }
    if (status->receiving.state != FILE_REQUEST_ASKING) {
        screen->digits[0] = '\0';
        return;
    }
    text_field_edit(screen->digits, sizeof screen->digits, "0123456789");
    Button accept = accept_button(&panel);
    Button reject = first_button(&panel, "Reject");
    bool enter = IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER);
    if (strlen(screen->digits) == CODE_LENGTH && (enter || button_clicked(&accept))) {
        FileBatchDigest seen = file_batch_digest(&screen->offered);
        connector_thread_try_file_code(thread, screen->digits, &seen);
        screen->digits[0] = '\0';
    } else if (button_clicked(&reject)) {
        connector_thread_end_receiving(thread);
    }
}

void file_screen_update(FileScreen *screen, const ConnectorStatus *status, ConnectorThread *thread)
{
    update_sending(screen, status, thread);
    update_receiving(screen, status, thread);
    Button disconnect = file_screen_disconnect_button();
    if (button_clicked(&disconnect)) {
        connector_thread_end(thread);
    }
}

void file_screen_clear(FileScreen *screen)
{
    file_batch_clear(&screen->chosen);
    file_batch_clear(&screen->offered);
    *screen = (FileScreen){0};
}

// Tells why a request is over. NULL if it is not.
static const char *ending(const FileStatus *files, bool sending)
{
    switch (files->state) {
    case FILE_REQUEST_DONE:
        if (files->failed > 0) {
            return TextFormat("Done. Files that failed: %zu", files->failed);
        }
        return sending ? "All files were sent." : "All files are in Downloads.";
    case FILE_REQUEST_FAILED:
        return sending ? "The other device cannot save them." : "Cannot save files in Downloads.";
    case FILE_REQUEST_REJECTED:
        return sending ? "The other user said no." : "You rejected the files.";
    case FILE_REQUEST_STOPPED:
        return sending ? "The other user stopped it." : "You stopped it.";
    case FILE_REQUEST_CANCELLED:
        return sending ? "You cancelled it." : "The other user cancelled it.";
    case FILE_REQUEST_EXPIRED:
        return "The code has expired.";
    case FILE_REQUEST_NO_TRIES:
        return "Too many wrong codes.";
    default:
        return NULL;
    }
}

// Tells how many files there are: "3 files, 1.5 MB".
static const char *summary(const FileBatch *batch)
{
    SizeText total = size_to_text(file_batch_total(batch));
    return TextFormat("%zu %s, %s", batch->count, batch->count == 1 ? "file" : "files", total.text);
}

static void draw_panel(const Panel *panel, const char *heading, const char *text, Color color)
{
    box_fill(panel->box, BOX_RADIUS, COLOR_BOX);
    text_draw_bold(heading, panel->x, panel->heading_y, TEXT_SIZE, COLOR_TEXT);
    text_draw(text, panel->x, panel->text_y, TEXT_SIZE, color);
}

// From 0 to 1. Files that are all empty count as done.
static float part_done(const FileStatus *files)
{
    return files->total_size == 0 ? 1 : (float)((double)files->moved / (double)files->total_size);
}

// Tells how far it is: "45% of 1.5 GB".
static const char *progress(const char *what, const FileStatus *files)
{
    SizeText total = size_to_text(files->total_size);
    return TextFormat("%s: %d%% of %s", what, (int)(part_done(files) * PERCENT), total.text);
}

static void draw_bar(const Panel *panel, const FileStatus *files)
{
    Rectangle bar = {(float)panel->x, (float)panel->code_y, panel->list.width, BAR_HEIGHT};
    box_fill(bar, BAR_RADIUS, COLOR_FILL);
    bar.width *= part_done(files);
    box_fill(bar, BAR_RADIUS, COLOR_ACCENT);
}

static const char *sending_text(const FileScreen *screen, const FileStatus *files, int64_t now_ms)
{
    const char *why = ending(files, true);
    if (files->state == FILE_REQUEST_LISTING) {
        return "Sending the list.";
    }
    if (files->state == FILE_REQUEST_SHOWING_CODE) {
        return TextFormat("Type it on the other device: %d s",
                          code_seconds_left(&files->code, now_ms));
    }
    if (files->state == FILE_REQUEST_APPROVED) {
        return progress("Sending", files);
    }
    if (screen->skipped > 0) {
        return TextFormat("Skipped, not a normal file: %zu", screen->skipped);
    }
    return why != NULL ? why : "Drop files here to send them.";
}

static void draw_sending(const FileScreen *screen, const ConnectorStatus *status, int64_t now_ms)
{
    const FileStatus *files = &status->sending;
    Panel panel = sending_panel(status);
    bool any = screen->chosen.count > 0;
    draw_panel(&panel, any ? TextFormat("Send %s", summary(&screen->chosen)) : "Send files",
               sending_text(screen, files, now_ms), COLOR_QUIET);
    file_list_draw(screen->chosen_row, &screen->chosen, panel.list);
    if (files->state == FILE_REQUEST_SHOWING_CODE) {
        code_draw(&files->code, panel.x, panel.code_y, CODE_SIZE);
    } else if (files->state == FILE_REQUEST_APPROVED) {
        draw_bar(&panel, files);
    }
    if (can_cancel(files->state)) {
        Button cancel = first_button(&panel, "Cancel");
        button_draw(&cancel, true);
    } else if (can_choose(files->state)) {
        Button send = first_button(&panel, "Send");
        Button clear = second_button(&send, "Clear");
        send.look = BUTTON_MAIN;
        button_draw(&send, any);
        button_draw(&clear, any);
    }
}

static const char *receiving_text(const FileStatus *files, int64_t now_ms)
{
    const char *why = ending(files, false);
    switch (files->state) {
    case FILE_REQUEST_ASKING:
        return TextFormat("%s %d s",
                          files->wrong_code ? "Wrong code. Try again:" : "Type its code:",
                          code_seconds_left(&files->code, now_ms));
    case FILE_REQUEST_CHECKING:
        return "Checking the code.";
    case FILE_REQUEST_APPROVED:
        return progress("Receiving", files);
    default:
        return why != NULL ? why : "Nothing to receive.";
    }
}

static void draw_receiving(const FileScreen *screen, const ConnectorStatus *status, int64_t now_ms)
{
    const FileStatus *files = &status->receiving;
    Panel panel = receiving_panel(status);
    bool offer = shows_offer(files->state);
    draw_panel(&panel,
               offer ? TextFormat("Receive %s", summary(&screen->offered)) : "Receive files",
               receiving_text(files, now_ms), files->wrong_code ? COLOR_ERROR : COLOR_QUIET);
    if (offer) {
        file_list_draw(screen->offered_row, &screen->offered, panel.list);
    }
    if (files->state == FILE_REQUEST_ASKING) {
        text_field_draw((Rectangle){(float)panel.x, (float)panel.code_y, FIELD_WIDTH, FIELD_HEIGHT},
                        screen->digits, FIELD_TEXT_SIZE);
        Button accept = accept_button(&panel);
        Button reject = first_button(&panel, "Reject");
        button_draw(&accept, strlen(screen->digits) == CODE_LENGTH);
        button_draw(&reject, true);
    } else if (files->state == FILE_REQUEST_APPROVED) {
        draw_bar(&panel, files);
        Button stop = first_button(&panel, "Stop");
        button_draw(&stop, true);
    }
}

void file_screen_draw(const FileScreen *screen, const ConnectorStatus *status, int64_t now_ms)
{
    Button disconnect = file_screen_disconnect_button();
    button_draw(&disconnect, true);
    NetIpText ip = net_ip_to_text(status->other.address.ip);
    text_draw(TextFormat("Connected to %s  (%s)", status->other.name, ip.text), MARGIN, DEVICE_TOP,
              TEXT_SIZE, COLOR_QUIET);
    draw_sending(screen, status, now_ms);
    draw_receiving(screen, status, now_ms);
}
