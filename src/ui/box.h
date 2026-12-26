// Boxes with round corners.
#pragma once

#include "raylib.h"

#define BOX_RADIUS 12

// Fills a box. A radius of half its height makes the ends round.
void box_fill(Rectangle box, float radius, Color color);

// Draws only the edge, inside of the box.
void box_outline(Rectangle box, float radius, float thickness, Color color);

// Draws a dashed edge, for a place where the user can drop something.
void box_outline_dashed(Rectangle box, Color color);

// A row of a list that the user can select.
void box_draw_row(Rectangle row, bool selected);
