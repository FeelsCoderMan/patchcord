#include "viewer.h"

// Turns brightness, blue and red (BT.601, from 16 to 235) into the colors of the screen.
static const char SHADER[] =
    "#version 330\n"
    "in vec2 fragTexCoord;\n"
    "out vec4 finalColor;\n"
    "uniform sampler2D brightness;\n"
    "uniform sampler2D blue;\n"
    "uniform sampler2D red;\n"
    "void main() {\n"
    "    float y = 1.1644 * (texture(brightness, fragTexCoord).r - 0.0627);\n"
    "    float b = texture(blue, fragTexCoord).r - 0.5020;\n"
    "    float r = texture(red, fragTexCoord).r - 0.5020;\n"
    "    finalColor = vec4(y + 1.5960 * r, y - 0.3918 * b - 0.8130 * r, y + 2.0172 * b, 1.0);\n"
    "}\n";

static const char *const NAMES[VIDEO_PLANES] = {"brightness", "blue", "red"};

// Makes room on the graphics card for pictures of this size.
static void prepare(Viewer *viewer, const VideoPicture *picture)
{
    viewer_clear(viewer);
    viewer->shader = LoadShaderFromMemory(NULL, SHADER);
    for (int i = 0; i < VIDEO_PLANES; i++) {
        // The color planes have half the size, rounded up.
        Image plane = {
            .data = picture->planes[i],
            .width = picture->strides[i],
            .height = i == 0 ? picture->height : (picture->height + 1) / 2,
            .mipmaps = 1,
            .format = PIXELFORMAT_UNCOMPRESSED_GRAYSCALE,
        };
        viewer->planes[i] = LoadTextureFromImage(plane);
        SetTextureFilter(viewer->planes[i], TEXTURE_FILTER_BILINEAR);
        viewer->places[i] = GetShaderLocation(viewer->shader, NAMES[i]);
    }
    viewer->width = picture->width;
    viewer->height = picture->height;
}

void viewer_show(Viewer *viewer, const VideoPicture *picture)
{
    if (picture->width != viewer->width || picture->height != viewer->height) {
        prepare(viewer, picture);
        return;
    }
    for (int i = 0; i < VIDEO_PLANES; i++) {
        UpdateTexture(viewer->planes[i], picture->planes[i]);
    }
}

// The biggest place in the window with the shape of the picture.
static Rectangle picture_area(const Viewer *viewer)
{
    float window_width = (float)GetScreenWidth();
    float window_height = (float)GetScreenHeight();
    float scale_x = window_width / (float)viewer->width;
    float scale_y = window_height / (float)viewer->height;
    float scale = scale_x < scale_y ? scale_x : scale_y;
    float width = (float)viewer->width * scale;
    float height = (float)viewer->height * scale;
    return (Rectangle){(window_width - width) / 2, (window_height - height) / 2, width, height};
}

void viewer_draw(const Viewer *viewer)
{
    ClearBackground(BLACK);
    if (viewer->width == 0) {
        return;
    }
    Rectangle whole = {0, 0, (float)viewer->width, (float)viewer->height};
    BeginShaderMode(viewer->shader);
    for (int i = 0; i < VIDEO_PLANES; i++) {
        SetShaderValueTexture(viewer->shader, viewer->places[i], viewer->planes[i]);
    }
    DrawTexturePro(viewer->planes[0], whole, picture_area(viewer), (Vector2){0}, 0, WHITE);
    EndShaderMode();
}

void viewer_clear(Viewer *viewer)
{
    if (viewer->width > 0) {
        for (int i = 0; i < VIDEO_PLANES; i++) {
            UnloadTexture(viewer->planes[i]);
        }
        UnloadShader(viewer->shader);
    }
    *viewer = (Viewer){0};
}
