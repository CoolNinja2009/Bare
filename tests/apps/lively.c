/* What changes while it is used: names, rows that move up during a drag, lists that don't stay where they are scrolled to, a picture
 * that loads, a window that closes. A word before the log file: one for the ghost, or glide (swapping), or live and glide in one word
 * (ranks). */
#include "bare.h"
#include "log.h"
#include <string.h>

static char picture[1024];

static BareState place(float x, float y, const char *label, BareBox b) {
    b.position = BARE_ABSOLUTE;
    b.x = x, b.y = y;
    BareState s = bare_button_(label, &b, __FILE__, __LINE__);
    if (s.clicked) say("%s clicked%s", label, s.double_clicked ? " double" : "");
    return s;
}

/* Beside the log file, large enough to take longer than a frame. */
static bool write_picture(const char *log) {
    enum { SIDE = 1500 };
    static unsigned char head[54] = { 'B', 'M', [10] = 54, [14] = 40, [18] = SIDE & 255, SIDE >> 8, [22] = SIDE & 255, SIDE >> 8, [26] = 1, [28] = 24 };
    static unsigned char row[SIDE * 3];
    snprintf(picture, sizeof picture, "%s.bmp", log);
    FILE *f = fopen(picture, "wb");
    if (!f) return false;
    fwrite(head, 1, sizeof head, f);
    for (int y = 0; y < SIDE; y++) fwrite(row, 1, sizeof row, f);
    return !fclose(f);
}

/* 1000 rows. index: each says which it is. stuck: whoever scrolls it finds it at the top again. */
static void list(const char *name, float x, bool index, bool stuck) {
    bare_column(.id = bare_id(name), .position = BARE_ABSOLUTE, .x = x, .y = 200, .width = 120, .height = 150, .scroll = BARE_SCROLL_Y,
                .a11y = { .role = BARE_ROLE_LIST, .label = name }) {
        if (stuck && bare_this().scroll.y != 0) bare_scroll_to(bare_id(name), -1, 0, true);
        bare_visible(i, 1000, 30) {
            char label[32];
            snprintf(label, sizeof label, "%s %d", name, i);
            if (bare_list_item(label, false, .id = bare_id_index(name, (uint32_t)i), .height = 30,
                               .a11y.index = index ? i + 1 : 0, .a11y.count = index ? 1000 : 0).clicked) say("%s", label);
        }
    }
}

/* The row that is dragged leaves its place, and those below it move up. */
static void sortable(void) {
    static int held = -1;
    static BareRect at[5];
    BareVec2 m = bare_mouse();
    int now = -1;
    bare_column(.position = BARE_ABSOLUTE, .x = 10, .y = 400, .width = 150) {
        for (int i = 0; i < 5; i++) {
            BareBox b = { .id = BARE_IDI("sort", i), .width = 150, .height = 30, .color = BARE_RGB(60, 60, 90), .cursor = BARE_CURSOR_MOVE };
            if (held == i) b.position = BARE_ABSOLUTE, b.x = m.x - 85, b.y = m.y - 415;
            BareState s = bare_box_(&b, __FILE__, __LINE__);
            at[i] = s.rect;
            if (s.pressed) now = i;
        }
    }
    if (held >= 0 && now < 0)
        for (int i = 0; i < 5; i++)
            if (i != held && m.y >= at[i].y && m.y < at[i].y + at[i].h) say("row %d dropped on row %d", held, i);
    held = now;
}

static bool on(BareRect r, BareVec2 p) { return p.x >= r.x && p.y >= r.y && p.x < r.x + r.w && p.y < r.y + r.h; }

static BareRect spot(BareId id, float x, float y, float w, float h) {
    return bare_box(.id = id, .position = BARE_ABSOLUTE, .x = x, .y = y, .width = w, .height = h, .color = BARE_RGB(60, 90, 60)).rect;
}

