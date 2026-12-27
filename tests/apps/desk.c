/* What a desktop brings: file dialogs, dropped files, a second window, a close button. It writes down what it was told (log.h).
 * The words before the log file change what it does, see `is` below. */
#include "bare.h"
#include "log.h"
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#define chdir _chdir
#include <windows.h>
#include <process.h>
#else
#include <pthread.h>
#include <unistd.h>
#endif

#define FILTERS "Text:txt;md|Archive:tar.gz"

static int words;
static char **word;
static bool is(const char *w) {
    for (int i = 1; i < words; i++) if (!strcmp(word[i], w)) return true;
    return false;
}

/* The log can't have the whole path, which is another one on every computer. */
static void say_path(const char *what, const char *path) {
    if (!path) return;
    if (!*path) { say("%s cancelled", what); return; }
    bool full = path[0] == '/' || (path[0] && path[1] == ':' && path[2] == '\\' && !strchr(path, '/'));
    const char *name = path;
    for (const char *c = path; *c; c++) if (*c == '/' || *c == '\\') name = c + 1;
    FILE *f = is("read") ? fopen(path, "rb") : NULL;
    say("%s %s%s%s", what, full ? "" : "not a full path: ", name, f ? " with something in it" : "");
    if (f) fclose(f);
}

/* bare_window_focused has no answer for the main window, which has no handle: what is held goes with the focus. */
static void told(BareWindow second, bool *had, bool *over) {
    bool has = bare_window_focused(second);
    if (has != *had && is("focus")) say("second %s the keyboard", has ? "has" : "lost");
    *had = has;
    if (bare_files_over() != *over) *over = !*over, say(*over ? "files over" : "files gone");
}

/* Another thread ends the process. */
#ifdef _WIN32
static void nap(int ms) { Sleep((DWORD)ms); }
static void exit_there(void *ms) { nap(*(int *)ms); exit(0); }
static void exit_elsewhere(int *ms) { _beginthread(exit_there, 0, ms); }
#else
static void nap(int ms) { usleep((useconds_t)ms * 1000); }
static void *exit_there(void *ms) { nap(*(int *)ms); exit(0); }
static void exit_elsewhere(int *ms) {
    pthread_t thread;
    pthread_create(&thread, NULL, exit_there, ms);
}
#endif

static void second_ui(BareWindow w) {
    static bool held;           /* the keyboard */
    static char text[32];
    static bool carried;
    bool has = bare_window_focused(w), gone = is("pop") && held && !has;   /* as a menu does */
    held = has;
    bare_column(.padding = 10, .gap = 6) {
        if (bare_button("Close me").clicked) gone = true;
        if (bare_button("Ask and close").clicked) bare_file_dialog(BARE_ID("open"), BARE_FILE_OPEN, NULL, NULL), gone = true;
        if (bare_button("On press").pressed) gone = true;
        if (bare_button("On hover").hovered) gone = true;
        if (bare_button("Tell").clicked) say("told in the second window");
        if (bare_button("Hide me").clicked) bare_window_show(w, false);
        if (bare_input(text, sizeof text, .label = "Two letters", .width = 120).changed && strlen(text) == 2) gone = true;
        BareState grip = bare_box(.id = BARE_ID("grip"), .width = 40, .height = 20, .color = bare_theme()->accent);
        if (grip.pressed && carried && bare_mouse().x > grip.rect.x + 60) gone = true;
        carried = grip.pressed;
        if (is("twins")) bare_button("One", .id = BARE_ID("same")), bare_button("Two", .id = BARE_ID("same"));
        if (is("noisy")) bare_image_free(12345);
        if (bare_key_pressed(BARE_KEY_ESCAPE)) say("esc in the second window");
        bare_text("Only here", .size = 16);
    }
    if (gone) say("second window closed"), bare_window_free(w);
}

static BareWindow open_second(void) {
    return bare_window_new(.width = 300, .height = 420, .title = "Second", .no_focus = is("overlay") || is("no-keyboard"), .frameless = is("overlay"),
                           .click_through = is("through"));
}

