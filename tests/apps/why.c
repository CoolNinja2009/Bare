/* What `bare test` explains from what it saw: a thing that was there and left, a text that is almost the wanted one, a control that the app
 * set back, Enter that does nothing. The first argument says which; one that ends in -right is the same app, repaired as the hint says. */
#include "bare.h"
#include <stdlib.h>
#include <string.h>

static const char *how;
static bool is(const char *name) { return !strcmp(how, name); }
static bool starts(const char *name) { return !strncmp(how, name, strlen(name)); }

static void left(void) {
    static bool asking, blink;
    static int frame;
    static double toast = -1;
    if (++frame == 1) bare_text("Welcome", .size = 14);
    if (frame <= 2) bare_text("Loading", .size = 14);
    if (asking) bare_text("Are you sure?", .size = 14);
    else bare_text("Report.txt", .size = 14);
    if (bare_button("Delete").clicked) asking = true;
    if (bare_button("No").clicked) asking = is("left-right") ? false : asking;
    if (bare_button("Copy").clicked) toast = bare_time();
    if (toast >= 0 && bare_time() - toast < 2) bare_text("Copied", .size = 14), bare_wake_in(0.1f);
    if (bare_button("Blink").clicked) blink = true;
    if (blink && bare_every(1)) bare_text("Now", .size = 14), blink = false;
    static int pears;
    if (bare_button("Add").clicked) pears++;
    if (bare_button("Remove").clicked) pears -= 2;
    bare_text(bare_fmt("Pears: %d", pears), .size = 14);
}

static void counts(void) {
    static int up, down = 5, ready;
    if (is("counts-right")) up = 0, down = 10;
    for (int i = 0; i < 5; i++) up++, down--;
    if (ready < 2) ready++;   /* the app is ready in its second frame */
    if (is("counts-clock")) bare_every(1);
    bare_text(bare_fmt("%d of 5", up), .size = 14);
    bare_text(bare_fmt("Left: %d", down), .size = 14);
    bare_text(bare_fmt("%d out of 6", down), .size = 14);
    bare_text(bare_fmt("Ready: %d", ready), .size = 14);
}

static void almost(void) {
    bool right = is("almost-right");
    bare_text(right ? "Total: 0" : "Total: $0", .size = 14);
    bare_text(right ? "Buy milk" : "Buy milk\n", .size = 14);
    bare_text(right ? "Tip: 10%" : "Tip: 10", .size = 14);
    bare_text(right ? "Hello world" : "Hello  world", .size = 14);
    bare_text(right ? "Are you sure?" : "Are You Sure?", .size = 14);
    bare_text(right ? "Apples: 0" : "Apples: %d", .size = 14);
    bare_text("Apple", .size = 14);
    bare_text("Done!", .size = 14);
    bare_text("Done.", .size = 14);
    (void)bare_button(right ? "Save as..." : "Save as", .id = BARE_ID("as"));
    if (right) { bare_text(bare_fmt("Milk: %d", 6), .size = 14); return; }
    bare_row(.gap = 8) {
        bare_text("Milk:", .size = 14);
        (void)bare_button("-");
        bare_text("6", .size = 14);
        (void)bare_button("+");
    }
    bare_row() { bare_text("5", .size = 14), bare_text(" of ", .size = 14), bare_text("7", .size = 14); }
    bare_row() { bare_text("Good", .size = 14), bare_text("morning", .size = 14); }
    bare_text("Bread:", .size = 14);
    bare_text("Apple pie", .size = 14);
    bare_text("9", .size = 14);
}

static void undone(void) {
    static int volume = 40, steps = 20;
    static bool mute, dark, wifi = true, sound;
    static char name[32], amount[32], todo[32], last[64] = "nothing";
    bare_text(bare_fmt("Volume: %d", volume), .size = 14);
    bare_slider(&volume, 0, 100, .label = "Volume", .width = 200);
    if (bare_button("Mute").clicked) { if (is("undone-right")) volume = 0; else mute = true; }
    if (mute) volume = 0;
    bare_slider(&steps, 0, 100, .label = "Steps", .width = 200);
    steps = steps / 10 * 10;
    bare_text(bare_fmt("Steps: %d", steps), .size = 14);
    bare_checkbox("Dark", &dark);
    if (!is("undone-right")) dark = false;
    bare_checkbox("Wifi", &wifi);
    if (bare_checkbox("Sound", &sound)) strcpy(last, "sound");
    if (bare_button("Reset").clicked) sound = false;   /* the user's own wish */
    bare_input(name, sizeof name, .label = "Name", .width = 200);
    if (!is("undone-right")) name[0] = 0;
    bare_text(bare_fmt("Hello %s", name), .size = 14);
    if (bare_input(amount, sizeof amount, .label = "Amount", .width = 200).submitted) amount[0] = 0;
    BareState in = bare_input(todo, sizeof todo, .label = "Todo", .width = 200);
    if ((bare_button("Add").clicked || in.submitted) && todo[0]) strcpy(last, "added"), todo[0] = 0;
    bare_text(last, .size = 14);
}