/* A picture of the token goes with the mouse, how: through (the mouse goes through it, but not through its text), snappy or smooth (it
 * follows on a spring), wobble (it never rests), fenced (it can't go further right or down than the edge's corner). During the drag a veil
 * lies over the second zone. The round one and the strip, of which 4 px are in view, only count where they are really hit. */
static void ghost(const char *how) {
    static const char *const names[] = { "in the zone", "in the second zone", "near", "far", "on the dot", "on the sly one", "on the edge",
                                         "on the round one", "on the strip" };
    static bool was, close;
    static int dodges, frames;
    BareVec2 m = bare_mouse();
    BareState token = bare_box(.id = BARE_ID("token"), .position = BARE_ABSOLUTE, .x = 200, .y = 400, .width = 60, .height = 40,
                               .color = BARE_RGB(90, 60, 60));
    BareRect at[] = {
        spot(BARE_ID("zone"), 300, 400, 80, 60), spot(BARE_ID("second"), 400, 400, 80, 60), spot(BARE_ID("near"), 278, 400, 22, 60),
        spot(BARE_ID("far"), 400, 468, 80, 20), spot(BARE_ID("dot"), 270, 465, 4, 4),
        spot(BARE_ID("sly"), dodges % 2 ? 400.0f : 300.0f, 355, 60, 30),   /* it goes aside when the mouse comes */
        spot(BARE_ID("edge"), 500, 100, 40, 20),
        bare_box(.id = BARE_ID("round"), .position = BARE_ABSOLUTE, .x = 560, .y = 100, .width = 8, .height = 8, .radius = 4,
                 .color = BARE_RGB(60, 90, 60)).rect,
        { 600, 100, 4, 40 },
    };
    bare_stack(.position = BARE_ABSOLUTE, .x = 600, .y = 100, .width = 4, .height = 40, .clip = true) {
        bare_box(.id = BARE_ID("strip"), .width = 60, .height = 40, .color = BARE_RGB(60, 90, 60));
    }
    if (token.pressed && on(at[5], m) && !close) dodges++;
    close = token.pressed && on(at[5], m);
    if (token.pressed) {
        bare_box(.id = BARE_ID("veil"), .position = BARE_ABSOLUTE, .x = 395, .y = 395, .width = 90, .height = 70, .color = BARE_RGB(9, 9, 9));
        BareBox b = { .position = BARE_ABSOLUTE, .x = m.x - 20, .y = m.y - 10, .color = BARE_RGB(120, 60, 60) };
        if (!strcmp(how, "fenced")) b.x = b.x > 500 ? 500 : b.x, b.y = b.y > 100 ? 100 : b.y;
        b.passthrough = !strcmp(how, "through");
        if (!strcmp(how, "snappy")) b.animate_layout = BARE_SPRING_SNAPPY;
        if (!strcmp(how, "smooth")) b.animate_layout = BARE_SPRING_SMOOTH;
        if (!strcmp(how, "wobble")) bare_continuous(true), b.x -= (float)(++frames % 7) * 5, b.y -= (float)(frames % 3) * 5;
        b.dir = BARE_ROW;
        bare_open_(&b, __FILE__, __LINE__);
        bare_text("A token", .size = 16);
        bare_close_();
    }
    if (was && !token.pressed) {
        int i = 0;
        while (i < 9 && !(on(at[i], m) && (i != 7 || (m.x - 564) * (m.x - 564) + (m.y - 104) * (m.y - 104) <= 16))) i++;
        if (i == 9) say("token dropped outside");
        else say("token dropped %s", names[i]);
    }
    was = token.pressed;
}

/* A panel floats over two places. It holds the chip and stays where it is, but it grows while the chip is held. */
static void panel(void) {
    static bool was;
    spot(BARE_ID("below"), 690, 410, 40, 40);
    spot(BARE_ID("lower"), 690, 480, 40, 40);
    bare_row(.id = BARE_ID("panel"), .position = BARE_ABSOLUTE, .x = 610, .y = 400, .width = 150, .height = was ? 150.0f : 60.0f, .padding = 10,
             .color = BARE_RGB(50, 50, 50)) {
        bool held = bare_box(.id = BARE_ID("chip"), .width = 30, .height = 30, .color = BARE_RGB(200, 150, 0)).pressed;
        if (was && !held) say("chip let go");
        was = held;
    }
}

