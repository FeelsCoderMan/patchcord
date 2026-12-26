#include "device_screen.h"

#include "box.h"
#include "button.h"
#include "cable.h"
#include "page.h"
#include "style.h"
#include "text.h"
#include "text_field.h"

#define ROW_HEIGHT    64
#define ROW_GAP       12
#define ROW_STEP      (ROW_HEIGHT + ROW_GAP)
#define ROW_PADDING   20
#define LIST_TOP      138
#define LIST_WIDTH    470
#define LIST_PART     0.55F // Of the page, if that is less than LIST_WIDTH.
#define SOCKET_X      24
#define NAME_X        48
#define FIELD_WIDTH   230
#define FIELD_HEIGHT  44
#define LABEL_GAP     12
// The address field and its label take this much space at the bottom.
#define FOOTER_HEIGHT (MARGIN + FIELD_HEIGHT + LABEL_GAP + TEXT_SIZE)
// This computer, on the left. The cable starts at its right side.
#define SELF_WIDTH    190
#define SELF_HEIGHT   100
#define SELF_TOP      196
#define SELF_PADDING  24
#define TEXT_GAP      7
// Where the cable ends if there is no device.
#define LOOSE_ACROSS  150
#define LOOSE_DOWN    46

// The part of the window where the devices are. The button below them needs space too.
static Rectangle list_area(void)
{
    Rectangle page = page_area();
    int height = GetScreenHeight() - LIST_TOP - FOOTER_HEIGHT - BUTTON_HEIGHT - 4 * GAP;
    float width = page.width * LIST_PART < LIST_WIDTH ? page.width * LIST_PART : LIST_WIDTH;
    return (Rectangle){page.x + page.width - width, LIST_TOP, width,
                       (float)(height > ROW_HEIGHT ? height : ROW_HEIGHT)};
}

// How many whole rows fit in the window. Always at least one.
static size_t rows_that_fit(void)
{
    return (size_t)(((int)list_area().height + ROW_GAP) / ROW_STEP);
}

// Tells whether a device has a row right now, and where it is.
static bool find_row(const DeviceScreen *screen, size_t place, Rectangle *out)
{
    if (place < screen->first_row || place >= screen->first_row + rows_that_fit()) {
        return false;
    }
    Rectangle area = list_area();
    float y = area.y + (float)((place - screen->first_row) * ROW_STEP);
    *out = (Rectangle){area.x, y, area.width, ROW_HEIGHT};
    return true;
}

// Returns the device under the mouse, or count if there is none.
static size_t device_under_mouse(const DeviceScreen *screen, const DeviceList *devices)
{
    for (size_t i = screen->first_row; i < devices->count; i++) {
        Rectangle row;
        if (find_row(screen, i, &row) && CheckCollisionPointRec(GetMousePosition(), row)) {
            return i;
        }
    }
    return devices->count;
}

static void scroll_to_selected(DeviceScreen *screen, const DeviceList *devices)
{
    size_t selected = device_list_selected(devices);
    if (selected < screen->first_row) {
        screen->first_row = selected;
    } else if (selected < devices->count && selected >= screen->first_row + rows_that_fit()) {
        screen->first_row = selected + 1 - rows_that_fit();
    }
}

// Selects a device with the mouse or the arrow keys, and scrolls to it.
static void update_selection(DeviceScreen *screen, DeviceList *devices)
{
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        device_list_select(devices, device_under_mouse(screen, devices));
    }
    if (!key_typed(KEY_DOWN) && !key_typed(KEY_UP)) {
        return;
    }
    if (key_typed(KEY_DOWN)) {
        device_list_select_next(devices);
    } else {
        device_list_select_previous(devices);
    }
    scroll_to_selected(screen, devices);
}

// Scrolls with the mouse wheel, and never past the last device.
static void update_scroll(DeviceScreen *screen, const DeviceList *devices)
{
    float wheel = GetMouseWheelMove();
    if (wheel < 0) {
        screen->first_row++;
    } else if (wheel > 0 && screen->first_row > 0) {
        screen->first_row--;
    }
    size_t fit = rows_that_fit();
    size_t last = devices->count > fit ? devices->count - fit : 0;
    if (screen->first_row > last) {
        screen->first_row = last;
    }
}

