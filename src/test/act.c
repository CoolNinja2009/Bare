/* act.c: see act.h. Each command is a row of steps with a frame between them, as a user's hand is slower than a frame: a menu that
 * opens under the mouse, or a button that lights up, is there before the next step.
 *
 * Every event has time -1, which bare.c takes as one made by a script: in the app's own logical pixels, whatever its zoom. */
#include "act.h"
#include "aim.h"
#include "check.h"
#include "desk.h"
#include "run.h"
#include "../backend/headless/headless.h"
#include "../core/internal.h"
#include <string.h>

#define FRAME_S      (1.0 / 60)
#define TRIES        3      /* times to aim at something that doesn't hold still under the mouse */
#define DRAG_MOVES   8
#define DOUBLE_S     0.1    /* between the clicks of a double click */
#define APART_S      0.55   /* more than the 0.5 s of input.c: two commands never make a double click */

enum { AIM, ON, OVER, DOWN, THERE, FOLLOW, NUDGE, ARRIVED, UP, AGAIN };   /* step of the mouse. THERE to ARRIVED: at the end of a drag */
enum { CLICK, FOCUS, TEXT };                            /* phase of type */

static struct {
    const BareCommand *c;
    int           step, phase, tries, moves, clicks;
    BareSpot      from, to;
    bool          end_known;    /* `to` is aimed at */
    void         *window;       /* where the events go */
    int           button;       /* held down, 0: none */
    int           keys[5], key_count, mods;             /* held down, the last one first up */
    const char   *text;         /* still to type */
    bool          waited;
    bool          sent;
    bool          keyboard;     /* the window was given it */
    double        until;
    double        before;       /* scrolled() before the wheel */
    BareActEvents *e;
} a;

void bare__act_begin(const BareCommand *c) {
    memset(&a, 0, sizeof a);
    a.c = c;
    bool presses = c->kind != BARE_CMD_HOVER && c->kind != BARE_CMD_SCROLL_BY && c->kind != BARE_CMD_SCROLL_TO;
    a.from = (BareSpot){ .target = &c->target, .presses = presses };
    a.to = (BareSpot){ .target = &c->to, .loose = true };
    a.text = c->text;
    if (c->kind == BARE_CMD_EXPECT || c->kind == BARE_CMD_EXPECT_EXIT) bare__check_begin(c);
    bare__desk_begin(c);
}

bool bare__act_sent(void) { return a.sent || bare__desk_sent(); }

static BareContext *ctx_of(void) { return bare__window_ctx(a.window); }

/* ---- events -------------------------------------------------------------------- */

static BareEvent *event(BareEventKind kind) {
    static BareEvent lost;
    BareActEvents *e = a.e;
    if (e->count >= e->max || !bare__aim_open(a.window)) return &lost;
    BareEvent *out = &e->out[e->count];
    memset(out, 0, sizeof *out);
    out->kind = kind;
    out->time = -1;
    e->windows[e->count++] = a.window;
    return out;
}

/* The mouse leaves the window it was in first, as SDL reports it. */
static void move(BareVec2 p) {
    BareActEvents *l = a.e;
    void *w;
    for (int i = 0; (w = bare__headless_window(i)) != NULL; i++) {
        const BareContext *ctx = bare__window_ctx(w);
        if (w == a.window || !ctx || !ctx->mouse_in || l->count >= l->max) continue;
        l->out[l->count] = (BareEvent){ .kind = BARE_EVENT_MOUSE_LEAVE, .time = -1 };
        l->windows[l->count++] = w;
    }
    BareEvent *e = event(BARE_EVENT_MOUSE_MOVE);
    e->as.mouse.x = p.x, e->as.mouse.y = p.y;
}

static void button(int which, bool down) {
    BareContext *ctx = ctx_of();
    BareEvent *e = event(BARE_EVENT_MOUSE_BUTTON);
    e->as.button.button = which;
    e->as.button.down = down;
    /* a release is where the mouse is, which bare_ctx_event was told last */
    e->as.button.x = down || !ctx ? a.from.at.x : ctx->mouse.x;
    e->as.button.y = down || !ctx ? a.from.at.y : ctx->mouse.y;
    a.button = down ? which : 0;
}