/* Rows with a grip at their left end. The one that is held only goes up and down, over the others. */
static void grips(void) {
    static int held = -1;
    static float from;
    static BareRect at[3];
    BareVec2 m = bare_mouse();
    int now = -1;
    for (int k = 0; k < 4; k++) {
        int i = k < 3 ? k : held;   /* the held one last, on top */
        if (i < 0 || (k < 3 && k == held)) continue;
        bare_row(.id = BARE_IDI("bar", i), .position = BARE_ABSOLUTE, .x = 200, .y = 480 + 35.0f * (float)i + (k == 3 ? m.y - from : 0),
                 .width = 200, .height = 30, .color = BARE_RGB(60, 60, 120)) {
            if (k < 3) at[i] = bare_this().rect;
            if (bare_box(.id = BARE_IDI("grip", i), .width = 20, .height = 30, .color = BARE_RGB(160, 160, 160)).pressed) now = i;
        }
    }
    if (held >= 0 && now < 0)
        for (int i = 0; i < 3; i++) if (i != held && m.y >= at[i].y && m.y < at[i].y + at[i].h) say("bar %d dropped on bar %d", held, i);
    if (held < 0) from = m.y;
    held = now;
}

/* The row that is held changes places with the one under the mouse, at once. */
static void swapping(bool glide) {
    static int order[4] = { 0, 1, 2, 3 }, held = -1;
    BareVec2 m = bare_mouse();
    int now = -1;
    bare_column(.id = BARE_ID("swapping"), .position = BARE_ABSOLUTE, .x = 500, .y = 400, .width = 100, .height = 160) {
        for (int k = 0; k < 4; k++) {
            BareBox b = { .id = BARE_IDI("swap", order[k]), .width = 100, .height = 40, .color = BARE_RGB(90, 90, 30) };
            if (glide) b.animate_layout = BARE_EASE(0.3f, BARE_LINEAR);
            if (bare_box_(&b, __FILE__, __LINE__).pressed) now = order[k];
        }
    }
    int to = (int)((m.y - 400) / 40);
    for (int k = 0; k < 4 && now >= 0 && m.y >= 400 && to < 4; k++) {
        if (order[k] != now || k == to) continue;
        order[k] = order[to], order[to] = now;
        break;
    }
    if (held >= 0 && now < 0) say("order %d %d %d %d", order[0], order[1], order[2], order[3]);
    held = now;
}

/* Three rows with a handle. The held one goes up and down only and never leaves the list. It takes the place that the mouse is in: live at
 * once, else when it is let go. */
static void ranks(bool live, bool glide) {
    static int order[3] = { 0, 1, 2 }, held = -1;
    static float grab;
    BareVec2 m = bare_mouse();
    int now = -1, slot = m.y < 100 ? 0 : m.y < 140 ? 1 : 2;
    bare_stack(.id = BARE_ID("ranks"), .position = BARE_ABSOLUTE, .x = 640, .y = 60, .width = 150, .height = 120) {
        for (int k = 0; k < 6; k++) {   /* the held one last, on top */
            int i = order[k % 3];
            float y = 40.0f * (float)(k % 3);
            if ((i == held) != (k >= 3)) continue;
            if (i == held) y = m.y - grab < 60 ? 0 : m.y - grab > 140 ? 80 : m.y - grab - 60;
            BareBox b = { .id = BARE_IDI("rank", i), .position = BARE_ABSOLUTE, .y = y, .width = 150, .height = 40, .dir = BARE_ROW,
                          .color = BARE_RGB(30, 90, 90) };
            if (glide && i != held) b.animate_layout = BARE_EASE(0.3f, BARE_LINEAR);
            bare_open_(&b, __FILE__, __LINE__);
            if (bare_box(.id = BARE_IDI("handle", i), .width = 20, .height = 40, .color = BARE_RGB(160, 160, 160)).pressed) {
                now = i;
                if (held < 0) grab = m.y - 60 - y;
            }
            bare_close_();
        }
    }
    for (int k = 0; k < 3 && held >= 0 && (live || now < 0); k++) {
        if (order[k] != held) continue;
        for (; k < slot; k++) order[k] = order[k + 1];
        for (; k > slot; k--) order[k] = order[k - 1];
        order[slot] = held;
        break;
    }
    if (held >= 0 && now < 0) say("ranks %d %d %d", order[0], order[1], order[2]);
    held = now;
}