static void enter(void) {
    static char celsius[32], silent[32], lines[64], shown[32];
    static bool quiet;
    static int frame;
    if (++frame == 1) bare_text("Old", .size = 14);
    bare_text("Ready.", .size = 14);
    BareState in = bare_input(celsius, sizeof celsius, .label = "Celsius", .width = 200);
    if (bare_button("Convert").clicked || (is("enter-right") && in.submitted)) strcpy(shown, bare_fmt("%.1f F", atof(celsius) * 9 / 5 + 32));
    bare_text(shown, .size = 14);
    if (bare_input(silent, sizeof silent, .label = "Other", .width = 200).submitted) strcpy(shown, "other");
    bare_input(lines, sizeof lines, .label = "Lines", .multiline = true, .width = 200);
    if (bare_checkbox("Quiet", &quiet)) {}
}

static void label(void) {
    static char a[32], b[32], c[32];
    bool right = is("label-right");
    bare_text("Celsius", .size = 14);
    bare_input(a, sizeof a, .placeholder = "Enter it", .label = right ? "Celsius" : NULL, .width = 200);
    bare_text("City:", .size = 14);
    if (is("label-two")) bare_input(b, sizeof b, .width = 200);
    bare_text("Settings", .size = 14);
    if (is("label-named")) bare_input(c, sizeof c, .label = "Path", .width = 200);
}

/* Two windows: what is done in one changes the other. */
static BareWindow tools;
static bool all_gone, cleared;
static void windows(void) {
    static char name[32];
    if (!all_gone) bare_text("Item 1", .size = 14);
    if (cleared) name[0] = 0, cleared = false;
    bare_input(name, sizeof name, .label = "Name", .width = 200);
    if (bare_button("Nothing").clicked) {}
}

static void tool_window(void) {
    if (!tools || !bare_use(tools)) return;
    if (bare_button("Delete all").clicked) all_gone = true;
    if (bare_button("Clear").clicked) cleared = true;
}

/* A number that goes on by itself, and is right to: it hasn't come as far as the script wants, or it is no count. */
static void goes_on(void) {
    static int percent, k;
    static float part;
    static const int dice[] = { 3, 5, 4, 6, 9, 8, 12, 10 };
    if (percent < 100) percent++;
    part += 0.01f;
    bare_text(bare_fmt("Loading %d%%", percent), .size = 14);
    bare_text(bare_fmt("Loaded %.0f %%", part * 100), .size = 14);
    bare_text(bare_fmt("Dice: %d", dice[k++ % 8]), .size = 14);
}

/* Ready, 3 seconds of Running, Ready: the app forgot to wake for the last. */
static void sleeps(void) {
    static double at;
    static bool runs;
    static int late;
    if (bare_button("Start").clicked) runs = true, at = bare_time();
    if (runs && bare_time() - at > 3 && ++late > (is("sleeps-right") ? 0 : 20)) runs = false;   /* more frames than the test draws by itself */
    if (runs && is("sleeps-right")) bare_every(1);
    bare_text(runs ? "Running" : "Ready", .size = 14);
}

static void board(void) {
    bare_row(.gap = 20) { bare_text("1", .size = 14), bare_text("0", .size = 14); }
    bare_row(.gap = 5) { bare_text("Left:", .size = 14), bare_text("-5", .size = 14); }
    bare_row(.gap = 5) { bare_text("Clock:", .size = 14), bare_text("09", .size = 14); }
    bare_row(.gap = 200) { bare_text("Price", .size = 14), bare_text("Total", .size = 14); }
    bare_text("Over", .size = 14);
    bare_text("Under", .size = 14);
}

static void fills(void) {
    static char name[300];
    static int step;
    if (bare_button("Fill").clicked) strcpy(name, "ann"), step = 1;
    bare_input(name, sizeof name, .label = "Name:", .width = 200);
    if (step == 1 && name[0] == 'a') name[0] = 'A', step = 2;
    if (strlen(name) > 110) name[0] = 0;   /* a long one */
}

int main(int argc, char **argv) {
    how = argc > 1 ? argv[1] : "";
    if (!bare_window(500, 700, "Why")) return 1;
    if (starts("windows")) tools = bare_window_new(.width = 200, .height = 150, .title = "Tools");
    while (bare_frame()) {
        bare_column(.padding = 16, .gap = 8) {
            if (starts("left")) left();
            else if (starts("counts")) counts();
            else if (starts("almost")) almost();
            else if (starts("undone")) undone();
            else if (starts("enter")) enter();
            else if (starts("windows")) windows();
            else if (starts("goes-on")) goes_on();
            else if (starts("sleeps")) sleeps();
            else if (starts("board")) board();
            else if (starts("fills")) fills();
            else label();
        }
        tool_window();
    }
    bare_quit();
    return 0;
}