static void key(int k, bool down, int mods) {
    BareEvent *e = event(BARE_EVENT_KEY);
    e->as.key.key = k;
    e->as.key.down = down;
    e->as.key.mods = mods;
}

/* A frame, even if nothing asks for one. */
static BareActResult one_frame(void) {
    BareActEvents *e = a.e;
    if (e->count < e->max) {
        e->out[e->count] = (BareEvent){ .kind = BARE_EVENT_EXPOSE };
        e->windows[e->count++] = NULL;
    }
    return BARE_ACT_FRAME;
}

static void text(const char *s, int len) {
    BareEvent *e = event(BARE_EVENT_TEXT);
    e->as.text.utf8 = s;
    e->as.text.len = e->as.text.cursor = len;
}

/* What a key types on a US keyboard, NULL: nothing. The strings stay until the frame has them. */
static const char *typed_by(int k, int mods) {
    static const char *const signs[][2] = {   /* from BARE_KEY_MINUS on, in the order of BareKey */
        { "-", "_" }, { "=", "+" }, { ",", "<" }, { ".", ">" }, { "/", "?" }, { ";", ":" }, { "'", "\"" }, { "\\", "|" },
        { "[", "{" }, { "]", "}" }, { "`", "~" },
    };
    static const char above[] = ")!@#$%^&*(";   /* the digits, with Shift */
    static char letter[2];
    bool shift = (mods & BARE_MOD_SHIFT) != 0;
    if (mods & ~BARE_MOD_SHIFT) return NULL;   /* a shortcut, not a letter */
    if (k == BARE_KEY_SPACE) return " ";
    if (k >= BARE_KEY_A && k <= BARE_KEY_Z) {
        letter[0] = (char)((shift ? 'A' : 'a') + (k - BARE_KEY_A));
        return letter;
    }
    if (k >= BARE_KEY_0 && k <= BARE_KEY_9) {
        letter[0] = shift ? above[k - BARE_KEY_0] : (char)('0' + (k - BARE_KEY_0));
        return letter;
    }
    int sign = k - BARE_KEY_MINUS;
    return sign >= 0 && sign < (int)(sizeof signs / sizeof signs[0]) ? signs[sign][shift] : NULL;
}

/* A chord goes down: first what is held, each with itself among the modifiers, as SDL reports it. */
static void keys_down(int k, int mods) {
    static const int each[4][2] = { { BARE_KEY_CTRL, BARE_MOD_CTRL }, { BARE_KEY_SHIFT, BARE_MOD_SHIFT },
                                    { BARE_KEY_ALT, BARE_MOD_ALT }, { BARE_KEY_SUPER, BARE_MOD_SUPER } };
    int held = 0;
    for (int m = 0; m < 4; m++) {
        if (!(mods & each[m][1])) continue;
        held |= each[m][1];
        key(each[m][0], true, held);
        a.keys[a.key_count++] = each[m][0];
    }
    key(k, true, mods);
    a.keys[a.key_count++] = k;
    a.mods = mods;
    const char *s = typed_by(k, mods);
    if (s) text(s, (int)strlen(s));
}

static void keys_up(void) {
    while (a.key_count > 0) {
        int k = a.keys[--a.key_count];
        a.mods &= ~(k == BARE_KEY_CTRL ? BARE_MOD_CTRL : k == BARE_KEY_SHIFT ? BARE_MOD_SHIFT : k == BARE_KEY_ALT ? BARE_MOD_ALT
                    : k == BARE_KEY_SUPER ? BARE_MOD_SUPER : 0);
        key(k, false, a.mods);
    }
}

bool bare__act_release(BareActEvents *e) {
    a.e = e;
    int before = e->count;
    if (a.button) button(a.button, false);
    keys_up();
    return e->count > before;
}

/* ---- the mouse ------------------------------------------------------------------ */

/* A press right after the last command's, at its place, would be the second of a double click: nobody who writes two clicks means that. */
static void keep_apart(const BareContext *ctx) {
    float dx = a.from.at.x - ctx->press_pos.x, dy = a.from.at.y - ctx->press_pos.y;
    if (a.from.presses && ctx->click_count > 0 && ctx->time - ctx->press_time < APART_S && dx * dx + dy * dy < 25)
        bare__headless_advance(APART_S);
}

