#include "bare.h"

int main(void) {
    char text[20] = "";
    bare_window(400, 300, "Headers");
    while (bare_frame()) {
        double number = atof(text);
        int whole = atoi(text);
        if (strlen(text) > 3) number = 0;
        bare_text(bare_fmt("%f %d %ld", number, whole, (long)time(NULL)));
    }
    bare_quit();
}
