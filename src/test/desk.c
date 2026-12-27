/* desk.c: see desk.h. What a user couldn't do here is a failure too, and what he would be asked by the system on the way is taken as
 * confirmed (replace this file?). */
#include "desk.h"
#include "aim.h"
#include "events.h"
#include "paths.h"
#include "picture.h"
#include "run.h"
#include "../backend/headless/headless.h"
#include "../core/internal.h"
#include <math.h>
#include <string.h>

#define SHOT_FRAMES 3       /* an app that draws a window only every other frame */

enum { OPEN, SAVE, FOLDER };   /* BareFileDialog */

static struct {
    const BareScript *script;
    int  used, given;       /* the answers before `used` are used up, those before `given` have been given: indices of the script */
    bool told;              /* the app has had a frame with its dialog open */
    /* the running command */
    const BareCommand *c;
    int   step;
    bool  sent;
    void *window;
    float was_w, was_h;
} d;

void bare__desk_script(const BareScript *s) {
    memset(&d, 0, sizeof d);
    d.script = s;
}

void bare__desk_begin(const BareCommand *c) {
    d.c = c;
    d.step = 0;
    d.sent = false;
    d.window = NULL;
}

bool bare__desk_sent(void) { return d.sent; }

/* ---- file dialogs ---------------------------------------------------------------- */

int bare__desk_unused(void) {
    for (int i = d.used; i < d.given; i++) if (d.script->at[i].kind == BARE_CMD_ANSWER) return i;
    return -1;
}

void bare__desk_say_unused(void) { bare__test_fail("no file dialog came for this answer: the app never asked"); }

/* The endings of all filters: the user can choose any of them. They are read as platform_sdl3.c does: "Text:txt;md|All:*", 16 at most.
 * false: SDL shows no dialog for such a filter, and tells the app that it was cancelled. *any: every file is shown. */
static bool read_filters(const char *s, char *list, size_t size, bool *any) {
    size_t n = 0;
    int filters = 0;
    list[0] = 0;
    *any = false;
    while (*s && filters < 16) {
        const char *end = strchr(s, '|'), *colon = strchr(s, ':');
        if (!end) end = s + strlen(s);
        if (colon && colon < end) {
            const char *p = colon + 1;
            filters++;
            if (end - p == 1 && *p == '*') {
                *any = true;
            } else {
                for (const char *part = p;; p++) {
                    if (p < end && *p != ';') {
                        bool fine = (*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') || strchr("-_.", *p);
                        if (!fine) return false;
                        continue;
                    }
                    if (p == part) return false;
                    int k = snprintf(list + n, size - n, "%s.%.*s", n ? ", " : "", (int)(p - part), part);
                    if (k < 0 || (size_t)k >= size - n) return false;
                    n += (size_t)k;
                    if (p >= end) break;
                    part = p + 1;
                }
            }
        }
        s = *end ? end + 1 : end;
    }
    if (!filters) *any = true;
    return true;
}

static char lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }

/* list: ".txt, .tar.gz". Letters of both cases are the same to every system's dialog. */
static bool ends_in_one(const char *path, const char *list) {
    size_t n = strlen(path);
    for (const char *s = list; *s;) {
        size_t len = strcspn(s, ",");
        bool same = len < n;
        for (size_t i = 0; same && i < len; i++) same = lower(path[n - len + i]) == lower(s[i]);
        if (same) return true;
        s += len;
        s += strspn(s, ", ");
    }
    return false;
}

static void say_kind(const BareHeadlessDialog *ask) {
    static char list[2048];
    bool any;
    if (ask->kind == FOLDER) { bare__test_line("  dialog   it picks a folder"); return; }
    if (!read_filters(ask->filters, list, sizeof list, &any)) any = true;
    bare__test_line("  dialog   it %s a file%s%s", ask->kind == SAVE ? "saves" : "opens", any ? "" : " that ends in ", any ? "" : list);
}

void bare__desk_say_dialog(bool started) {
    if (started) bare__test_fail("the app opened a file dialog: put answer-dialog \"path\" before this line");
    else bare__test_fail("the app opened a file dialog when it started: put answer-dialog \"path\" in the first line");
    if (bare__headless_dialog()) say_kind(bare__headless_dialog());
}

/* true: failed. Windows would find the file all the same, but no dialog gives an app such a name. */
static bool loses_end(const char *path) {
    if (!bare__path_loses_end(path)) return false;
    bare__test_fail("%s has a name in it that ends in a dot or a space: Windows doesn't keep that", path);
    return true;
}

