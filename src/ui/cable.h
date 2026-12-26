// The cables that show the connection and a shared screen.
#pragma once

#include "raylib.h"

// Draws a cable that hangs between two plugs.
void cable_draw(Vector2 from, Vector2 to);

// The same, but the cable is so tight that it hardly hangs.
void cable_draw_tight(Vector2 from, Vector2 to);

// The same in green, for a shared screen.
void cable_draw_screen(Vector2 from, Vector2 to);

// Draws a cable that is plugged in only at one end.
void cable_draw_loose(Vector2 from, Vector2 end);

// Draws an empty socket. A cable covers it.
void cable_draw_socket(Vector2 center);