/* Moves the mouse onto the target. DONE: it is there, and the next event may follow in this same turn. */
static BareActResult point(void) {
    if (a.step == AIM) {
        BareActResult r;
        if (a.c->kind == BARE_CMD_DRAG_TO && !a.end_known) {   /* first, as the press needs its own target in view last */
            if ((r = bare__aim(&a.to)) != BARE_ACT_DONE) return r;
            a.end_known = true;
        }
        if ((r = bare__aim(&a.from)) != BARE_ACT_DONE) return r;
        if (a.c->kind == BARE_CMD_DRAG_TO && !bare__aim_end(&a.to, &a.from)) return BARE_ACT_FAILED;
        a.window = a.from.window;
        keep_apart(ctx_of());
        move(a.from.at);
        a.sent = a.c->kind == BARE_CMD_HOVER;
        a.step = ON;
        return BARE_ACT_FRAME;
    }
    if (a.c->kind == BARE_CMD_HOVER) return BARE_ACT_DONE;   /* what it does now is the app's answer */
    if (a.step == ON) {   /* the app has just been told of the mouse: what it does about that is in its next frame */
        a.step = OVER;
        return one_frame();
    }
    BareHold hold = bare__aim_holds(&a.from, true);
    if (hold == BARE_HOLDS) return BARE_ACT_DONE;
    a.from = (BareSpot){ .target = a.from.target, .presses = a.from.presses, .lost = hold, .window = a.from.window,
                           .id = a.from.id, .role = a.from.role, .sure = a.from.sure };
    if (++a.tries == TRIES) { bare__aim_lost(&a.from); return BARE_ACT_FAILED; }
    a.step = AIM;
    return BARE_ACT_SETTLE;
}

/* A press gives the window the keyboard before it gets the button. */
static BareActResult press(int which) {
    BareActEvents *e = a.e;
    e->count += bare__headless_focus(a.window, e->out + e->count, e->windows + e->count, e->max - e->count);
    button(which, true);
    a.sent = a.c->kind == BARE_CMD_CLICK || a.c->kind == BARE_CMD_RIGHT || (a.c->kind == BARE_CMD_DOUBLE && a.clicks > 0);
    a.step = DOWN;
    return BARE_ACT_FRAME;
}

static BareActResult click(void) {
    int which = a.c->kind == BARE_CMD_RIGHT ? BARE_MOUSE_RIGHT : BARE_MOUSE_LEFT;
    BareActResult r;
    switch (a.step) {
    case AIM: case ON: case OVER:
        if ((r = point()) != BARE_ACT_DONE || a.c->kind == BARE_CMD_HOVER) return r;
        return press(which);
    case DOWN:
        button(which, false);
        a.step = UP;
        return BARE_ACT_FRAME;
    case UP:
        if (a.c->kind != BARE_CMD_DOUBLE || a.clicks++) return BARE_ACT_DONE;
        bare__headless_advance(DOUBLE_S);
        a.step = AGAIN;
        return one_frame();
    default:   /* its look can still be moving after the first click, so only what the mouse hits counts */
        if (bare__aim_holds(&a.from, false) == BARE_HOLDS) return press(which);
        bare__test_fail("the first click of the two made it go away, or put something else in its place");
        return BARE_ACT_FAILED;
    }
}

static BareActResult let_go(void) {
    button(BARE_MOUSE_LEFT, false);
    a.sent = true;
    a.step = UP;
    return BARE_ACT_FRAME;
}

/* What it is dragged to can move while it is dragged (rows close up behind it), or when the mouse comes to it. So the app gets the two
 * frames of a click, and then it is looked up again: the button only goes up over it, or where it made room for what is dragged. */
