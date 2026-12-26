#include "file_screen.h"

#include "box.h"
#include "code_view.h"
#include "file_list.h"
#include "header.h"
#include "page.h"
#include "platform/clock.h"
#include "platform/path.h"
#include "style.h"
#include "text.h"
#include "text_field.h"

#include <string.h>

#define PANEL_GAP      20
#define PADDING        24
#define HEADING_Y      24
#define TEXT_Y         50
#define CONTENT_Y      84
#define CONTENT_GAP    14 // Between a code or the progress and the list.
#define BUTTON_PADDING 20
#define CODE_SIZE      48
#define BAR_HEIGHT     12
#define BAR_RADIUS     (BAR_HEIGHT / 2.0F)
#define PERCENT        100
#define MINUTE         60 // In seconds.
#define HOUR           (60 * MINUTE)
#define SECONDS_STEP   5 // Shorter steps would only be a guess.
#define CHOOSE_FILES   "Choose files"
#define CHOOSE_FOLDER  "Choose folder"
#define LINE_STEP      26

// Where everything is in one half of the page.
typedef struct {
    Rectangle box;
    int x;
    int width; // Without the padding.
    int content_y;
    int button_y;
    Rectangle list;
} Panel;

// How much room a code or the progress takes above the list.
static int height_above_list(FileRequestState state, FileRequestState with_code)
{
    if (state == with_code) {
        return CODE_SMALL_BOX_HEIGHT + CONTENT_GAP;
    }
    return state == FILE_REQUEST_APPROVED ? BAR_HEIGHT + CONTENT_GAP : 0;
}