/* What scrolls is around the list, not the list. */
static void inner_list(void) {
    bare_column(.position = BARE_ABSOLUTE, .x = 600, .y = 200, .width = 120, .height = 100, .scroll = BARE_SCROLL_Y) {
        bare_column(.id = BARE_ID("inner"), .width = BARE_GROW, .focusable = true, .a11y = { .role = BARE_ROLE_LIST, .label = "Inner" }) {
            for (int i = 0; i < 10; i++) {
                char label[32];
                snprintf(label, sizeof label, "Inner %d", i);
                if (bare_list_item(label, false, .id = BARE_IDI("inner", i), .height = 30).clicked) say("inner %d", i);
            }
        }
    }
}

int main(int argc, char **argv) {
    log_open(argc, argv);
    const char *how = argc > 2 ? argv[1] : "";
    if (argc < 2 || !write_picture(argv[argc - 1]) || !bare_window(800, 600, "Lively")) return 1;
    bool morphed = false, checked = false, playing = false, over = false, load = false, told = false;
    static char code[32];
    BareWindow other = 0;
    while (bare_frame()) {
        bare_stack(.width = BARE_GROW, .height = BARE_GROW) {
            if (place(10, 10, playing ? "Pause" : "Play", (BareBox){ .id = BARE_ID("play") }).clicked) playing = !playing;
            over = place(150, 10, over ? "Buy it now" : "Buy", (BareBox){ .id = BARE_ID("buy") }).hovered;
            if (morphed) bare_checkbox("Morph", &checked, .id = BARE_ID("morph"), .position = BARE_ABSOLUTE, .x = 300, .y = 80);
            else if (place(300, 80, "Morph", (BareBox){ .id = BARE_ID("morph") }).clicked) morphed = true;
            if (place(300, 10, "Load", (BareBox){ 0 }).clicked) load = true;
            if (load) {
                bool failed = bare_picture_failed(picture, (BarePictureOptions){ .still = true });
                if (bare_picture(picture, .still = true) || failed) {
                    if (!told) told = true, say("picture %s", failed ? "failed" : "loaded");
                    place(400, 10, "Loaded", (BareBox){ 0 });
                }
            }
            if (place(500, 10, "Another", (BareBox){ 0 }).clicked) other = bare_window_new(.width = 200, .height = 100, .title = "Other");
            if (place(620, 10, "Closer", (BareBox){ 0 }).pressed) bare_window_close();   /* the button is still down */
            bare_column(.position = BARE_ABSOLUTE, .x = 10, .y = 80, .width = 200) {
                if (bare_input(code, sizeof code, .label = "Code", .width = BARE_GROW).changed) say("code %s", code);
                if (code[0] && code[1]) bare_window_close();
            }
            list("plain", 10, false, false);
            list("indexed", 150, true, false);
            list("stuck", 290, false, true);
            list("stuck_indexed", 430, true, true);
            sortable();
            ghost(how);
            panel();
            grips();
            swapping(!strcmp(how, "glide"));
            ranks(strstr(how, "live") != NULL, strstr(how, "glide") != NULL);
            inner_list();
        }
        if (other && bare_use(other)) bare_text("Other", .size = 14);
    }
    bare_quit();
    return 0;
}
