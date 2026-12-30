/* input.c: events -> mouse, buttons, keys and per-element state
 * (ARCHITECTURE §8).
 *
 * Presses and clicks are recorded as chains: the element under the mouse and
 * all its ancestors. A press marks the chain where the button went down; on
 * release, the elements in both that chain and the one under the mouse now
 * are clicked (the DOM's rule: a click goes to the nearest common ancestor of
 * the down and up targets, and bubbles). So pressing a button's icon presses
 * the button, and dragging off and back on still clicks it. A disabled element
 * swallows both ends: its chain is empty, so its ancestors don't click either. */
#include "internal.h"
#include <string.h>

static int press_slot(int button) {
    return button == BARE_MOUSE_LEFT ? BARE__PRESS_LEFT : button == BARE_MOUSE_RIGHT ? BARE__PRESS_RIGHT
         : button == BARE_MOUSE_MIDDLE ? BARE__PRESS_MIDDLE : -1;
}

/* What a button at hit i (-1: nothing) goes to. */
static void click_chain(const BareContext *ctx, int i, BareChain *out) {
    if (i >= 0 && !ctx->hits[i].disabled) bare__hit_chain(ctx, i, out);
    else out->count = 0;
}

static void release_all(BareContext *ctx) {
    memset(ctx->key_down, 0, sizeof ctx->key_down);
    for (int s = 0; s < BARE__PRESS_COUNT; s++) {
        ctx->held[s] = false;
        ctx->press[s].count = 0;
    }
    ctx->drag_id = 0;
    bare__pan_end(ctx);
}

/* Double and triple clicks: presses close in time and place (Windows' defaults). */
#define MULTI_CLICK_TIME 0.5
#define MULTI_CLICK_DIST 4.0f

static void count_click(BareContext *ctx, BareVec2 p, double t) {
    float dx = p.x - ctx->press_pos.x, dy = p.y - ctx->press_pos.y;
    bool again = ctx->click_count > 0 && t - ctx->press_time <= MULTI_CLICK_TIME && t >= ctx->press_time &&
                 dx * dx + dy * dy <= MULTI_CLICK_DIST * MULTI_CLICK_DIST;
    ctx->click_count = again ? (ctx->click_count < 3 ? ctx->click_count + 1 : 3) : 1;
    ctx->press_pos = p;
    ctx->press_time = t;
    ctx->press_new = true;
}

static void button(BareContext *ctx, int b, bool down, BareVec2 p, double t) {
    ctx->mouse = p;
    ctx->mouse_in = true;
    if (down && (b == BARE_MOUSE_BACK || b == BARE_MOUSE_FORWARD)) ctx->side_pressed |= b == BARE_MOUSE_BACK ? 1 : 2;
    int s = press_slot(b);
    if (down && ctx->pan_id) {   /* any press ends it; only a middle click may mean something else as well */
        bare__pan_end(ctx);
        if (s == BARE__PRESS_LEFT || s == BARE__PRESS_RIGHT) return;
    } else if (down && s == BARE__PRESS_MIDDLE) {
        bare__pan_press(ctx, bare__hit_find(ctx, p), p);
    }
    if (s < 0) return;
    if (down) {
        ctx->held[s] = true;
        int i = bare__hit_find(ctx, p);
        click_chain(ctx, i, &ctx->press[s]);
        if (ctx->press[s].count) ctx->acted = true;   /* else nobody sees it: something disabled took it */
        if (s == BARE__PRESS_LEFT) {
            count_click(ctx, p, t);
            ctx->press_began = ctx->press[s];
            bare__focus_press(ctx, i);   /* focus follows the press, as on mousedown */
        }
        if (i >= 0 && s == BARE__PRESS_LEFT && ctx->hits[i].bar) bare__scroll_press(ctx, i, p);
        return;
    }
    if (s == BARE__PRESS_LEFT) ctx->drag_id = 0;
    if (!ctx->held[s]) return;   /* the press started outside the window */
    if (s == BARE__PRESS_MIDDLE) bare__pan_release(ctx);
    BareChain now;
    click_chain(ctx, bare__hit_find(ctx, p), &now);
    BareChain *out = &ctx->clicked[s];
    for (int i = 0; i < ctx->press[s].count; i++) {
        BareId id = ctx->press[s].ids[i];
        if (bare__chain_has(&now, id) && !bare__chain_has(out, id) && out->count < BARE__MAX_DEPTH + 1)
            out->ids[out->count++] = id;
    }
    if (ctx->press[s].count) ctx->acted = true;
    ctx->held[s] = false;
    ctx->press[s].count = 0;
}

