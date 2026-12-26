#include "app/update_check.h"
#include "platform/clock.h"
#include "platform/only_copy.h"
#include "platform/web_page.h"
#include "session/connector_thread.h"
#include "ui/already_open.h"
#include "ui/column.h"
#include "ui/connection_screen.h"
#include "ui/device_screen.h"
#include "ui/file_screen.h"
#include "ui/header.h"
#include "ui/page.h"
#include "ui/settings_screen.h"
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
    Page page;
    char name[DEVICE_NAME_SIZE]; // Of this computer.
    DeviceScreen device_screen;
    ConnectionScreen connection_screen;
    FileScreen file_screen;
    StreamScreen stream_screen;
    SettingsScreen settings_screen;
    FolderChoice folder; // For received files.
    UpdateCheck update;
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

static bool is_viewing(const App *app)
{
    return app->status.state == CONNECTOR_CONNECTED &&
           stream_screen_mode(&app->stream_screen, &app->status) == STREAM_SCREEN_VIEWER;
}

// Tells whether the dialog for the monitors covers the window.
static bool is_choosing_monitor(const App *app)
{
    return app->page == PAGE_SCREEN &&
           stream_screen_mode(&app->stream_screen, &app->status) == STREAM_SCREEN_MONITORS;
}

// Tells whether a request or the end of a connection waits on the page with the devices.
static bool is_connection_waiting(const App *app)
{
    return app->status.state == CONNECTOR_ASKING || app->status.state > CONNECTOR_CONNECTED;
}

static Column make_column(const App *app)
{
    const ConnectorStatus *status = &app->status;
    bool connected = status->state == CONNECTOR_CONNECTED;
    bool settings = app->page == PAGE_SETTINGS;
    Column column = {.selected = connected || settings ? app->page : PAGE_DEVICES,
                     .connected = connected,
                     .new_version = app->update.version};
    column.waiting[PAGE_DEVICES] = settings && is_connection_waiting(app);
    column.waiting[PAGE_FILES] = connected && app->page != PAGE_FILES &&
                                 status->receiving.state == FILE_REQUEST_ASKING;
    column.waiting[PAGE_SCREEN] = connected && app->page != PAGE_SCREEN &&
                                  status->viewing.state == STREAM_REQUEST_ASKING;
    return column;
}

// Handles a click in the column. False if there was none, or the page stays the same.
static bool change_page(App *app)
{
    Column column = make_column(app);
    if (column_update_clicked(&column)) {
        web_page_open(UPDATE_PAGE);
        return true;
    }
    Page page = column_update(&column);
    if (page == column.selected) {
        return false;
    }
    app->page = page;
    if (page == PAGE_SETTINGS) {
        folder_choice_refresh(&app->folder);
        app->settings_screen = (SettingsScreen){0};
    }
    return true;
}

// All devices, with the connected one selected.
static DeviceList connected_devices(const App *app)
{
    DeviceList devices = app->devices;
    device_list_select_device(&devices, &app->status.other);
    return devices;
}

static void update_connected(App *app)
{
    bool viewing = is_viewing(app);
    if (IsFileDropped()) {
        app->page = PAGE_FILES; // It takes them, after the viewer if that is open.
    }
    if (!viewing && !is_choosing_monitor(app) && change_page(app)) {
        return; // The click was only for the column.
    }
    stream_screen_update(&app->stream_screen, &app->status, app->connector,
                         app->page == PAGE_SCREEN);
    if (viewing) {
        return; // It covers the page.
    }
    if (app->page == PAGE_FILES) {
        file_screen_update(&app->file_screen, &app->status, app->connector, &app->folder);
    } else if (app->page == PAGE_DEVICES) {
        DeviceList devices = connected_devices(app);
        if (device_screen_update_connected(&app->device_screen, &devices)) {
            connector_thread_end(app->connector);
        }
    }
}