static BareActResult drag(void) {
    BareActResult r;
    BareDrop drop;
    if (a.step >= DOWN && a.step < UP && !bare__aim_open(a.window)) {
        bare__test_fail("the window closed during the drag");
        return BARE_ACT_FAILED;
    }
    switch (a.step) {
    case AIM: case ON: case OVER:
        if ((r = point()) != BARE_ACT_DONE) return r;
        bare__aim_hold(&a.from);
        return press(BARE_MOUSE_LEFT);
    case DOWN: {
        if (a.moves == DRAG_MOVES) {
            if (a.c->kind == BARE_CMD_DRAG_BY) return let_go();
            a.tries = 0;
            a.step = THERE;
            return one_frame();
        }
        if (a.c->kind == BARE_CMD_DRAG_BY) {
            float k = (float)++a.moves / DRAG_MOVES;
            move((BareVec2){ a.from.at.x + a.c->x * k, a.from.at.y + a.c->y * k });
            return BARE_ACT_FRAME;
        }
        bare__aim_track(&a.to);
        BareVec2 m = ctx_of()->mouse;
        float k = 1.0f / (float)(DRAG_MOVES - a.moves++);
        move(k == 1 ? a.to.at : (BareVec2){ m.x + (a.to.at.x - m.x) * k, m.y + (a.to.at.y - m.y) * k });
        return BARE_ACT_FRAME;
    }
    case THERE: case FOLLOW:
        drop = bare__aim_drop(&a.to, &a.from);
        if (drop == BARE_DROP_HERE) return let_go();
        if (drop == BARE_DROP_FAILED) return BARE_ACT_FAILED;
        if (a.step == THERE) {   /* it may be gliding */
            a.step = FOLLOW;
            return BARE_ACT_SETTLE;
        }
        if (drop == BARE_DROP_ASK) {
            if (a.to.nudged) {   /* it didn't go along that way */
                move(bare__aim_nudge(&a.to));
                return BARE_ACT_FRAME_SETTLE;
            }
            bare__aim_note(&a.to);
            a.step = NUDGE;
            return one_frame();
        }
        if (++a.tries > TRIES) {
            bare__test_fail("what it is dragged to keeps moving away: say how far instead, drag ... by X Y");
            return BARE_ACT_FAILED;
        }
        move(a.to.at);
        a.step = ARRIVED;
        return BARE_ACT_FRAME;
    case NUDGE:
        move(bare__aim_nudge(&a.to));
        a.step = FOLLOW;
        return BARE_ACT_FRAME_SETTLE;
    case ARRIVED:
        a.step = THERE;
        return one_frame();
    default: return BARE_ACT_DONE;
    }
}

/* ---- the keyboard ---------------------------------------------------------------- */

static bool no_focus(const char *why) {
    bare__test_fail("%s", why);
    const char *has = bare__aim_focused(ctx_of());
    if (has) bare__test_line("  focus    %s", has);
    return false;
}

/* Keys go to the window that has the keyboard. The commands are for another one, so its user goes there first. DONE: it has it. */
static BareActResult take_keyboard(void) {
    void *has = bare__headless_focused();
    BareActEvents *e = a.e;
    if (has == a.window) return BARE_ACT_DONE;
    int n = a.keyboard ? 0 : bare__headless_focus(a.window, e->out + e->count, e->windows + e->count, e->max - e->count);
    if (bare__headless_flags(a.window) & BARE_WINDOW_NO_FOCUS) bare__test_fail("this window never takes the keyboard: it is .no_focus");
    else if (!n && has) bare__test_fail("the window %s took the keyboard", bare__aim_title(has));
    else if (!n) bare__test_fail("this window doesn't get the keyboard");
    if (!n) return BARE_ACT_FAILED;
    e->count += n;
    a.keyboard = true;
    if (has) bare__test_line("note window %s had the keyboard, so %s was activated first, as with Alt+Tab: %s", bare__aim_title(has),
                             bare__aim_title(a.window), a.c->source);
    return BARE_ACT_FRAME;
}

static const BareElem *focused_field(const BareContext *ctx) {
    if (ctx->ti_kind == BARE_TEXT_INPUT_NONE) return NULL;
    for (int i = 0; i < ctx->elem_count; i++) if (ctx->elems[i].id == ctx->focus_id) return &ctx->elems[i];
    return NULL;
}

/* The field took the click: the focus is in the target. The caret is where the middle of the target was hit, inside of what is there,
 * so End moves it behind that. */
