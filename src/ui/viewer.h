// Draws the pictures of a stream. The graphics card turns their colors into those of the window.
#pragma once

#include "raylib.h"
#include "session/video_codec.h"

// Start with everything set to 0.
typedef struct {
    Texture2D planes[VIDEO_PLANES];
    Shader shader;
    int places[VIDEO_PLANES]; // Where the shader expects each plane.
    int width;                // 0 until the first picture.
    int height;
} Viewer;

// Takes the next picture. It must come from video_picture_copy, without gaps between its rows.
void viewer_show(Viewer *viewer, const VideoPicture *picture);

// Draws the last picture as big as it fits, on black. Without one, everything is black.
void viewer_draw(const Viewer *viewer);

// Frees everything and sets it to 0. Doing it twice does nothing.
void viewer_clear(Viewer *viewer);
