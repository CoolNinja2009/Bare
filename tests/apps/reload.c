/* Loads a file in every frame, the mistake that Bare names. The first argument says which kind; "once" does it right. */
#include "bare.h"
#include <string.h>

#define PICTURE BARE_TEST_ROOT "/examples/assets/avatar.png"

int main(int argc, char **argv) {
    const char *what = argc > 1 ? argv[1] : "";
    if (!bare_window(300, 200, "Reload")) return 1;
    BareImage once = !strcmp(what, "once") ? bare_image_load(PICTURE) : 0;
    while (bare_frame()) {
        bare_column(.padding = 20, .gap = 10) {
            bare_text("Hello", .size = 14);
            if (once) bare_box(.width = 20, .height = 20, .image = once);
            if (!strcmp(what, "image")) bare_box(.width = 20, .height = 20, .image = bare_image_load(PICTURE));
            if (!strcmp(what, "font")) bare_text("In a font", .font = bare_font_load(BARE_TEST_ROOT "/assets/fonts/" BARE_TEST_FONT));
            if (!strcmp(what, "doc")) bare_doc_free(bare_doc_load(BARE_TEST_ROOT "/tests/apps/reload.c"));
            if (!strcmp(what, "sound")) bare_sound_load("no/such.wav");   /* a missing file counts like one that exists */
        }
    }
    bare_quit();
    return 0;
}
