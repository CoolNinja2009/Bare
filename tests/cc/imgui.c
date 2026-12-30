#include "bare.h"

int main(void) {
    bare_window(400, 300, "ImGui");
    while (bare_frame()) {
        if (ImGui::Button("Save")) break;
    }
    bare_quit();
}