/* Would the user get this path out of the dialog? false: failed. */
static bool can_answer(const BareHeadlessDialog *ask, const BareCommand *c, char *full, size_t size) {
    static char list[2048], in[BARE_PATH_BYTES];
    const char *path = c->text;
    bool any = true, ok = false, look = false;
    if (loses_end(path)) {
        full[0] = 0;
    } else if (!bare__path_full(path, full, size)) {
        bare__test_fail("%s is too long, or not a path that starts at a folder", path);
        full[0] = 0;
    } else {
        BarePathKind kind = bare__path_kind(full);
        if (kind == BARE_PATH_FILE && bare__path_ends_as_folder(path)) kind = BARE_PATH_NONE;
        if (ask->kind == FOLDER) {
            ok = kind == BARE_PATH_FOLDER;
            look = kind == BARE_PATH_NONE;
            if (look) bare__test_fail("there is no folder %s to answer the dialog with", path);
            else if (!ok) bare__test_fail("%s is a file, and this dialog picks a folder", path);
        } else if (kind == BARE_PATH_FOLDER) {
            bare__test_fail("%s is a folder, and this dialog %s a file", path, ask->kind == SAVE ? "saves" : "picks");
        } else if (ask->kind == SAVE) {   /* a name with another ending is fine: systems leave it, or add theirs */
            look = !bare__path_folder(full, in, sizeof in) || bare__path_kind(in) != BARE_PATH_FOLDER;
            if (!bare__path_can_be_named(path)) bare__test_fail("%s is no name for a file", path), look = false;
            else if (look) bare__test_fail("there is no folder to save %s in", path);
            else ok = true;
        } else if (kind == BARE_PATH_NONE) {
            look = true;
            bare__test_fail("there is no file %s to answer the dialog with", path);
        } else {
            read_filters(ask->filters, list, sizeof list, &any);
            ok = any || ends_in_one(bare__path_name(full), list);
            if (!ok) bare__test_fail("the dialog doesn't show %s: it is for files that end in %s", path, list);
        }
    }
    if (look) bare__test_line("  looked   %s", full);
    if (!ok) bare__test_line("  answer   %s", c->source);
    return ok;
}

BareDeskAsk bare__desk_dialogs(bool started, bool can_wait, BareActEvents *e) {
    static char full[BARE_PATH_BYTES], list[2048];
    const BareHeadlessDialog *ask = bare__headless_dialog();
    bool any;
    if (!ask) { d.told = false; return BARE_DESK_QUIET; }
    if (ask->kind != FOLDER && !read_filters(ask->filters, list, sizeof list, &any)) {
        bare__test_fail("mistake in the app: no system opens this file dialog, as its filter isn't like \"Text:txt;md|All:*\": \"%s\"", ask->filters);
        bare__test_line("  endings have no dot or star in front, only letters, digits and - _ . in them");
        return BARE_DESK_FAILED;
    }
    int i = bare__desk_unused();
    if (i < 0) {
        if (can_wait) return BARE_DESK_QUIET;
        bare__desk_say_dialog(started);
        return BARE_DESK_FAILED;
    }
    const BareCommand *c = &d.script->at[i];
    if (c->text && !can_answer(ask, c, full, sizeof full)) return BARE_DESK_FAILED;
    bare__event_frame(e);
    if (!d.told) {   /* a frame without the keyboard first: some apps close what loses it */
        d.told = true;
        return BARE_DESK_FRAME;
    }
    d.told = false;
    d.used = i + 1;
    bare__headless_answer(c->text ? full : NULL);
    return BARE_DESK_FRAME;
}

/* ---- commands ---------------------------------------------------------------------- */

/* The window the command is for, with why there is none. */
static bool window_or_fail(void) {
    d.window = bare__aim_window();
    return d.window || bare__aim_no_window();
}

static BareActResult fail(const char *why) {
    bare__test_fail("%s", why);
    return BARE_ACT_FAILED;
}

/* The mouse goes with the files, and they are dropped where the script left it. If it isn't in this window, there is no such place. It
 * can be outside of the window that it was in: the window got smaller. */
static BareVec2 drop_place(void) {
    const BareContext *ctx = bare__window_ctx(d.window);
    bool in = ctx->mouse_in, inside = in && ctx->mouse.x >= 0 && ctx->mouse.y >= 0 && ctx->mouse.x < ctx->width && ctx->mouse.y < ctx->height;
    if (inside) return ctx->mouse;
    BareVec2 at = { floorf(ctx->width / 2), floorf(ctx->height / 2) };
    if (in) bare__test_line("note the mouse was outside the window, so the file was dropped in the middle of it, at %.0f,%.0f: %s",
                            (double)at.x, (double)at.y, d.c->source);
    void *w;
    for (int i = 0; !in && (w = bare__headless_window(i)) != NULL; i++)
        if (bare__window_ctx(w) && bare__window_ctx(w)->mouse_in)
            bare__test_line("note the mouse was in another window, so the file was dropped in the middle of this one, at %.0f,%.0f: %s",
                            (double)at.x, (double)at.y, d.c->source);
    return at;
}

