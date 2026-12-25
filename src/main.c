#include "platform/clock.h"
#include "ui/device_screen.h"
#include "ui/style.h"

#define WINDOW_WIDTH      960
#define WINDOW_HEIGHT     600
#define WINDOW_MIN_WIDTH  820
#define WINDOW_MIN_HEIGHT 400

// Everything the window shows.
typedef struct {
    Discovery *discovery; // NULL if it could not start.
    DeviceList devices;
    DeviceScreen screen;
} App;

// Brings the device list up to date, then handles the mouse and the keyboard.
static void update(App *app)
{
    if (app->discovery == NULL) {
        return;
    }
    DiscoveryMessage message;
    while (discovery_next(app->discovery, &message)) {
        device_list_update(&app->devices, &message, clock_now_ms());
    }
    device_list_remove_silent(&app->devices, clock_now_ms());
    device_screen_update(&app->screen, &app->devices, app->discovery);
}

static void draw(const App *app)
{
    BeginDrawing();
    ClearBackground(COLOR_BACKGROUND);
    DrawText("Patchcord", MARGIN, MARGIN, TITLE_SIZE, COLOR_TEXT);
    if (app->discovery == NULL) {
        DrawText("Cannot look for devices. Is Patchcord already open?", MARGIN,
                 2 * MARGIN + TITLE_SIZE, TEXT_SIZE, COLOR_TEXT);
    } else {
        device_screen_draw(&app->screen, &app->devices);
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
    SetWindowMinSize(WINDOW_MIN_WIDTH, WINDOW_MIN_HEIGHT);
    static App app;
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
