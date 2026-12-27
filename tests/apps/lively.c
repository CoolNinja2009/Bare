/* What changes while it is used: names, rows that move up during a drag, lists that don't stay where they are scrolled to, a picture
 * that loads, a window that closes. */
#include "bare.h"
#include "log.h"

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

int main(int argc, char **argv) {
    log_open(argc, argv);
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
        }
        if (other && bare_use(other)) bare_text("Other", .size = 14);
    }
    bare_quit();
    return 0;
}
