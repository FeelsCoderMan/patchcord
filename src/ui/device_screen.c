#include "device_screen.h"

#include "button.h"
#include "style.h"

#include <string.h>

#define ROW_HEIGHT    50
#define ROW_STEP      (ROW_HEIGHT + GAP)
#define LIST_TOP      140
#define FIELD_WIDTH   240
#define FIELD_HEIGHT  40
// The address field, its label and its hint take this much space at the bottom.
#define FOOTER_HEIGHT (MARGIN + TEXT_SIZE + GAP + FIELD_HEIGHT + MARGIN)

// The part of the window where the devices are.
static Rectangle list_area(void)
{
    int height = GetScreenHeight() - LIST_TOP - FOOTER_HEIGHT;
    return (Rectangle){MARGIN, LIST_TOP, (float)(GetScreenWidth() - 2 * MARGIN),
                       (float)(height > ROW_HEIGHT ? height : ROW_HEIGHT)};
}

// How many whole rows fit in the window. Always at least one.
static size_t rows_that_fit(void)
{
    return (size_t)(((int)list_area().height + GAP) / ROW_STEP);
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

// Tells whether a key was pressed now, or is held down long enough to repeat.
static bool is_typed(int key)
{
    return IsKeyPressed(key) || IsKeyPressedRepeat(key);
}

// Selects a device with the mouse or the arrow keys, and scrolls to it.
static void update_selection(DeviceScreen *screen, DeviceList *devices)
{
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        device_list_select(devices, device_under_mouse(screen, devices));
    }
    if (!is_typed(KEY_DOWN) && !is_typed(KEY_UP)) {
        return;
    }
    if (is_typed(KEY_DOWN)) {
        device_list_select_next(devices);
    } else {
        device_list_select_previous(devices);
    }
    size_t selected = device_list_selected(devices);
    if (selected < screen->first_row) {
        screen->first_row = selected;
    } else if (selected < devices->count && selected >= screen->first_row + rows_that_fit()) {
        screen->first_row = selected + 1 - rows_that_fit();
    }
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

// Adds typed digits and dots to the address, and removes the last one on Backspace.
static void edit_address(DeviceScreen *screen)
{
    NetIpText *typed = &screen->typed;
    size_t length = strlen(typed->text);
    for (int key = GetCharPressed(); key != 0; key = GetCharPressed()) {
        bool allowed = (key >= '0' && key <= '9') || key == '.';
        if (allowed && length + 1 < sizeof typed->text) {
            typed->text[length++] = (char)key;
            screen->hint = NULL;
        }
    }
    if (length > 0 && is_typed(KEY_BACKSPACE)) {
        length--;
        screen->hint = NULL;
    }
    typed->text[length] = '\0';
}

// Asks the typed address whether it has Patchcord open.
static void submit_address(DeviceScreen *screen, Discovery *discovery)
{
    NetAddress address = {.port = DISCOVERY_PORT};
    if (!net_ip_from_text(screen->typed.text, &address.ip)) {
        screen->hint = "That is not a full address. Example: 192.168.1.20";
        return;
    }
    bool added = discovery_add(discovery, address);
    screen->hint = added ? "Asking. It appears above if Patchcord is open on it."
                         : "Too many addresses at once. Try again.";
    screen->typed = (NetIpText){0};
}

// At the top right, next to the title.
static Button connect_button(void)
{
    Button button = button_make(0, MARGIN, "Connect");
    button.box.x = (float)(GetScreenWidth() - MARGIN) - button.box.width;
    return button;
}

bool device_screen_update(DeviceScreen *screen, DeviceList *devices, Discovery *discovery)
{
    update_selection(screen, devices);
    update_scroll(screen, devices);
    edit_address(screen);
    bool selected = device_list_selected(devices) < devices->count;
    Button button = connect_button();
    if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER)) {
        // A typed address goes first, because the user is busy with it.
        if (screen->typed.text[0] == '\0') {
            return selected;
        }
        submit_address(screen, discovery);
    }
    return selected && button_clicked(&button);
}

// Draws one device: its name on the left and its address on the right.
static void draw_row(const Device *device, Rectangle row, bool selected)
{
    bool hovered = CheckCollisionPointRec(GetMousePosition(), row);
    DrawRectangleRec(row, selected ? COLOR_SELECTED : COLOR_BOX);
    DrawRectangleLinesEx(row, selected ? 2 : 1, selected || hovered ? COLOR_ACCENT : COLOR_BORDER);

    NetIpText ip = net_ip_to_text(device->address.ip);
    int x = (int)row.x + GAP;
    int y = (int)row.y + (ROW_HEIGHT - TEXT_SIZE) / 2;
    int ip_x = (int)(row.x + row.width) - GAP - MeasureText(ip.text, TEXT_SIZE);
    DrawText(ip.text, ip_x, y, TEXT_SIZE, COLOR_QUIET);
    // A long name is cut off before it reaches the address.
    BeginScissorMode(x, y, ip_x - x - GAP, TEXT_SIZE);
    DrawText(device->name, x, y, TEXT_SIZE, COLOR_TEXT);
    EndScissorMode();
}

// Draws the heading. When not all devices fit, it tells which ones are shown: "(3-7 of 9)".
static void draw_heading(const DeviceScreen *screen, const DeviceList *devices)
{
    const char *text = "Devices on this network";
    size_t fit = rows_that_fit();
    if (devices->count > fit) {
        text = TextFormat("%s (%zu-%zu of %zu)", text, screen->first_row + 1,
                          screen->first_row + fit, devices->count);
    }
    DrawText(text, MARGIN, LIST_TOP - GAP - TEXT_SIZE, TEXT_SIZE, COLOR_QUIET);
}

static void draw_devices(const DeviceScreen *screen, const DeviceList *devices)
{
    size_t selected = device_list_selected(devices);
    for (size_t i = screen->first_row; i < devices->count; i++) {
        Rectangle row;
        if (find_row(screen, i, &row)) {
            draw_row(&devices->items[i].device, row, i == selected);
        }
    }
    if (devices->count == 0) {
        DrawText("Looking for devices. Open Patchcord on the other one too.", MARGIN, LIST_TOP,
                 TEXT_SIZE, COLOR_QUIET);
    }
}

// Draws the field for an address, with its label above and the hint next to it.
static void draw_address(const DeviceScreen *screen)
{
    int y = GetScreenHeight() - MARGIN - FIELD_HEIGHT;
    DrawText("Not listed? Type its IP address and press Enter.", MARGIN, y - GAP - TEXT_SIZE,
             TEXT_SIZE, COLOR_QUIET);
    DrawRectangle(MARGIN, y, FIELD_WIDTH, FIELD_HEIGHT, COLOR_BOX);
    DrawRectangleLines(MARGIN, y, FIELD_WIDTH, FIELD_HEIGHT, COLOR_BORDER);
    int text_y = y + (FIELD_HEIGHT - TEXT_SIZE) / 2;
    DrawText(TextFormat("%s_", screen->typed.text), MARGIN + GAP, text_y, TEXT_SIZE, COLOR_TEXT);
    if (screen->hint != NULL) {
        DrawText(screen->hint, MARGIN + FIELD_WIDTH + 2 * GAP, text_y, TEXT_SIZE, COLOR_TEXT);
    }
}

void device_screen_draw(const DeviceScreen *screen, const DeviceList *devices)
{
    Button button = connect_button();
    button_draw(&button, device_list_selected(devices) < devices->count);
    draw_heading(screen, devices);
    draw_devices(screen, devices);
    draw_address(screen);
}
