// Draws a moving picture, to try streams without a real screen.
#pragma once

#include "video_codec.h"

// Draws the picture for one step. It moves a little with each step.
void test_picture_draw(VideoPicture *picture, int step);