// Handles the mouse and the keyboard on the page that is open.
static void update_screen(App *app)
{
    if (app->status.state == CONNECTOR_CONNECTED) {
        update_connected(app);
        return;
    }
    file_screen_clear(&app->file_screen);
    stream_screen_clear(&app->stream_screen);
    if (change_page(app) || app->page == PAGE_SETTINGS) {
        return;
    }
    app->page = PAGE_FILES; // For the next connection.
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

static void update_settings(App *app)
{
    if (settings_screen_update(&app->settings_screen, &app->folder) && app->connector != NULL) {
        stream_screen_set_quality(&app->stream_screen, app->connector,
                                  app->folder.settings.quality);
    }
}

static void take_update_answer(App *app)
{
    if (!app->folder.settings.updates) {
        update_check_stop(&app->update); // Also if our user switched it off just now.
    }
    update_check_update(&app->update);
}

static void draw_title(void)
{
    text_draw("Patchcord", (int)page_area().x, MARGIN, TITLE_SIZE, COLOR_TEXT);
}

static void draw_connected(const App *app)
{
    if (app->page == PAGE_DEVICES) {
        DeviceList devices = connected_devices(app);
        device_screen_draw(&app->device_screen, &devices, app->name, true);
        return;
    }
    bool shared = app->status.sharing.state == STREAM_REQUEST_APPROVED ||
                  app->status.viewing.state == STREAM_REQUEST_APPROVED;
    header_draw_joined(&(HeaderSide){"This computer", app->name},
                       &(HeaderSide){"Connected", app->status.other.name}, shared);
    if (app->page == PAGE_SCREEN) {
        stream_screen_draw(&app->stream_screen, &app->status, clock_now_ms());
    } else {
        file_screen_draw(&app->file_screen, &app->status, &app->folder, clock_now_ms());
    }
}

static void draw(const App *app)
{
    BeginDrawing();
    if (is_viewing(app)) {
        stream_screen_draw_viewer(&app->stream_screen, &app->status);
        EndDrawing();
        return;
    }
    ClearBackground(COLOR_BACKGROUND);
    Column column = make_column(app);
    column_draw(&column);
    if (app->page == PAGE_SETTINGS) {
        settings_screen_draw(&app->settings_screen, &app->folder);
    } else if (app->connector == NULL) {
        draw_title();
        text_draw("Cannot use the network. Is Patchcord already open?", (int)page_area().x,
                  2 * MARGIN + TITLE_SIZE, TEXT_SIZE, COLOR_TEXT);
    } else if (app->status.state == CONNECTOR_IDLE) {
        device_screen_draw(&app->device_screen, &app->devices, app->name, false);
    } else if (app->status.state == CONNECTOR_CONNECTED) {
        draw_connected(app);
    } else {
        connection_screen_draw(&app->connection_screen, &app->status, app->name, clock_now_ms());
    }
    EndDrawing();
}

// The whole life of a second copy. It touches neither the settings nor the network.
static int tell_already_open(void)
{
    SetConfigFlags(FLAG_VSYNC_HINT | FLAG_MSAA_4X_HINT);
    InitWindow(ALREADY_OPEN_WIDTH, ALREADY_OPEN_HEIGHT, "Patchcord");
    if (!IsWindowReady()) {
        return 1;
    }
    SetExitKey(KEY_NULL);
    text_load();
    while (!WindowShouldClose() && !already_open_update()) {
        BeginDrawing();
        ClearBackground(COLOR_BACKGROUND);
        already_open_draw();
        EndDrawing();
    }
    text_unload();
    CloseWindow();
    return 0;
}

int main(void)
{
    if (!only_copy_take("Patchcord")) {
        return tell_already_open();
    }
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT | FLAG_MSAA_4X_HINT);
    InitWindow(WINDOW_WIDTH, WINDOW_HEIGHT, "Patchcord");
    if (!IsWindowReady()) {
        return 1;
    }
    SetExitKey(KEY_NULL); // Escape cancels a request instead of closing the app.
    SetWindowMinSize(WINDOW_MIN_WIDTH, WINDOW_MIN_HEIGHT);
    text_load();
    static App app;
    Path settings_folder;
    if (!path_settings_folder(&settings_folder)) {
        settings_folder.text[0] = '\0'; // Then the user cannot change them.
    }
    folder_choice_start(&app.folder, &settings_folder);
    app.stream_screen.quality.quality = app.folder.settings.quality;
    if (app.folder.settings.updates) {
        update_check_start(&app.update);
    }
    bool network = net_start();
    bool started = network && start(&app);

    while (!WindowShouldClose()) {
        if (started) {
            update_network(&app);
            update_screen(&app);
        } else {
            change_page(&app);
        }
        folder_choice_update(&app.folder);
        if (app.page == PAGE_SETTINGS && !is_viewing(&app)) {
            update_settings(&app);
        }
        take_update_answer(&app);
        draw(&app);
    }

    update_check_stop(&app.update);
    folder_choice_stop(&app.folder);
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