static BareActResult drop(BareActEvents *e) {
    static char full[BARE_PATH_BYTES];
    if (d.step && !bare__aim_open(d.window)) return d.step > 2 ? BARE_ACT_DONE : fail("the window closed when the file was over it");
    switch (d.step++) {
    case 0:
        if (!window_or_fail()) return BARE_ACT_FAILED;
        if (bare__headless_flags(d.window) & BARE_WINDOW_CLICK_THROUGH) return fail("the mouse goes through this window: it is .click_through");
        if (loses_end(d.c->text)) return BARE_ACT_FAILED;
        if (!bare__path_full(d.c->text, full, sizeof full)) return fail("this path is too long, or doesn't start at a folder");
        BarePathKind kind = bare__path_kind(full);
        if (kind == BARE_PATH_NONE || (kind == BARE_PATH_FILE && bare__path_ends_as_folder(d.c->text))) {
            bare__test_fail("there is no file %s to drop", d.c->text);
            bare__test_line("  looked   %s", full);
            return BARE_ACT_FAILED;
        }
        bare__event(e, d.window, BARE_EVENT_FILES_OVER)->as.over = true;
        bare__event_mouse(e, d.window, drop_place());
        return BARE_ACT_FRAME;
    case 1:   /* what the app shows for it */
        bare__event_frame(e);
        return BARE_ACT_FRAME;
    case 2:
        bare__event(e, d.window, BARE_EVENT_FILE_DROPPED)->as.file.path = full;
        bare__event(e, d.window, BARE_EVENT_FILES_OVER)->as.over = false;
        d.sent = true;
        return BARE_ACT_FRAME;
    case 3: return BARE_ACT_SETTLE;
    default:
        if (bare__window_drops(d.window)) bare__test_line("note the app didn't ask for the dropped file (bare_file_dropped): %s", d.c->source);
        return BARE_ACT_DONE;
    }
}

/* The close button and the border are pressed too, and that gives the window the keyboard. DONE: it has it, or never takes it. */
static BareActResult press_frame(BareActEvents *e) { return bare__event_focus(e, d.window) ? BARE_ACT_FRAME : BARE_ACT_DONE; }

/* Physical pixels in one of the app's own, which the numbers of the script are, as those of clicks and of the tree. */
static float per_pixel(void) { float s = bare__headless_asked()->scale; return (s > 0 ? s : 1) * bare__window_zoom(d.window); }
static bool same(float a, float b) { return fabsf(a - b) * per_pixel() < 1; }   /* sizes are whole physical pixels */

static void get_size(float *w, float *h, float *min_w, float *min_h) {
    float z = bare__window_zoom(d.window);
    bare__headless_size(d.window, w, h, min_w, min_h);
    *w /= z, *h /= z, *min_w /= z, *min_h /= z;
}

