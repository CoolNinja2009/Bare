/* windows.c: several windows in one app: this one, a see-through bar on top of everything that never takes the
 * keyboard, a popup, and as many more as you ask for.
 *   --many N    N small windows as well
 *   --churn N   opens and closes a window N times, then quits
 *   --wide      the bar as large as the monitor and always moving, to see what that costs
 *   --time      after five seconds, prints how many frames the bar drew and quits
 *   --glass     the bar bends the desktop behind it
 *   --blur      the system blurs the desktop behind two boxes at the bottom of the screen */
#include "bare.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int clicks;

static void bar_ui(bool wide) {
    bare_background((BareColor){ 0, 0, 0, 0 });
    bare_row(.align = BARE_CENTER, .justify = BARE_CENTER, .width = BARE_GROW, .height = BARE_GROW) {
        bare_row(.width = 440, .height = 48, .radius = 24, .padding = 12, .gap = 12, .align = BARE_CENTER,
                 .color = BARE_RGBA(20, 22, 28, 200), .shadow = BARE_SHADOW_SMALL) {
            bare_text("A bar on top", .size = 15, .color = BARE_WHITE);
            if (bare_button("Click").clicked) clicks++;
            char s[64];
            snprintf(s, sizeof s, "%d clicks%s", clicks, wide ? ", always moving" : "");
            bare_text(s, .size = 14, .color = BARE_WHITE);
        }
    }
    if (wide) bare_continuous(true);
}

static void glass_ui(void) {
    bare_background((BareColor){ 0, 0, 0, 0 });
    bare_row(.align = BARE_CENTER, .justify = BARE_CENTER, .width = BARE_GROW, .height = BARE_GROW)
        bare_row(.align = BARE_CENTER, .justify = BARE_CENTER, .width = 440, .height = 72, .radius = 36, .glass = BARE_GLASS)
            bare_text("The desktop, through glass", .size = 16, .color = BARE_WHITE);
}

/* The boxes that are blurred and the tint drawn over them are the same rectangles. */
static void blur_ui(bool moving) {
    bare_background((BareColor){ 0, 0, 0, 0 });
    float slide = moving ? 60 * sinf((float)bare_time() * 3) : 0;
    BareBlurBox boxes[] = { { { 60 + slide, 12, 300, 72 }, 36, 0 }, { { 380 + slide, 12, 80, 72 }, 16, 0 } };
    bool works = bare_window_blur(boxes, 2);
    for (int i = 0; i < 2; i++)
        bare_row(.position = BARE_ABSOLUTE, .x = boxes[i].rect.x, .y = boxes[i].rect.y, .width = boxes[i].rect.w, .height = boxes[i].rect.h,
                 .radius = boxes[i].radius, .color = BARE_RGBA(0, 0, 0, 60), .align = BARE_CENTER, .justify = BARE_CENTER) {
            if (i && bare_button("Close").clicked) bare_quit_loop();
            if (!i) bare_text(works ? "Blurred by the system" : "No blur here", .size = 16, .color = BARE_WHITE);
        }
    if (moving) bare_continuous(true);
}

int main(int argc, char **argv) {
    int many = 0, churn = 0;
    bool wide = false, glass = false, blur = false, timed = false;
    int frames = 0;
    double from = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--many") && i + 1 < argc) many = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--churn") && i + 1 < argc) churn = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--wide")) wide = true;
        else if (!strcmp(argv[i], "--glass")) glass = true;
        else if (!strcmp(argv[i], "--blur")) blur = true;
        else if (!strcmp(argv[i], "--time")) timed = true;
    }
    if (many > 32) many = 32;
    if (!blur && !bare_window(640, 420, "Windows")) return 1;   /* --blur is the bar alone */
    BareWindow bar = bare_window_new(.width = wide ? 1700 : 520, .height = wide ? 900 : 96, .title = "Bar", .frameless = true,
                                     .transparent = true, .topmost = true, .no_focus = true, .no_taskbar = true,
                                     .anchor = blur ? BARE_BOTTOM : BARE_TOP, .y = blur ? -8.0f : 8, .desktop_glass = glass);
    BareWindow popup = bare_window_new(.width = 280, .height = 160, .title = "Popup", .frameless = true, .hidden = true,
                                       .topmost = true, .no_taskbar = true, .anchor = BARE_MIDDLE);
    BareWindow small[32];
    for (int i = 0; i < many; i++)
        small[i] = bare_window_new(.width = 200, .height = 90, .title = "Small", .no_focus = true, .anchor = BARE_BOTTOM_LEFT,
                                   .x = 12 + (float)(i % 6) * 215, .y = -50 - (float)(i / 6) * 135);
    while (bare_frame()) {
        if (!blur) bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 28, .gap = 14) {
            char s[96];
            snprintf(s, sizeof s, "The bar was clicked %d times", clicks);
            bare_text("Several windows", .size = 28);
            bare_text(s, .size = 16);
            if (bare_button(bare_window_shown(popup) ? "Hide the popup" : "Show the popup").clicked)
                bare_window_show(popup, !bare_window_shown(popup));
            if (bare_window_open(bar) && bare_button("Close the bar").clicked) bare_window_free(bar);
        }
        if (churn > 0) {
            BareWindow w = bare_window_new(.width = 120, .height = 80, .title = "Churn", .no_focus = true, .no_taskbar = true,
                                           .transparent = churn & 1, .frameless = churn & 1, .anchor = BARE_BOTTOM_RIGHT);
            if (bare_use(w)) bare_text("Hello", .size = 20);
            bare_window_free(w);
            bare_wake();
            if (--churn == 0) bare_quit_loop();
        }
        if (bare_use(bar)) {
            if (glass) glass_ui();
            else if (blur) blur_ui(wide || timed);
            else bar_ui(wide);
            if (timed) {
                bare_continuous(true);
                if (++frames == 30) from = bare_time();   /* past the start */
                if (bare_time() > 5) {
                    printf("%.1f frames a second\n", (frames - 30) / (bare_time() - from));
                    bare_quit_loop();
                }
            }
        }
        if (bare_use(popup))
            bare_row(.align = BARE_CENTER, .justify = BARE_CENTER, .width = BARE_GROW, .height = BARE_GROW) bare_text("A popup", .size = 20);
        for (int i = 0; i < many; i++)
            if (bare_use(small[i])) bare_row(.align = BARE_CENTER, .justify = BARE_CENTER, .width = BARE_GROW, .height = BARE_GROW) bare_text("Small", .size = 16);
    }
    bare_quit();
    return 0;
}
