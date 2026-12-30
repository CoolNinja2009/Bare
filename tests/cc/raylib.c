#include "bare.h"

int main(void) {
    bare_window(400, 300, "Raylib");
    while (bare_frame()) {
        BeginDrawing();
        DrawText("Hi", 10, 10, 20, BARE_WHITE);
    }
    bare_quit();
}