static bool go_to_end(void) {
    const BareContext *ctx = bare__aim_open(a.window) ? ctx_of() : NULL;
    if (!ctx) { bare__test_fail("the window closed when it was clicked"); return false; }
    const BareElem *e = focused_field(ctx);
    BareChain around;
    if (e) bare__hit_chain(ctx, (int)(e - ctx->elems), &around);
    if (!e || !bare__chain_has(&around, a.from.id)) {
        no_focus("no text field has the focus after a click on it");
        return false;
    }
    if (ctx->ti_kind != BARE_TEXT_INPUT_MULTILINE) keys_down(BARE_KEY_END, 0);
    else if (ctx->shared->mac_keys) keys_down(BARE_KEY_DOWN, BARE_MOD_SUPER);
    else keys_down(BARE_KEY_END, BARE_MOD_CTRL);
    return true;
}

/* One character a frame. A line break and a tab are keys: Enter can send a form, Tab goes to the next field. */
static BareActResult type_text(void) {
    if (a.key_count) { keys_up(); return BARE_ACT_FRAME; }
    if (!*a.text) return BARE_ACT_DONE;
    if (!a.window) a.window = bare__aim_window();
    if (!a.window) { bare__aim_no_window(); return BARE_ACT_FAILED; }
    if (!bare__aim_open(a.window)) { bare__test_fail("the window closed before \"%s\" was typed", a.text); return BARE_ACT_FAILED; }
    BareActResult r = take_keyboard();
    if (r == BARE_ACT_FAILED && a.text != a.c->text) bare__test_line("  untyped  \"%s\"", a.text);
    if (r != BARE_ACT_DONE) return r;
    a.keyboard = true;   /* what takes it from now on gets the rest of the text */
    const BareElem *field = focused_field(ctx_of());
    if (!field) {
        if (a.text == a.c->text) { no_focus("no text field has the focus"); return BARE_ACT_FAILED; }
        if (!a.waited) { a.waited = true; return BARE_ACT_SETTLE; }   /* the next field may be on its way */
        no_focus("the text field lost the focus");
        bare__test_line("  untyped  \"%s\"", a.text);
        return BARE_ACT_FAILED;
    }
    if (field->box.a11y.read_only) { no_focus("the text field is read-only"); return BARE_ACT_FAILED; }
    a.waited = false;
    int len = (int)strlen(a.text), n = 0;
    uint32_t c = bare__utf8_decode(a.text, len, &n);
    if (c == '\r' && a.text[1] == '\n') n = 2;
    if (c == '\r' || c == '\n') keys_down(BARE_KEY_ENTER, 0);
    else if (c == '\t') keys_down(BARE_KEY_TAB, 0);
    else if (c >= 0x20 && c != 0x7F) text(a.text, n);
    else { bare__test_fail("no key types the character \\x%02x", (unsigned)c); return BARE_ACT_FAILED; }
    a.text += n;
    a.sent = !*a.text;
    return BARE_ACT_FRAME;
}

static BareActResult type(void) {
    BareActResult r;
    if (!a.c->has_target) a.phase = TEXT;
    switch (a.phase) {
    case CLICK:
        if ((r = click()) != BARE_ACT_DONE) return r;
        a.phase = FOCUS;
        return BARE_ACT_SETTLE;
    case FOCUS:
        if (!go_to_end()) return BARE_ACT_FAILED;
        a.phase = TEXT;
        return BARE_ACT_FRAME;
    default: return type_text();
    }
}

static BareActResult press_key(void) {
    if (a.step == UP) return BARE_ACT_DONE;
    if (a.step == DOWN) {
        keys_up();
        a.step = UP;
        return BARE_ACT_FRAME;
    }
    if (!a.window) a.window = bare__aim_window();
    if (!a.window) { bare__aim_no_window(); return BARE_ACT_FAILED; }
    if (!bare__aim_open(a.window)) { bare__test_fail("the window closed when it was activated"); return BARE_ACT_FAILED; }
    BareActResult r = take_keyboard();
    if (r != BARE_ACT_DONE) return r;
    a.sent = true;
    keys_down(a.c->key, bare__edit_mods(ctx_of(), a.c->mods));
    a.step = DOWN;
    return BARE_ACT_FRAME;
}

/* ---- scrolling ------------------------------------------------------------------- */

/* Where the boxes around the mouse are going, added up: the wheel moves one of them, or none. */
static double scrolled(const BareContext *ctx) {
    double sum = 0;
    for (int i = bare__hit_find(ctx, a.from.at); i >= 0; i = ctx->hits[i].parent) {
        if (!ctx->hits[i].scroll || ctx->hits[i].node < 0) continue;
        BareVec2 to = ctx->store.nodes[ctx->hits[i].node].scroll_to;
        sum += (double)to.x + (double)to.y;
    }
    return sum;
}

