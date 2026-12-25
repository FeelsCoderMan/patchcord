#include "app/device_list.h"
#include "platform/clock.h"
#include "raylib.h"
#include "transport/discovery.h"

#include <string.h>

#define WINDOW_WIDTH  960
#define WINDOW_HEIGHT 600

#define MARGIN      40
#define TITLE_SIZE  40
#define TEXT_SIZE   20
#define LINE_HEIGHT 30

// Everything the window shows.
typedef struct {
    Discovery *discovery; // NULL if it could not start.
    DeviceList devices;
    NetIpText typed; // The address that the user is typing.
    const char *hint;
} App;

// Adds typed digits and dots to the address, and removes the last one on Backspace.
static void edit_address(NetIpText *typed)
{
    size_t length = strlen(typed->text);
    for (int key = GetCharPressed(); key != 0; key = GetCharPressed()) {
        bool allowed = (key >= '0' && key <= '9') || key == '.';
        if (allowed && length + 1 < sizeof typed->text) {
            typed->text[length++] = (char)key;
        }
    }
    if (length > 0 && (IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE))) {
        length--;
    }
    typed->text[length] = '\0';
}

// Asks the typed address whether it has Patchcord open.
static void submit_address(App *app)
{
    NetAddress address = {.port = DISCOVERY_PORT};
    if (!net_ip_from_text(app->typed.text, &address.ip)) {
        app->hint = "That is not a full address. Example: 192.168.1.20";
        return;
    }
    bool added = discovery_add(app->discovery, address);
    app->hint = added ? "Asking. The device appears if Patchcord is open on it."
                      : "Too many addresses at once. Try again.";
    app->typed = (NetIpText){0};
}

// Handles the keyboard and brings the device list up to date.
static void update(App *app)
{
    if (app->discovery == NULL) {
        return;
    }
    edit_address(&app->typed);
    if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER)) {
        submit_address(app);
    }
    DiscoveryMessage message;
    while (discovery_next(app->discovery, &message)) {
        device_list_update(&app->devices, &message, clock_now_ms());
    }
    device_list_remove_silent(&app->devices, clock_now_ms());
}

// Draws one line of text and returns where the next one goes.
static int draw_line(const char *text, int y)
{
    DrawText(text, MARGIN, y, TEXT_SIZE, DARKGRAY);
    return y + LINE_HEIGHT;
}

static void draw(const App *app)
{
    BeginDrawing();
    ClearBackground(RAYWHITE);
    DrawText("Patchcord", MARGIN, MARGIN, TITLE_SIZE, DARKGRAY);
    int y = MARGIN + 2 * TITLE_SIZE;
    if (app->discovery == NULL) {
        draw_line("Cannot look for devices. Is Patchcord already open?", y);
        EndDrawing();
        return;
    }
    const char *prompt = "Not listed? Type its address and press Enter:";
    y = draw_line(TextFormat("%s %s_", prompt, app->typed.text), y);
    y = draw_line(app->hint, y) + LINE_HEIGHT;
    if (app->devices.count == 0) {
        draw_line("No devices yet. Open Patchcord on the other device too.", y);
    }
    for (size_t i = 0; i < app->devices.count; i++) {
        const Device *device = &app->devices.items[i].device;
        NetIpText ip = net_ip_to_text(device->address.ip);
        y = draw_line(TextFormat("%s  (%s)", device->name, ip.text), y);
    }
    EndDrawing();
}

int main(void)
{
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT);
    InitWindow(WINDOW_WIDTH, WINDOW_HEIGHT, "Patchcord");
    if (!IsWindowReady()) {
        return 1;
    }
    static App app = {.hint = ""};
    bool network = net_start();
    app.discovery = network ? discovery_start(DISCOVERY_PORT) : NULL;

    while (!WindowShouldClose()) {
        update(&app);
        draw(&app);
    }

    discovery_stop(app.discovery);
    if (network) {
        net_stop();
    }
    CloseWindow();
    return 0;
}