int main(int argc, char **argv) {
    log_open(argc, argv);
    words = argc - 1, word = argv;
    if (is("elsewhere") && chdir("..")) return 9;   /* paths are the tool's, whatever the app does */
    BareWindow second = is("before") ? open_second() : 0;
    if (is("anchored") ? !bare_window_with(.width = 200, .height = 100, .title = "Desk", .anchor = BARE_MIDDLE)
                       : !bare_window_with(.width = is("small") ? 200 : 760, .height = is("small") ? 100 : 420, .title = "Desk", .min_width = 150,
                                           .min_height = 80, .fixed = is("fixed"),
                                           .zoom = is("zoom") ? 1.5f : 0)) return 1;
    BareVec2 size = bare_window_size();
    if (is("guard")) bare_window_guard_close(true);
    if (is("two")) second = open_second();
    BareWindow many[2] = { 0 };
    if (is("many")) for (int i = 0; i < 2; i++) many[i] = bare_window_new(.width = 100, .height = 80, .title = "Same");
    bool asked = false, had = false, over = false, both = false;
    int late = 0, count = 0, frames = 0;
    double ends_at = -1;
    while (bare_frame()) {
        frames++;
        BareVec2 now = bare_window_size();
        const char *pop = !is("pop") ? "" : bare_window_open(second) ? ", the pop-up is open" : ", the pop-up is closed";
        if (now.x != size.x || now.y != size.y) say("size %.0fx%.0f%s", now.x, now.y, pop), size = now;
        told(second, &had, &over);
        say_path("open", bare_file_chosen(BARE_ID("open")));
        say_path("save", bare_file_chosen(BARE_ID("save")));
        say_path("folder", bare_file_chosen(BARE_ID("folder")));
        if (frames == 1 && is("dialog-first")) bare_file_dialog(BARE_ID("open"), BARE_FILE_OPEN, NULL, NULL);
        if (bare_window_close_asked()) asked = true, say("asked to close%s", pop);
        if (bare_key_pressed(BARE_KEY_Q)) bare_quit_loop();
        if (bare_key_pressed(BARE_KEY_ESCAPE)) say("esc in the desk");
        if (late && --late == 0) bare_file_dialog(BARE_ID("open"), BARE_FILE_OPEN, FILTERS, NULL);
        if (late) bare_wake();
        bare_column(.padding = 10, .gap = 6) {
            if (asked) bare_row(.gap = 6) {
                bare_text("Really quit?", .size = 16);
                if (bare_button("Yes").clicked) bare_window_close();
                if (bare_button("No").clicked) asked = false;
            }
            bare_row(.gap = 6) {
                if (bare_button("Open").clicked) bare_file_dialog(BARE_ID("open"), BARE_FILE_OPEN, FILTERS, NULL);
                if (bare_button("Open any").clicked) bare_file_dialog(BARE_ID("open"), BARE_FILE_OPEN, NULL, NULL);
                if (bare_button("Open wrongly").clicked) bare_file_dialog(BARE_ID("open"), BARE_FILE_OPEN, "Text:*.txt", NULL);
                if (bare_button("Save").clicked) bare_file_dialog(BARE_ID("save"), BARE_FILE_SAVE, FILTERS, "Untitled.md");
                if (bare_button("Folder").clicked) bare_file_dialog(BARE_ID("folder"), BARE_FILE_FOLDER, NULL, NULL);
            }
            bare_row(.gap = 6) {
                if (bare_button("Late").clicked) late = 4;
                if (bare_button("Both").clicked) both = true;
                if (both) {
                    both = false;
                    bare_file_dialog(BARE_ID("open"), BARE_FILE_OPEN, NULL, NULL);
                    bare_file_dialog(BARE_ID("save"), BARE_FILE_SAVE, NULL, NULL);
                }
                if (bare_button("Ask and quit").clicked) bare_file_dialog(BARE_ID("open"), BARE_FILE_OPEN, NULL, NULL), bare_quit_loop();
                if (bare_button("Second").clicked) second = open_second();
                if (bare_button("Quit").clicked) {
                    bare_quit_loop();
                    if (is("late-mistake")) bare_button("One", .id = BARE_ID("same")), bare_button("Two", .id = BARE_ID("same"));
                }
                if (bare_button("Quit in a second").clicked) ends_at = bare_time() + 1;
                if (bare_button("Exit").clicked) exit(0);
            }
            if (ends_at >= 0) { if (bare_time() >= ends_at) bare_quit_loop(); else bare_wake_in((float)(ends_at - bare_time())); }
            bare_row(.gap = 6) {
                BareState left = bare_box(.id = BARE_ID("left"), .width = 100, .height = 60, .color = bare_theme()->accent);
                BareState right = bare_box(.id = BARE_ID("right"), .width = 100, .height = 60, .color = bare_theme()->border);
                const char *path = is("deaf") ? NULL : bare_file_dropped();
                if (path) say_path(left.hovered ? "left got" : right.hovered ? "right got" : "the window got", path);
                if (path && is("place")) say("at %.0f,%.0f", bare_mouse().x, bare_mouse().y);
            }
            bare_textf("Clicks %d", count);
            if (is("same-text")) bare_text("Only here", .size = 16);
            static int soon = 0, later = 300;
            if (bare_button("Exit elsewhere").clicked) for (exit_elsewhere(&soon);;) nap(20);   /* never comes back */
            if (bare_button("Exit in between").clicked) exit_elsewhere(&later);
            if (bare_button("Count").clicked) count++;
            static char name[32];
            if (bare_input(name, sizeof name, .label = "Name", .width = 120).changed) say("name %s", name);
        }
        bool was_open = bare_window_open(second);
        if (bare_use(second)) second_ui(second);
        if (was_open && !bare_window_open(second) && is("again")) many[0] = bare_window_new(.width = 100, .height = 80, .title = "Next");
        for (int i = 0; i < 2; i++) if (bare_use(many[i])) bare_text("One of two", .size = 16);
    }
    say("closed");
    if (is("late-crash")) { volatile int *nowhere = NULL; *nowhere = 1; }
    if (is("no-quit")) return 0;
    bare_quit();
    return is("code") ? 3 : 0;
}
