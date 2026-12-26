#include "platform/clock.h"
#include "session/connector_thread.h"
#include "ui/column.h"
#include "ui/connection_screen.h"
#include "ui/device_screen.h"
#include "ui/file_screen.h"
#include "ui/page.h"
#include "ui/stream_screen.h"
#include "ui/style.h"
#include "ui/text.h"

#include <string.h>

#define WINDOW_WIDTH      1150
#define WINDOW_HEIGHT     600
#define WINDOW_MIN_WIDTH  900
#define WINDOW_MIN_HEIGHT 600

// Everything the window shows.
typedef struct {
    Discovery *discovery;       // NULL if it could not start.
    ConnectorThread *connector; // Also NULL then.
    ConnectorStatus status;
    DeviceList devices;
    char name[DEVICE_NAME_SIZE]; // Of this computer.
    DeviceScreen device_screen;
    ConnectionScreen connection_screen;
    FileScreen file_screen;
    StreamScreen stream_screen;
} App;

// Starts to look for devices and to accept requests. False if a port is taken.
static bool start(App *app)
{
    // The same port number as for discovery, because requests go to the address that it found.
    NetSocket listener;
    if (!net_tcp_listen(DISCOVERY_PORT, &listener)) {
        return false;
    }
    app->discovery = discovery_start(DISCOVERY_PORT);
    if (app->discovery == NULL) {
        net_close(listener);
        return false;
    }
    Device self = discovery_self(app->discovery);
    memcpy(app->name, self.name, sizeof app->name);
    CodeRules rules = code_rules_from_environment();
    app->connector = connector_thread_start(listener, &self, &rules);
    if (app->connector == NULL) {
        net_close(listener);
        discovery_stop(app->discovery);
        app->discovery = NULL;
    }
    return app->connector != NULL;
}

// Brings the device list and the status up to date.
static void update_network(App *app)
{
    DiscoveryMessage message;
    while (discovery_next(app->discovery, &message)) {
        device_list_update(&app->devices, &message, clock_now_ms());
    }
    device_list_remove_silent(&app->devices, clock_now_ms());
    while (connector_thread_next(app->connector, &app->status)) {
    }
}

// Handles the mouse and the keyboard on the screen that is open.
static void update_screen(App *app)
{
    if (app->status.state == CONNECTOR_CONNECTED) {
        if (!stream_screen_update(&app->stream_screen, &app->status, app->connector)) {
            file_screen_update(&app->file_screen, &app->status, app->connector);
        }
        return;
    }
    file_screen_clear(&app->file_screen);
    stream_screen_clear(&app->stream_screen);
    if (app->status.state == CONNECTOR_IDLE) {
        Device to;
        if (device_screen_update(&app->device_screen, &app->devices, &to)) {
            // From now on it also gets asked directly, so it can appear in the list.
            discovery_add(app->discovery, to.address);
            connector_thread_request(app->connector, &to);
        }
        return;
    }
    switch (connection_screen_update(&app->connection_screen, &app->status)) {
    case CONNECTION_SCREEN_STAY:
        break;
    case CONNECTION_SCREEN_TRY_CODE:
        connector_thread_try_code(app->connector, app->connection_screen.digits);
        app->connection_screen = (ConnectionScreen){0};
        break;
    case CONNECTION_SCREEN_END:
        connector_thread_end(app->connector);
        break;
    case CONNECTION_SCREEN_BACK:
        app->status = (ConnectorStatus){0};
        break;
    }
}

static void draw_title(void)
{
    text_draw("Patchcord", (int)page_area().x, MARGIN, TITLE_SIZE, COLOR_TEXT);
}

static void draw_connected(const App *app)
{
    StreamScreenMode mode = stream_screen_mode(&app->stream_screen, &app->status);
    if (mode == STREAM_SCREEN_CODES) {
        stream_screen_draw_codes(&app->stream_screen, &app->status, clock_now_ms());
    } else if (mode == STREAM_SCREEN_MONITORS) {
        stream_screen_draw_monitors(&app->stream_screen);
    } else {
        file_screen_draw(&app->file_screen, &app->status, clock_now_ms());
        stream_screen_draw_bar(&app->stream_screen, &app->status);
    }
}

static void draw(const App *app)
{
    BeginDrawing();
    if (app->status.state == CONNECTOR_CONNECTED &&
        stream_screen_mode(&app->stream_screen, &app->status) == STREAM_SCREEN_VIEWER) {
        stream_screen_draw_viewer(&app->stream_screen, &app->status);
        EndDrawing();
        return;
    }
    ClearBackground(COLOR_BACKGROUND);
    bool connected = app->status.state == CONNECTOR_CONNECTED;
    column_draw(&(Column){connected ? PAGE_FILES : PAGE_DEVICES, connected});
    if (app->connector == NULL) {
        draw_title();
        text_draw("Cannot use the network. Is Patchcord already open?", (int)page_area().x,
                  2 * MARGIN + TITLE_SIZE, TEXT_SIZE, COLOR_TEXT);
    } else if (app->status.state == CONNECTOR_IDLE) {
        device_screen_draw(&app->device_screen, &app->devices, app->name);
    } else if (app->status.state == CONNECTOR_CONNECTED) {
        draw_title();
        draw_connected(app);
    } else {
        draw_title();
        connection_screen_draw(&app->connection_screen, &app->status, clock_now_ms());
    }
    EndDrawing();
}

int main(void)
{
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT | FLAG_MSAA_4X_HINT);
    InitWindow(WINDOW_WIDTH, WINDOW_HEIGHT, "Patchcord");
    if (!IsWindowReady()) {
        return 1;
    }
    SetExitKey(KEY_NULL); // Escape cancels a request instead of closing the app.
    SetWindowMinSize(WINDOW_MIN_WIDTH, WINDOW_MIN_HEIGHT);
    text_load();
    static App app;
    bool network = net_start();
    bool started = network && start(&app);

    while (!WindowShouldClose()) {
        if (started) {
            update_network(&app);
            update_screen(&app);
        }
        draw(&app);
    }

    file_screen_clear(&app.file_screen);
    stream_screen_clear(&app.stream_screen);
    connector_thread_stop(app.connector);
    discovery_stop(app.discovery);
    if (network) {
        net_stop();
    }
    text_unload();
    CloseWindow();
    return 0;
}
