#include "raylib.h"

int main(void)
{
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT);
    InitWindow(960, 600, "Patchcord");
    if (!IsWindowReady()) {
        return 1;
    }

    while (!WindowShouldClose()) {
        BeginDrawing();
        ClearBackground(RAYWHITE);
        DrawText("Patchcord", 40, 40, 40, DARKGRAY);
        EndDrawing();
    }

    CloseWindow();
    return 0;
}
