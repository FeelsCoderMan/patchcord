// The sizes and colors that every screen shares.
#pragma once

#include "raylib.h"

#define MARGIN       40
#define GAP          10
#define TITLE_SIZE   40
#define HEADING_SIZE 26 // The largest size that has all letters.
#define TEXT_SIZE    18

#define COLOR_BACKGROUND   (Color){38, 48, 74, 255}
#define COLOR_BOX          (Color){29, 37, 57, 255}
#define COLOR_FILL         (Color){51, 64, 95, 255}  // Fields, bars and disabled buttons.
#define COLOR_SELECTED     (Color){74, 90, 135, 255} // The current choice in a list.
#define COLOR_BORDER       (Color){117, 131, 171, 255}
#define COLOR_TEXT         (Color){241, 244, 251, 255}
#define COLOR_QUIET        (Color){170, 182, 211, 255}
#define COLOR_ACCENT       (Color){255, 193, 69, 255} // The connection and main buttons.
#define COLOR_ACCENT_HOVER (Color){255, 211, 122, 255}
#define COLOR_ON_ACCENT    (Color){26, 34, 54, 255}    // Text on a main button.
#define COLOR_SCREEN       (Color){140, 224, 180, 255} // A shared screen.
#define COLOR_SCREEN_HOVER (Color){176, 236, 205, 255}
#define COLOR_ERROR        (Color){255, 157, 148, 255}