static BareActResult scroll_by(void) {
    if (a.step == UP) {   /* as with a real wheel at the end of a list. But a test that scrolls means to see something else after it */
        if (bare__aim_open(a.window) && scrolled(ctx_of()) == a.before) bare__test_line("note nothing scrolled: %s", a.c->source);
        return BARE_ACT_DONE;
    }
    BareActResult r = point();
    if (r != BARE_ACT_DONE) return r;
    a.before = scrolled(ctx_of());
    BareEvent *e = event(BARE_EVENT_WHEEL);
    e->as.wheel.dy = -a.c->y;
    e->as.wheel.precise = true;   /* pixels */
    a.sent = true;
    a.step = UP;
    return BARE_ACT_FRAME;
}

static bool in_elem(const BareContext *ctx, int i, int of) {
    while (i > of) i = ctx->elems[i].parent;
    return i == of;
}

static bool is_item(BareRole r) {
    return r == BARE_ROLE_LIST_ITEM || r == BARE_ROLE_ROW || r == BARE_ROLE_TREE_ITEM || r == BARE_ROLE_TAB || r == BARE_ROLE_MENU_ITEM;
}

/* Item n (from 0) of a list: by the places that its items say they have, else by counting: the items, or what is directly in it when
 * nothing has the role of one. -1: it isn't declared. *count: how many there are. */
static int item_of(const BareContext *ctx, int list, int n, int *count) {
    int found = -1, places = 0, items = 0, children = 0, item = -1, child = -1, inside = -1;
    for (int i = list + 1; i < ctx->elem_count && in_elem(ctx, i, list); i++) {
        const BareElem *e = &ctx->elems[i];
        const BareA11y *y = &e->box.a11y;
        if (e->own) continue;
        if (e->parent == list && children++ == n) child = i;
        if (!is_item(y->role)) continue;
        if (y->index > 0) {
            if (y->index == n + 1 && found < 0) found = i;
            int last = y->count > y->index ? y->count : y->index;
            if (last > places) places = last;
        }
        if (inside >= 0 && in_elem(ctx, i, inside)) continue;   /* a menu in an item */
        inside = i;
        if (items++ == n) item = i;
    }
    *count = places ? places : items ? items : children;
    return places ? found : items ? item : child;
}

/* The box of a long list, whose items aren't all declared: the target or one in it. -1: it isn't one. */
static int long_list(const BareContext *ctx, int list) {
    for (int i = list; i < ctx->elem_count && in_elem(ctx, i, list); i++) if (ctx->elems[i].virt) return i;
    return -1;
}

/* Item n of a long list whose items don't say which they are: bare_visible's items are the box's children from lead_at to tail_at,
 * and the space before them stands for the first ones. -1: it isn't declared now. */
static int counted_item(const BareContext *ctx, int run, int n) {
    const BareElem *e = &ctx->elems[run];
    if (!(e->virt_stride > 0)) return -1;
    int want = e->lead_at + n - (int)(e->lead / e->virt_stride + 0.5f), child = 0;
    if (want < e->lead_at || (e->tail_at >= 0 && want >= e->tail_at)) return -1;
    for (int i = run + 1; i < ctx->elem_count && in_elem(ctx, i, run); i++)
        if (ctx->elems[i].parent == run && child++ == want) return i;
    return -1;
}

/* Something in it scrolls, or it is in something that does: the wheel over it would do as much. */
static bool can_scroll(const BareContext *ctx, int list) {
    for (int i = list; i < ctx->elem_count && in_elem(ctx, i, list); i++) if (ctx->elems[i].box.scroll) return true;
    for (int i = ctx->elems[list].parent; i >= 0; i = ctx->elems[i].parent) if (ctx->elems[i].box.scroll) return true;
    return false;
}

/* Its middle is in view, or it fills what it is in. */
static bool in_view(BareContext *ctx, int item) {
    BareSeenList l = bare__inspect(ctx, true);
    for (int k = 0; k < l.count; k++) {
        BareRect r = l.at[k].rect, v = l.at[k].visible;
        if (l.at[k].hit == item) return v.w > 0 && v.h > 0 && (v.h * 2 >= r.h || v.h >= ctx->hits[item].clip.h) &&
                                        (v.w * 2 >= r.w || v.w >= ctx->hits[item].clip.w);
    }
    return false;
}