// Takes the typed address. False if it is not a full one.
static bool submit_address(DeviceScreen *screen, Device *out)
{
    *out = (Device){.address = {.port = DISCOVERY_PORT}};
    if (!net_ip_from_text(screen->typed.text, &out->address.ip)) {
        screen->hint = "Example: 192.168.1.20";
        return false;
    }
    screen->typed = (NetIpText){0};
    return true;
}

// Below the last device, on the right.
static Button list_button(const DeviceList *devices, const char *text)
{
    size_t fit = rows_that_fit();
    int rows = (int)(devices->count < fit ? devices->count : fit);
    Button button = button_make(0, LIST_TOP + rows * ROW_STEP + GAP, text);
    button.box.x = page_right(button.box.width);
    return button;
}

// Only makes sense if a device is selected.
static Button connect_button(const DeviceList *devices)
{
    const char *name = devices->items[device_list_selected(devices)].device.name;
    Button button = list_button(devices, TextFormat("Connect to %s", name));
    if (button.box.width > list_area().width) {
        button = list_button(devices, "Connect"); // The name is too long.
    }
    return button_with_look(button, BUTTON_MAIN);
}

static Button disconnect_button(const DeviceList *devices)
{
    return list_button(devices, "Disconnect");
}

static Rectangle address_field(void)
{
    return (Rectangle){page_area().x, (float)(GetScreenHeight() - MARGIN - FIELD_HEIGHT),
                       FIELD_WIDTH, FIELD_HEIGHT};
}

static Button address_button(void)
{
    Rectangle field = address_field();
    return button_make((int)(field.x + field.width) + GAP,
                       (int)field.y + (FIELD_HEIGHT - BUTTON_HEIGHT) / 2, "Connect");
}

bool device_screen_update(DeviceScreen *screen, DeviceList *devices, Device *out)
{
    Button by_address = address_button();
    if (button_clicked(&by_address)) {
        return submit_address(screen, out);
    }
    if (device_list_selected(devices) < devices->count) {
        Button connect = connect_button(devices);
        if (button_clicked(&connect)) {
            *out = devices->items[device_list_selected(devices)].device;
            return true;
        }
    }
    update_selection(screen, devices);
    update_scroll(screen, devices);
    if (text_field_edit(screen->typed.text, sizeof screen->typed.text, "0123456789.")) {
        screen->hint = NULL;
    }
    if (!IsKeyPressed(KEY_ENTER) && !IsKeyPressed(KEY_KP_ENTER)) {
        return false;
    }
    // A typed address goes first, because the user is busy with it.
    if (screen->typed.text[0] != '\0') {
        return submit_address(screen, out);
    }
    size_t place = device_list_selected(devices);
    if (place == devices->count) {
        return false;
    }
    *out = devices->items[place].device;
    return true;
}

bool device_screen_update_connected(DeviceScreen *screen, const DeviceList *devices)
{
    update_scroll(screen, devices);
    scroll_to_selected(screen, devices); // The connected one always stays in view.
    Button button = disconnect_button(devices);
    return button_clicked(&button);
}

static Vector2 socket_of(Rectangle row)
{
    return (Vector2){row.x + SOCKET_X, row.y + row.height / 2};
}

// Draws one device. Its address stays hidden, because others may see the window in a call.
static void draw_row(const Device *device, Rectangle row, bool selected, bool connected)
{
    box_draw_row(row, selected);
    cable_draw_socket(socket_of(row));
    int x = (int)row.x + NAME_X;
    int y = (int)row.y + (ROW_HEIGHT - TEXT_SIZE) / 2;
    int right = (int)(row.x + row.width) - ROW_PADDING;
    if (selected && connected) {
        right -= text_width("Connected", TEXT_SIZE);
        text_draw("Connected", right, y, TEXT_SIZE, COLOR_QUIET);
        right -= GAP;
    }
    text_draw_cut(device->name, x, y, right - x, COLOR_TEXT);
}