void bare_ctx_event(BareContext *ctx, const BareEvent *e) {
    if (!ctx || !e) return;
    switch (e->kind) {
    case BARE_EVENT_MOUSE_MOVE:
        ctx->mouse = (BareVec2){ e->as.mouse.x, e->as.mouse.y };
        ctx->mouse_in = true;
        ctx->mouse_moved = true;
        for (int s = 0; s < BARE__PRESS_COUNT; s++) if (ctx->press[s].count) ctx->acted = true;
        if (ctx->drag_id && ctx->held[BARE__PRESS_LEFT]) bare__scroll_drag(ctx, ctx->mouse);
        if (ctx->pan_id) bare__pan_move(ctx);
        break;
    case BARE_EVENT_MOUSE_LEAVE:
        ctx->mouse_in = false;
        break;
    case BARE_EVENT_MOUSE_BUTTON:
        button(ctx, e->as.button.button, e->as.button.down, (BareVec2){ e->as.button.x, e->as.button.y },
               e->time > 0 ? e->time : ctx->time);
        break;
    case BARE_EVENT_WHEEL:
        if (ctx->mouse_in) {
            float k = e->as.wheel.precise ? 1.0f : BARE_WHEEL_NOTCH;
            ctx->wheel.x += e->as.wheel.dx * k;
            ctx->wheel.y -= e->as.wheel.dy * k;   /* the DOM's deltaY is + downward */
        }
        ctx->acted = true;
        bare__pan_end(ctx);
        bare__scroll_wheel(ctx, e->as.wheel.dx, e->as.wheel.dy, e->as.wheel.precise);   /* scroll.c */
        break;
    case BARE_EVENT_KEY: {
        int k = e->as.key.key;
        if (k <= BARE_KEY_NONE || k >= BARE_KEY_COUNT_) break;
        if (k == BARE_KEY_ESCAPE && e->as.key.down && ctx->pan_id) {   /* ends only this, not a dialog too */
            bare__pan_end(ctx);
            break;
        }
        if (e->as.key.down) ctx->key_pressed[k] = 1;   /* first press and auto-repeats, like keydown */
        ctx->key_down[k] = e->as.key.down;
        bare__focus_event(ctx, e);                       /* a focused field may take it instead */
        break;
    }
    case BARE_EVENT_TEXT:
    case BARE_EVENT_COMPOSITION:
        bare__focus_event(ctx, e);
        break;
    case BARE_EVENT_FOCUS:
        /* Keys released while another window had focus never arrive. */
        ctx->window_focused = e->as.focused;
        if (!e->as.focused) release_all(ctx);
        break;
    default:
        break;
    }
}

void bare__input_begin(BareContext *ctx) {
    ctx->cursor = BARE_CURSOR_DEFAULT;
    ctx->hover.count = 0;
    /* Disabled elements are in it too (tree.c skips them): their ancestors are hovered. */
    int i = ctx->mouse_in ? bare__hit_find(ctx, ctx->mouse) : -1;
    if (i >= 0) bare__hit_chain(ctx, i, &ctx->hover);
    ctx->hover_top = ctx->hover.count ? ctx->hover.ids[0] : 0;
}

bool bare__input_end(BareContext *ctx) {
    /* Another frame is needed when the UI moved under a still mouse (the
     * hover changed), or after a click or key press: the app may have
     * declared elements before it reacted to it. */
    bool again = false;
    BareId top = 0;
    if (ctx->mouse_in) {
        int i = bare__hit_find(ctx, ctx->mouse);
        if (i >= 0) top = ctx->hits[i].id;
    }
    if (top != ctx->hover_top) again = true;
    ctx->mouse_moved = false;
    ctx->wheel = (BareVec2){ 0, 0 };
    if (ctx->side_pressed) again = true;
    ctx->side_pressed = 0;
    ctx->press_new = false;
    ctx->press_began.count = 0;
    for (int s = 0; s < BARE__PRESS_COUNT; s++) {
        if (ctx->clicked[s].count) again = true;
        ctx->clicked[s].count = 0;
    }
    for (int k = 0; k < BARE_KEY_COUNT_; k++) {
        if (ctx->key_pressed[k]) again = true;
        ctx->key_pressed[k] = 0;
    }
    return again;
}

BareCursor bare_ctx_cursor(const BareContext *ctx) {
    BareCursor pan = ctx ? bare__pan_cursor(ctx) : BARE_CURSOR_DEFAULT;
    if (pan) return pan;
    if (!ctx || ctx->cursor == BARE_CURSOR_ARROW) return BARE_CURSOR_DEFAULT;   /* platforms know the arrow as 0 */
    return ctx->cursor;
}

/* ---- public queries on the current context ------------------------------ */

BareVec2 bare_mouse(void) {
    BareContext *ctx = bare_ctx_current();
    return ctx ? ctx->mouse : (BareVec2){ 0, 0 };
}

bool bare_mouse_back(void) {
    BareContext *ctx = bare_ctx_current();
    return ctx && (ctx->side_pressed & 1);
}

bool bare_mouse_forward(void) {
    BareContext *ctx = bare_ctx_current();
    return ctx && (ctx->side_pressed & 2);
}

BareVec2 bare_wheel(void) {
    BareContext *ctx = bare_ctx_current();
    return ctx ? ctx->wheel : (BareVec2){ 0, 0 };
}

/* While a field has focus, keys that type don't count as held for the app
 * (WASD doesn't walk while you write). */
bool bare__key_down(const BareContext *ctx, BareKey key) {
    if (key == BARE_KEY_SHORTCUT) return ctx->key_down[ctx->shared->mac_keys ? BARE_KEY_SUPER : BARE_KEY_CTRL];
    if (key <= BARE_KEY_NONE || key >= BARE_KEY_COUNT_ || !ctx->key_down[key]) return false;
    if (ctx->focus_id && (ctx->focus_kind & BARE__FOCUS_FIELD) && bare__edit_types(ctx, key, bare__mods(ctx)))
        return false;
    return true;
}

bool bare__key_pressed(const BareContext *ctx, BareKey key) {
    return key > BARE_KEY_NONE && key < BARE_KEY_COUNT_ && ctx->key_pressed[key];
}

/* What the app asked about the key a test watches. */
static bool asked(BareContext *ctx, BareKey key, bool got) {
    if (ctx->watch_key && ctx->watch_key == (int)key) ctx->watch |= got ? BARE__WATCH_GIVEN : BARE__WATCH_DENIED;
    return got;
}

bool bare_key_down(BareKey key) {
    BareContext *ctx = bare_ctx_current();
    bool down = ctx && asked(ctx, key, bare__key_down(ctx, key));
    if (down) ctx->saw_key_down = true;
    return down;
}

bool bare_key_pressed(BareKey key) {
    BareContext *ctx = bare_ctx_current();
    return ctx && asked(ctx, key, bare__key_pressed(ctx, key));
}
