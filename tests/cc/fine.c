#include "bare.h"

int main(void) {
    bare_window(400, 300, "Fine");
    while (bare_frame()) bare_text("Hi");
    bare_quit();
}