static BareActResult resize(BareActEvents *e) {
    float want_w = (float)d.c->x, want_h = (float)d.c->y, w, h, min_w, min_h;
    if (d.step && !bare__aim_open(d.window)) return d.step == 1 ? fail("the window closed when it was activated") : BARE_ACT_DONE;
    switch (d.step++) {
    case 0: {
        if (!window_or_fail()) return BARE_ACT_FAILED;
        int most_w = (int)(BARE_HEADLESS_W / per_pixel()), most_h = (int)(BARE_HEADLESS_H / per_pixel());
        bool zoomed = bare__window_zoom(d.window) != 1;
        unsigned flags = bare__headless_flags(d.window);
        if (flags & BARE_WINDOW_FIXED) return fail("a user can't resize this window: it is .fixed");
        if (flags & BARE_WINDOW_NO_FOCUS) return fail("a user can't resize this window: it is .no_focus");
        if (want_w > (float)most_w || want_h > (float)most_h) {
            bare__test_fail("no window can be larger than %dx%d%s", most_w, most_h,
                            zoomed ? " with the app's zoom" : per_pixel() != 1 ? " at this --scale" : "");
            return BARE_ACT_FAILED;
        }
        if (press_frame(e) != BARE_ACT_DONE) return BARE_ACT_FRAME;
        d.step++;
    }
    /* fall through */
    case 1:
        get_size(&d.was_w, &d.was_h, &min_w, &min_h);
        bare__headless_resize(d.window, (int)lroundf(want_w * bare__window_zoom(d.window)), (int)lroundf(want_h * bare__window_zoom(d.window)));
        d.step = 2;
        d.sent = true;
        return BARE_ACT_FRAME_SETTLE;
    default: break;
    }
    get_size(&w, &h, &min_w, &min_h);
    if (same(w, want_w) && same(h, want_h)) return BARE_ACT_DONE;
    if (same(w, fmaxf(want_w, min_w)) && same(h, fmaxf(want_h, min_h))) {
        bare__test_line("note the window is %.0fx%.0f after it, as its smallest size is %.0fx%.0f: %s", (double)w, (double)h, (double)min_w,
                        (double)min_h, d.c->source);
    } else if (same(w, d.was_w) && same(h, d.was_h)) {
        bare__test_fail("it went back to %.0fx%.0f: the app sets its size, or it is anchored", (double)w, (double)h);
        return BARE_ACT_FAILED;
    } else {
        bare__test_line("note the app made the window %.0fx%.0f after it: %s", (double)w, (double)h, d.c->source);
    }
    return BARE_ACT_DONE;
}

static BareActResult close_it(BareActEvents *e) {
    if (d.sent) return BARE_ACT_DONE;
    if (!d.step++) {
        if (!window_or_fail()) return BARE_ACT_FAILED;
        unsigned flags = bare__headless_flags(d.window);
        if ((flags & BARE_WINDOW_FRAMELESS) && (flags & BARE_WINDOW_NO_FOCUS))   /* any other can be closed with a key of the system */
            return fail("a user can't close this window: it has no close button (.frameless), and never takes the keyboard (.no_focus)");
        if (press_frame(e) != BARE_ACT_DONE) return BARE_ACT_FRAME;
    }
    if (!bare__aim_open(d.window)) return fail("the window closed when it was activated");
    bare__event(e, d.window, BARE_EVENT_QUIT);
    d.sent = true;
    return BARE_ACT_FRAME;
}

static BareActResult pick(void) {
    void *w, *found = NULL, *hidden = NULL;
    int n = 0;
    for (int i = 0; (w = bare__headless_window(i)) != NULL; i++) {
        const char *title = bare__window_title(w);
        if (!title || strcmp(title, d.c->text)) continue;
        if (!bare__headless_shown(w)) hidden = w;
        else found = w, n++;
    }
    if (n == 1) {
        bare__aim_pick(found, (int)(d.c - d.script->at));
        return BARE_ACT_DONE;
    }
    if (n) bare__test_fail("%d open windows have this title", n);
    else bare__test_fail(hidden ? "this window is hidden" : "no open window has this title");
    bare__aim_list_windows();
    return BARE_ACT_FAILED;
}

static BareActResult shot(BareActEvents *e) {
    static char full[BARE_PATH_BYTES];
    if (!d.step && !window_or_fail()) return BARE_ACT_FAILED;
    if (!bare__aim_open(d.window)) return fail("the window closed before the picture was drawn");
    if (!d.step || (!bare__headless_drawn(d.window) && d.step < SHOT_FRAMES)) {
        if (!d.step++) bare__headless_draw_next();
        bare__event_frame(e);
        return BARE_ACT_FRAME;
    }
    const char *broken = bare__headless_gpu_failure(d.window);
    const char *why = !bare__headless_drawn(d.window) ? broken ? broken : "the app doesn't draw this window any more" :
                      !bare__path_full(d.c->text, full, sizeof full) ? "can't write" : bare__picture_save(d.window, full);
    if (why && !strcmp(why, "can't write")) bare__test_fail("can't write %s: is the path right?", d.c->text);
    else if (why) return fail(why);
    if (why) return BARE_ACT_FAILED;
    if (*bare__picture_mark()) bare__test_marked(d.c->source);
    return BARE_ACT_DONE;
}

BareActResult bare__desk(BareActEvents *e) {
    switch (d.c->kind) {
    case BARE_CMD_RESIZE: return resize(e);
    case BARE_CMD_DROP:   return drop(e);
    case BARE_CMD_CLOSE:  return close_it(e);
    case BARE_CMD_WINDOW: return pick();
    case BARE_CMD_SHOT:   return shot(e);
    default:              /* BARE_CMD_ANSWER: it waits for its dialog */
        d.given = (int)(d.c - d.script->at) + 1;
        return BARE_ACT_DONE;
    }
}