static BareActResult scroll_to(void) {
    BareActResult r;
    int count = 0, want = (int)a.c->x, list = 0;
    if (!a.phase) {   /* the user's mouse would be on it, too */
        if ((r = bare__aim(&a.from)) != BARE_ACT_DONE) return r;
        a.window = a.from.window;
        a.phase = 1;
    }
    BareContext *ctx = bare__aim_open(a.window) ? ctx_of() : NULL;
    while (ctx && list < ctx->elem_count && ctx->elems[list].id != a.from.id) list++;
    if (!ctx || list == ctx->elem_count) { bare__test_fail("it went away when it was scrolled"); return BARE_ACT_FAILED; }
    if (!can_scroll(ctx, list)) { bare__test_fail("nothing scrolls in it"); return BARE_ACT_FAILED; }
    int run = long_list(ctx, list), item = item_of(ctx, list, want, &count);
    bool places = false;   /* a long list's items can say their own, for several in a row */
    for (int k = list + 1; run >= 0 && k < ctx->elem_count && in_elem(ctx, k, list); k++)
        places = places || (is_item(ctx->elems[k].box.a11y.role) && ctx->elems[k].box.a11y.index > 0);
    if (run >= 0 && places && count < ctx->elems[run].virt_count) count = ctx->elems[run].virt_count;
    if (run >= 0 && !places) {
        count = ctx->elems[run].virt_count;
        item = counted_item(ctx, run, want);
    }
    if (want >= count) {
        if (count) bare__test_fail("there is no item %d: it has %d, from 0 to %d", want, count, count - 1);
        else bare__test_fail("there is nothing in it to scroll to");
        return BARE_ACT_FAILED;
    }
    if (run >= 0 && a.phase == 1) {
        a.phase = 2;
        bare_ctx_a11y_show_item(ctx, ctx->elems[run].id, want + 1);
        return BARE_ACT_FRAME_SETTLE;
    }
    if (item >= 0 && a.phase < 3) {
        a.phase = 3;
        bare_ctx_a11y_act(ctx, ctx->elems[item].id, BARE_A11Y_SHOW, NULL);
        return BARE_ACT_FRAME_SETTLE;
    }
    if (item >= 0 && in_view(ctx, item)) return BARE_ACT_DONE;
    bare__test_fail("item %d is still out of sight after scrolling to it", want);
    return BARE_ACT_FAILED;
}

/* ---- time -------------------------------------------------------------------------- */

/* Frame by frame, and from timer to timer, as if the time had really passed: one jump would skip what happens in it. */
static BareActResult pass_time(double wait) {
    double now = bare__headless_clock();
    if (!a.phase) a.until = now + (double)a.c->x;
    a.phase = 1;
    a.sent = true;   /* it is all right when the app doesn't need all of it */
    double left = a.until - now, step = wait < 0 ? left : wait > 0 ? wait : FRAME_S;
    if (left < 1e-6) return BARE_ACT_DONE;
    bare__headless_advance(step < left ? step : left);
    return BARE_ACT_FRAME;
}

BareActResult bare__act(double wait, BareActEvents *e) {
    a.e = e;
    switch (a.c->kind) {
    case BARE_CMD_CLICK: case BARE_CMD_DOUBLE: case BARE_CMD_RIGHT: case BARE_CMD_HOVER: return click();
    case BARE_CMD_TYPE:      return type();
    case BARE_CMD_KEY:       return press_key();
    case BARE_CMD_SCROLL_BY: return scroll_by();
    case BARE_CMD_SCROLL_TO: return scroll_to();
    case BARE_CMD_DRAG_TO: case BARE_CMD_DRAG_BY: return drag();
    case BARE_CMD_WAIT:      return pass_time(wait);
    case BARE_CMD_EXPECT: case BARE_CMD_EXPECT_EXIT: return bare__check(wait, e);
    case BARE_CMD_TREE:      bare__show_tree(); return BARE_ACT_DONE;
    default:                 return bare__desk(e);
    }
}