// When not all devices fit, tells which ones are shown.
static void draw_position(const DeviceScreen *screen, const DeviceList *devices)
{
    size_t fit = rows_that_fit();
    if (devices->count > fit) {
        text_draw(TextFormat("%zu-%zu of %zu", screen->first_row + 1, screen->first_row + fit,
                             devices->count),
                  (int)list_area().x, LIST_TOP - GAP - TEXT_SIZE, TEXT_SIZE, COLOR_QUIET);
    }
}

static void draw_empty(void)
{
    int x = (int)list_area().x;
    text_draw_bold("Looking for devices", x, SELF_TOP, TEXT_SIZE, COLOR_TEXT);
    int y = SELF_TOP + TEXT_SIZE + TEXT_GAP;
    text_draw("Open Patchcord on the other computer too.", x, y, TEXT_SIZE, COLOR_QUIET);
    text_draw("Both must use the same network.", x, y + TEXT_SIZE + TEXT_GAP, TEXT_SIZE,
              COLOR_QUIET);
}

// Draws this computer, the devices, and the cable to the selected one.
static void draw_devices(const DeviceScreen *screen, const DeviceList *devices,
                         const char *own_name, bool connected)
{
    Rectangle self = {page_area().x, SELF_TOP, SELF_WIDTH, SELF_HEIGHT};
    int x = (int)self.x + SELF_PADDING;
    int y = SELF_TOP + SELF_PADDING;
    box_fill(self, BOX_RADIUS, COLOR_BOX);
    text_draw("This computer", x, y, TEXT_SIZE, COLOR_QUIET);
    text_draw_cut(own_name, x, y + TEXT_SIZE + TEXT_GAP, SELF_WIDTH - 2 * SELF_PADDING, COLOR_TEXT);

    Vector2 start = {self.x + SELF_WIDTH, SELF_TOP + self.height / 2};
    size_t selected = device_list_selected(devices);
    for (size_t i = screen->first_row; i < devices->count; i++) {
        Rectangle row;
        if (find_row(screen, i, &row)) {
            draw_row(&devices->items[i].device, row, i == selected, connected);
        }
    }
    Rectangle row;
    if (selected < devices->count && find_row(screen, selected, &row)) {
        cable_draw(start, socket_of(row));
    } else if (devices->count == 0) {
        cable_draw_loose(start, (Vector2){start.x + LOOSE_ACROSS, start.y + LOOSE_DOWN});
        draw_empty();
    } else {
        cable_draw_socket(start);
    }
}

// Draws the field for an address, with its label above and the hint next to it.
static void draw_address(const DeviceScreen *screen)
{
    Rectangle field = address_field();
    text_draw("Device not listed? Type its IP address", (int)field.x,
              (int)field.y - LABEL_GAP - TEXT_SIZE, TEXT_SIZE, COLOR_TEXT);
    text_field_draw(field, screen->typed.text, TEXT_SIZE);
    Button connect = address_button();
    button_draw(&connect, true);
    if (screen->hint != NULL) {
        box_outline(field, BOX_RADIUS, 2, COLOR_ERROR);
        text_draw(screen->hint, (int)(connect.box.x + connect.box.width) + GAP,
                  (int)field.y + (FIELD_HEIGHT - TEXT_SIZE) / 2, TEXT_SIZE, COLOR_ERROR);
    }
}

void device_screen_draw(const DeviceScreen *screen, const DeviceList *devices, const char *own_name,
                        bool connected)
{
    size_t selected = device_list_selected(devices);
    const char *heading = "Choose a device to connect";
    if (connected) {
        heading = TextFormat("Connected to %s", devices->items[selected].device.name);
    }
    text_draw(heading, (int)page_area().x, MARGIN, HEADING_SIZE, COLOR_TEXT);
    draw_position(screen, devices);
    draw_devices(screen, devices, own_name, connected);
    if (connected) {
        Button disconnect = disconnect_button(devices);
        button_draw(&disconnect, true);
        // Not next to the button, because the cable hangs there.
        text_draw("Disconnect first to choose another device", (int)page_area().x,
                  MARGIN + HEADING_SIZE + GAP, TEXT_SIZE, COLOR_QUIET);
        return;
    }
    if (selected < devices->count) {
        Button connect = connect_button(devices);
        button_draw(&connect, true);
    }
    draw_address(screen);
}
