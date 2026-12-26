// The page on which our user chooses one of several monitors. Linux does not need it, because the
// desktop asks there.
#pragma once

#include "platform/screen.h"

typedef enum {
    MONITOR_PICKER_STAY,
    MONITOR_PICKER_SHARE, // The user wants to share the selected monitor.
    MONITOR_PICKER_CANCEL,
} MonitorPickerAction;

// Handles the mouse and the keyboard. Selected is the place of a monitor in the list.
MonitorPickerAction monitor_picker_update(const ScreenMonitors *monitors, int *selected);

// Draws it between BeginDrawing and EndDrawing.
void monitor_picker_draw(const ScreenMonitors *monitors, int selected);