// Makes the left or the right half. The list starts lower if something is above it.
static Panel make_panel(bool right, int above_list)
{
    Rectangle area = page_area();
    float width = (area.width - PANEL_GAP) / 2;
    float x = right ? area.x + width + PANEL_GAP : area.x;
    int bottom = GetScreenHeight() - MARGIN;
    Panel panel = {.box = {x, HEADER_BOTTOM, width, (float)(bottom - HEADER_BOTTOM)}};
    panel.x = (int)x + PADDING;
    panel.width = (int)width - 2 * PADDING;
    panel.content_y = HEADER_BOTTOM + CONTENT_Y;
    panel.button_y = bottom - BUTTON_PADDING - BUTTON_HEIGHT;
    int list_y = panel.content_y + above_list;
    panel.list = (Rectangle){(float)panel.x, (float)list_y, (float)panel.width,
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

// Tells whether our user can choose files now, because no request goes on.
static bool can_choose(FileRequestState state)
{
    return state == FILE_REQUEST_NONE || state > FILE_REQUEST_APPROVED;
}

// Tells whether the files that are chosen now are those of the last request.
static bool is_same_batch(const FileScreen *screen, const FileStatus *files)
{
    return !screen->changed && screen->chosen.count > 0 && files->state != FILE_REQUEST_NONE;
}

// Tells whether every chosen file has already arrived.
static bool is_all_sent(const FileScreen *screen, const FileStatus *files)
{
    return is_same_batch(screen, files) && files->state == FILE_REQUEST_DONE && files->failed == 0;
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

// Adds a file. False for folders, and for names that are too long.
static bool choose_file(FileScreen *screen, const char *path)
{
    FileEntry file;
    file.path = path;
    return path_file_size(path, &file.size) && file_name_clean(file.name, path_file_name(path)) &&
           file_batch_add(&screen->chosen, &file);
}

// Adds files to the list. Those that already arrived make room for them.
static void choose_files(FileScreen *screen, const FileStatus *files, char *const *paths,
                         size_t count)
{
    if (is_all_sent(screen, files)) {
        file_batch_clear(&screen->chosen);
    }
    screen->skipped = 0;
    screen->no_dialog = false;
    screen->changed = true;
    for (size_t i = 0; i < count; i++) {
        screen->skipped += choose_file(screen, paths[i]) ? 0 : 1;
    }
}

static void take_dropped_files(FileScreen *screen, const FileStatus *files)
{
    if (!IsFileDropped()) {
        return;
    }
    FilePathList dropped = LoadDroppedFiles();
    if (can_choose(files->state)) {
        choose_files(screen, files, dropped.paths, dropped.count);
    }
    UnloadDroppedFiles(dropped);
}

static void close_dialog(FileScreen *screen)
{
    file_dialog_close(screen->dialog);
    screen->dialog = NULL;
}

// Takes what the user chose in the dialog. During a request, it waits there.
static void update_dialog(FileScreen *screen, const FileStatus *files)
{
    if (screen->dialog == NULL || !can_choose(files->state)) {
        return;
    }
    FileDialogState state = file_dialog_update(screen->dialog);
    if (state == FILE_DIALOG_OPEN) {
        return;
    }
    if (state == FILE_DIALOG_CHOSEN) {
        const PathList *paths = file_dialog_paths(screen->dialog);
        choose_files(screen, files, paths->items, paths->count);
    }
    screen->no_dialog = state == FILE_DIALOG_FAILED;
    close_dialog(screen);
}

// The button that opens the dialog. In an empty panel, it is in the middle.
static Button choose_button(const FileScreen *screen, const Panel *panel)
{
    if (screen->chosen.count > 0) {
        return first_button(panel, CHOOSE_FILES);
    }
    int bottom = panel->button_y + BUTTON_HEIGHT;
    Button button = button_make(0, (panel->content_y + bottom) / 2, CHOOSE_FILES);
    button.box.x = (float)panel->x + ((float)panel->width - button.box.width) / 2;
    return button;
}

static void update_sending(FileScreen *screen, const ConnectorStatus *status,
                           ConnectorThread *thread)
{
    FileRequestState state = status->sending.state;
    Panel panel = sending_panel(status);
    take_dropped_files(screen, &status->sending);
    update_dialog(screen, &status->sending);
    file_list_update(&screen->chosen_row, &screen->chosen, panel.list);
    if (can_cancel(state)) {
        Button cancel = first_button(&panel, "Cancel");
        if (button_clicked(&cancel)) {
            connector_thread_end_sending(thread);
        }
        return;
    }
    if (!can_choose(state)) {
        return;
    }
    if (screen->chosen.count == 0 || is_all_sent(screen, &status->sending)) {
        Button choose = choose_button(screen, &panel);
        if (screen->dialog == NULL && button_clicked(&choose)) {
            screen->dialog = file_dialog_open(GetWindowHandle(), FILE_DIALOG_FILES);
            screen->no_dialog = screen->dialog == NULL;
        }
        return;
    }
    Button send = first_button(&panel, "Send");
    Button clear = second_button(&send, "Clear");
    if (button_clicked(&send)) {
        screen->skipped = 0; // From now on, the text tells how sending goes.
        // The window keeps its own list to show it.
        FileBatch copy = {0};
        if (!file_batch_copy(&copy, &screen->chosen) ||
            !connector_thread_send_files(thread, &copy)) {
            file_batch_clear(&copy);
        } else {
            screen->changed = false;
        }
    } else if (button_clicked(&clear)) {
        file_batch_clear(&screen->chosen);
        screen->skipped = 0;
        screen->changed = true;
    }
}

// Takes the newest list of the other device. A code typed for an older one is dropped.
static void take_offer(FileScreen *screen, ConnectorThread *thread, FolderChoice *folder)
{
    FileBatch list;
    while (connector_thread_next_list(thread, &list)) {
        file_batch_clear(&screen->offered);
        screen->offered = list;
        screen->offered_row = 0;
        screen->digits[0] = '\0';
        screen->accepting = false;
        folder_choice_refresh(folder); // It may be gone since the last time.
    }
}

// Lets the user choose another folder, because the files cannot be saved in the old one.
static void update_missing_folder(FileScreen *screen, const Panel *panel, ConnectorThread *thread,
                                  FolderChoice *folder)
{
    Button choose = first_button(panel, CHOOSE_FOLDER);
    Button reject = second_button(&choose, "Reject");
    if (button_clicked(&choose)) {
        screen->accepting = false; // Our user accepts again after seeing the new folder.
        folder_choice_ask(folder, GetWindowHandle());
    } else if (button_clicked(&reject)) {
        connector_thread_end_receiving(thread);
    }
}

// Goes on after the last check of the folder. If it failed, the code stays until there is another
// folder.
static void finish_accepting(FileScreen *screen, ConnectorThread *thread,
                             const FolderChoice *folder)
{
    if (!screen->accepting || folder_choice_is_checking(folder)) {
        return;
    }
    screen->accepting = false;
    if (folder->state != SAVE_FOLDER_OK) {
        return;
    }
    FileBatchDigest seen = file_batch_digest(&screen->offered);
    connector_thread_try_file_code(thread, screen->digits, &seen, &folder->folder);
    screen->saved_in = folder->folder;
    screen->digits[0] = '\0';
}

static void update_receiving(FileScreen *screen, const ConnectorStatus *status,
                             ConnectorThread *thread, FolderChoice *folder)
{
    take_offer(screen, thread, folder);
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
        screen->accepting = false;
        return;
    }
    finish_accepting(screen, thread, folder);
    if (folder->state != SAVE_FOLDER_OK) {
        update_missing_folder(screen, &panel, thread, folder);
        return;
    }
    if (screen->accepting) {
        return;
    }
    text_field_edit(screen->digits, sizeof screen->digits, "0123456789");
    Button accept = first_button(&panel, "Accept");
    Button reject = second_button(&accept, "Reject");
    bool enter = IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER);
    if (strlen(screen->digits) == CODE_LENGTH && (enter || button_clicked(&accept))) {
        screen->accepting = true;
        folder_choice_refresh(folder);
    } else if (button_clicked(&reject)) {
        connector_thread_end_receiving(thread);
    }
}

static void measure(TransferTime *transfer, const FileStatus *files)
{
    if (files->state != FILE_REQUEST_APPROVED || files->number != transfer->number) {
        *transfer = (TransferTime){.number = files->number};
    }
    if (files->state == FILE_REQUEST_APPROVED) {
        time_left_update(&transfer->time, files->moved - files->skipped, clock_now_ms());
    }
}

void file_screen_update(FileScreen *screen, const ConnectorStatus *status, ConnectorThread *thread,
                        FolderChoice *folder)
{
    measure(&screen->sending_time, &status->sending);
    measure(&screen->receiving_time, &status->receiving);
    update_sending(screen, status, thread);
    update_receiving(screen, status, thread, folder);
    Button disconnect = header_disconnect_button();
    if (button_clicked(&disconnect)) {
        connector_thread_end(thread);
    }
}

void file_screen_clear(FileScreen *screen)
{
    close_dialog(screen);
    if (IsFileDropped()) {
        UnloadDroppedFiles(LoadDroppedFiles()); // Not for the next device.
    }
    file_batch_clear(&screen->chosen);
    file_batch_clear(&screen->offered);
    *screen = (FileScreen){0};
}

// The same thing in two lengths. The short one is for a small window or a long name.
static const char *fitting(const char *text, const char *short_text, int width)
{
    return text_width_bold(text, TEXT_SIZE) <= width ? text : short_text;
}

// Tells why a request is over. NULL if it is not, or if there is nothing to say. What depends on
// the folder is in receiving_ending.
static const char *ending(const FileStatus *files, bool sending)
{
    switch (files->state) {
    case FILE_REQUEST_DONE:
        if (files->failed > 0) {
            return TextFormat("Files that failed: %zu", files->failed);
        }
        return "The other device has them";
    case FILE_REQUEST_FAILED:
        return "The other device cannot save them";
    case FILE_REQUEST_REJECTED:
        return sending ? "The other user said no" : "You rejected the files";
    case FILE_REQUEST_STOPPED:
        return sending ? "The other user stopped it" : "You stopped it";
    case FILE_REQUEST_CANCELLED:
        return sending ? "You cancelled it" : "The other user cancelled it";
    case FILE_REQUEST_EXPIRED:
        return "The code has expired";
    case FILE_REQUEST_NO_TRIES:
        return "Too many wrong codes";
    default:
        return NULL;
    }
}

// What a panel says at its top.
typedef struct {
    const char *heading;
    const char *text;
    bool is_problem;
} Words;

static const char *files_word(size_t count)
{
    return count == 1 ? "file" : "files";
}

static void draw_panel(const Panel *panel, const Words *words)
{
    box_fill(panel->box, BOX_RADIUS, COLOR_BOX);
    text_draw_cut(words->heading, panel->x, HEADER_BOTTOM + HEADING_Y, panel->width, COLOR_TEXT);
    text_draw(words->text, panel->x, HEADER_BOTTOM + TEXT_Y, TEXT_SIZE,
              words->is_problem ? COLOR_ERROR : COLOR_QUIET);
}

// From 0 to 1. Files that are all empty count as done.
static float part_done(const FileStatus *files)
{
    return files->total_size == 0 ? 1 : (float)((double)files->moved / (double)files->total_size);
}

static const char *time_text(int seconds)
{
    if (seconds <= SECONDS_STEP) {
        return "a few seconds left";
    }
    int rounded = (seconds + SECONDS_STEP - 1) / SECONDS_STEP * SECONDS_STEP;
    if (rounded < MINUTE) {
        return TextFormat("about %d seconds left", rounded);
    }
    if (seconds >= 2 * HOUR) {
        return TextFormat("about %d hours left", (seconds + HOUR / 2) / HOUR);
    }
    int minutes = (seconds + MINUTE - 1) / MINUTE;
    return TextFormat("about %d minute%s left", minutes, minutes == 1 ? "" : "s");
}

// Tells how far it is: "45% of 1.5 GB, about 20 seconds left".
static const char *progress(const FileStatus *files, const TransferTime *transfer, int width)
{
    SizeText total = size_to_text(files->total_size);
    int percent = (int)(part_done(files) * PERCENT);
    int seconds = time_left_seconds(&transfer->time, files->total_size - files->moved);
    if (seconds == TIME_LEFT_UNKNOWN) {
        return TextFormat("%d%% of %s", percent, total.text);
    }
    const char *time = time_text(seconds);
    return fitting(TextFormat("%d%% of %s, %s", percent, total.text, time),
                   TextFormat("%d%%, %s", percent, time), width);
}

static void draw_bar(const Panel *panel, const FileStatus *files)
{
    Rectangle bar = {(float)panel->x, (float)panel->content_y, (float)panel->width, BAR_HEIGHT};
    box_fill(bar, BAR_RADIUS, COLOR_FILL);
    bar.width *= part_done(files);
    box_fill(bar, BAR_RADIUS, COLOR_ACCENT);
}

// "3 files were sent", or "2 of 3 files were sent".
static const char *result(const FileStatus *files, const char *what)
{
    const char *word = files_word(files->count);
    if (files->failed == 0) {
        return TextFormat("%zu %s %s", files->count, word, what);
    }
    return TextFormat("%zu of %zu %s %s", files->count - files->failed, files->count, word, what);
}

static Words sending_words(const FileScreen *screen, const ConnectorStatus *status, int width,
                           int64_t now_ms)
{
    const FileStatus *files = &status->sending;
    size_t count = screen->chosen.count;
    SizeText total = size_to_text(file_batch_total(&screen->chosen));
    Words words = {.heading = TextFormat("Send %zu %s, %s", count, files_word(count), total.text)};
    if (count == 0) {
        words.heading = "Send files";
    }
    if (files->state == FILE_REQUEST_LISTING) {
        words.text = "Sending the list";
    } else if (files->state == FILE_REQUEST_SHOWING_CODE) {
        int seconds = code_seconds_left(&files->code, now_ms);
        words.text = fitting(
            TextFormat("Type this code on %s. %d seconds left", status->other.name, seconds),
            TextFormat("Type it there. %d seconds left", seconds), width);
    } else if (files->state == FILE_REQUEST_APPROVED) {
        words.heading = TextFormat("Sending %zu %s", count, files_word(count));
        words.text = progress(files, &screen->sending_time, width);
    } else if (screen->no_dialog) {
        words.text = fitting("The dialog did not open. Drop files instead",
                             "No dialog. Drop files instead", width);
        words.is_problem = true;
    } else if (screen->skipped > 0) {
        words.text = TextFormat("Skipped, not a normal file: %zu", screen->skipped);
        words.is_problem = true;
    } else if (is_same_batch(screen, files)) {
        words.text = ending(files, true);
        words.is_problem = files->failed > 0 || files->state != FILE_REQUEST_DONE;
        if (files->state == FILE_REQUEST_DONE) {
            words.heading = result(files, files->count == 1 ? "was sent" : "were sent");
        }
    } else {
        words.text = fitting(TextFormat("%s must type a code to accept", status->other.name),
                             "Accepting them needs a code", width);
    }
    return words;
}

static void draw_drop_zone(const FileScreen *screen, const Panel *panel)
{
    int bottom = panel->button_y + BUTTON_HEIGHT;
    box_outline_dashed((Rectangle){(float)panel->x, (float)panel->content_y, (float)panel->width,
                                   (float)(bottom - panel->content_y)},
                       COLOR_BORDER);
    Button choose = choose_button(screen, panel);
    text_draw_centered("Drop files here", panel->x + panel->width / 2,
                       (int)choose.box.y - 2 * GAP - TEXT_SIZE, TEXT_SIZE, COLOR_TEXT);
    button_draw(&choose, screen->dialog == NULL);
}

static void draw_sending(const FileScreen *screen, const ConnectorStatus *status, int64_t now_ms)
{
    const FileStatus *files = &status->sending;
    Panel panel = sending_panel(status);
    Words words = sending_words(screen, status, panel.width, now_ms);
    draw_panel(&panel, &words);
    if (screen->chosen.count == 0 && can_choose(files->state)) {
        draw_drop_zone(screen, &panel);
        return;
    }
    file_list_draw(screen->chosen_row, &screen->chosen, panel.list,
                   is_same_batch(screen, files) ? files : NULL, "Sent");
    if (files->state == FILE_REQUEST_SHOWING_CODE) {
        code_draw(&files->code, panel.x, panel.content_y, CODE_SIZE);
    } else if (files->state == FILE_REQUEST_APPROVED) {
        draw_bar(&panel, files);
    }
    if (can_cancel(files->state)) {
        Button cancel = first_button(&panel, "Cancel");
        button_draw(&cancel, true);
    } else if (is_all_sent(screen, files)) {
        Button choose = choose_button(screen, &panel);
        button_draw(&choose, screen->dialog == NULL);
    } else {
        Button send = button_with_look(first_button(&panel, "Send"), BUTTON_MAIN);
        Button clear = second_button(&send, "Clear");
        button_draw(&send, true);
        button_draw(&clear, true);
    }
}

// What people call a folder: "Inbox" for "/home/me/Inbox", but "D:/" stays as it is.
static const char *folder_name(const Path *folder)
{
    const char *name = path_file_name(folder->text);
    return name[0] != '\0' ? name : folder->text;
}

static const char *receiving_ending(const FileScreen *screen, const FileStatus *files, int width)
{
    const char *name = folder_name(&screen->saved_in);
    if (files->state == FILE_REQUEST_DONE && files->failed == 0) {
        return fitting(TextFormat("They are in %s", name), "They are saved", width);
    }
    if (files->state == FILE_REQUEST_FAILED) {
        return fitting(TextFormat("Cannot save files in %s", name), "Cannot save the files", width);
    }
    return ending(files, false);
}

// Tells why the files cannot be saved, or why the last choice of a folder did not work.
static const char *folder_words(const FolderChoice *folder, int width)
{
    switch (folder->problem) {
    case FOLDER_PROBLEM_NO_DIALOG:
        return "The dialog did not open";
    case FOLDER_PROBLEM_REFUSED:
        return "Cannot save files in that folder";
    case FOLDER_PROBLEM_NOT_SAVED:
        return "Cannot save this setting";
    default:
        break;
    }
    if (folder->state == SAVE_FOLDER_UNKNOWN) {
        return "Checking your folder";
    }
    if (folder->state == SAVE_FOLDER_MISSING) {
        return fitting("Your folder for received files is missing", "Your folder is missing",
                       width);
    }
    return fitting(TextFormat("Cannot save files in %s", folder_name(&folder->folder)),
                   "Cannot save files in your folder", width);
}

static Words receiving_words(const FileScreen *screen, const ConnectorStatus *status,
                             const FolderChoice *folder, int width, int64_t now_ms)
{
    const FileStatus *files = &status->receiving;
    size_t count = screen->offered.count;
    const char *word = files_word(count);
    int seconds = code_seconds_left(&files->code, now_ms);
    const char *why = receiving_ending(screen, files, width);
    switch (files->state) {
    case FILE_REQUEST_ASKING:
    case FILE_REQUEST_CHECKING: {
        Words words = {
            .heading = fitting(
                TextFormat("%s wants to send %zu %s", status->other.name, count, word),
                TextFormat("Receive %zu %s", count, word), width),
            .text = "Checking the code",
            .is_problem = files->wrong_code,
        };
        if (files->state == FILE_REQUEST_ASKING && folder->state != SAVE_FOLDER_OK) {
            words.text = folder_words(folder, width);
            words.is_problem = folder->state != SAVE_FOLDER_UNKNOWN;
        } else if (files->state == FILE_REQUEST_ASKING) {
            words.text = fitting(TextFormat("%s %d seconds left",
                                            files->wrong_code ? "That code is wrong. Try again."
                                                              : "Type the code it shows.",
                                            seconds),
                                 TextFormat("%s %d seconds left",
                                            files->wrong_code ? "Wrong code." : "Type its code.",
                                            seconds),
                                 width);
        }
        return words;
    }
    case FILE_REQUEST_APPROVED:
        return (Words){TextFormat("Receiving %zu %s", count, word),
                       progress(files, &screen->receiving_time, width), false};
    case FILE_REQUEST_DONE:
        return (Words){result(files, "received"), why, files->failed > 0};
    default:
        break;
    }
    if (why != NULL) {
        return (Words){"Receive files", why, true};
    }
    if (folder->state == SAVE_FOLDER_UNKNOWN) {
        return (Words){"Receive files", "Checking your folder", false};
    }
    if (folder->state != SAVE_FOLDER_OK) {
        return (Words){"Receive files", "Choose a folder in Settings", true};
    }
    const char *name = folder_name(&folder->folder);
    return (Words){"Receive files",
                   fitting(TextFormat("Files go to %s", name), "Nothing yet", width), false};
}

// Takes the place of the code.
static void draw_missing_folder(const Panel *panel, const FolderChoice *folder, int seconds)
{
    bool checking = folder->state == SAVE_FOLDER_UNKNOWN;
    const char *what = "Choose another one to accept";
    if (folder->problem == FOLDER_PROBLEM_NO_DIALOG) {
        what = "Or use Downloads in Settings";
    } else if (checking) {
        what = "Wait, or choose another one";
    }
    text_draw(what, panel->x, panel->content_y, TEXT_SIZE, COLOR_QUIET);
    text_draw(TextFormat("%d seconds left", seconds), panel->x, panel->content_y + LINE_STEP,
              TEXT_SIZE, COLOR_QUIET);
    Button choose = button_with_look(first_button(panel, CHOOSE_FOLDER),
                                     checking ? BUTTON_PLAIN : BUTTON_MAIN);
    Button reject = second_button(&choose, "Reject");
    button_draw(&choose, true);
    button_draw(&reject, true);
}

static void draw_receiving(const FileScreen *screen, const ConnectorStatus *status,
                           const FolderChoice *folder, int64_t now_ms)
{
    const FileStatus *files = &status->receiving;
    Panel panel = receiving_panel(status);
    Words words = receiving_words(screen, status, folder, panel.width, now_ms);
    draw_panel(&panel, &words);
    if (shows_offer(files->state)) {
        file_list_draw(screen->offered_row, &screen->offered, panel.list, files, "Received");
    }
    if (files->state == FILE_REQUEST_ASKING && folder->state != SAVE_FOLDER_OK) {
        draw_missing_folder(&panel, folder, code_seconds_left(&files->code, now_ms));
    } else if (files->state == FILE_REQUEST_ASKING) {
        code_draw_small_boxes(screen->digits, panel.x, panel.content_y);
        Button accept = button_with_look(first_button(&panel, "Accept"), BUTTON_MAIN);
        Button reject = second_button(&accept, "Reject");
        button_draw(&accept, strlen(screen->digits) == CODE_LENGTH);
        button_draw(&reject, true);
    } else if (files->state == FILE_REQUEST_APPROVED) {
        draw_bar(&panel, files);
        Button stop = first_button(&panel, "Stop");
        button_draw(&stop, true);
    }
}

void file_screen_draw(const FileScreen *screen, const ConnectorStatus *status,
                      const FolderChoice *folder, int64_t now_ms)
{
    draw_sending(screen, status, now_ms);
    draw_receiving(screen, status, folder, now_ms);
}
