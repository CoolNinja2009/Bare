/* widgets.c: one-call widgets (M8), built only from the public API in bare.h,
 * to show it is enough: each is a few boxes and texts with the theme's looks.
 *
 * Every widget takes a BareBox of options: .style replaces the theme's look,
 * and any field set on the call overrides that style (as for any element).
 * All are focusable: Tab reaches them, Space (and Enter for buttons) presses
 * them, a slider takes the arrow keys.
 *
 * One exception to "public": a disabled widget is drawn dimmed also when only
 * something around it is disabled, which bare.h doesn't tell (internal.h does). */
#include "bare.h"
#include "internal.h"
#include <limits.h>
#include <math.h>
#include <string.h>

static BareBox with_style(const BareBox *box, const BareBox *fallback) {
    BareBox b = *box;
    if (!b.style) b.style = fallback;
    b.focusable = true;
    return b;
}

static void open_widget(const BareBox *b, const char *file, int line) {
    bare_open_(b, file, line);
    bare__dim_disabled(bare_ctx_current());
}

/* A checkbox or slider changed after it was opened: what a test reads is what is drawn. */
static void late_state(bool checked, float now, uint8_t which) {
    BareElem *e = bare__open_elem(bare_ctx_current());
    if (!e) return;
    e->late |= which;
    e->late_checked = checked;
    e->late_now = now;
}

static bool activated(BareState s, bool enter) {
    const BareContext *ctx = bare_ctx_current();
    return s.focused && (bare__key_pressed(ctx, BARE_KEY_SPACE) || (enter && bare__key_pressed(ctx, BARE_KEY_ENTER)));
}

/* ---- button ------------------------------------------------------------------- */

BareState bare_button_(const char *label, const BareBox *box, const char *file, int line) {
    const BareTheme *t = bare_theme();
    BareBox b = with_style(box, &t->button);
    b.dir = BARE_ROW;
    if (!b.a11y.role) b.a11y.role = BARE_ROLE_BUTTON;
    BareState s;
    memset(&s, 0, sizeof s);
    open_widget(&b, file, line);
    bare_text(label ? label : "", .style = &t->body, .nowrap = true);
    s = bare_this();
    bare_close_();
    if (activated(s, true)) s.clicked = true;
    return s;
}

/* ---- checkbox ------------------------------------------------------------------- */

bool bare_checkbox_(const char *label, bool *value, const BareBox *box, const char *file, int line) {
    const BareTheme *t = bare_theme();
    static const BareBox row = { .dir = BARE_ROW, .gap = 10, .align = BARE_CENTER, .cursor = BARE_CURSOR_HAND,
                                 .radius = 6 };
    BareBox b = with_style(box, &row);
    b.dir = BARE_ROW;
    bool on = value && *value, changed = false;
    if (!b.a11y.role) b.a11y.role = BARE_ROLE_CHECKBOX;
    if (!b.a11y.label) b.a11y.label = b.label ? b.label : label ? label : "";   /* not the tick's glyph */
    b.a11y.checked = on;
    open_widget(&b, file, line);
    {
        BareState s = bare_this();
        if (s.clicked || activated(s, false)) {
            on = !on;
            changed = true;
            if (value) *value = on;
            late_state(on, 0, BARE__LATE_CHECKED);
        }
        BareColor ring = s.hovered ? t->muted : t->border;
        if (ring.a < 90) ring.a = 90;
        /* The box fills with the accent; the tick springs in. */
        bare_row(.width = 20, .height = 20, .radius = 6, .align = BARE_CENTER, .justify = BARE_CENTER,
                 .border = on ? BARE_ZERO : 1.5f, .border_color = ring,
                 .color = on ? t->accent : BARE_CLEAR, .text_color = BARE_WHITE,
                 .shadow = s.focused ? (BareShadow){ 0, 0, 0, 3, { t->accent.r, t->accent.g, t->accent.b, 90 } }
                                     : (BareShadow){ 0 },
                 .animate = BARE_EASE(0.15f, BARE_EASE_OUT)) {
            bare_row(.scale = on ? 1.0f : 0.3f, .opacity = on ? 1.0f : BARE_ZERO, .animate = BARE_SPRING_SNAPPY) {
                bare_text("\xE2\x9C\x93", .size = 14, .weight = BARE_BOLD, .line_height = 1.0f);   /* U+2713 */
            }
        }
        if (label && *label) bare_text(label, .style = &t->body);
    }
    bare_close_();
    return changed;
}

/* ---- slider ---------------------------------------------------------------------- */

#define KNOB BARE__KNOB

/* What this frame's input does to a slider. The float and the int one share it, and each does its own sums: a float has no
 * 16777217, so an int that went through one could change with nobody touching it. */
typedef struct SliderInput {
    bool  said;                 /* a screen reader set it, to: */
    float value;
    bool  held;                 /* the mouse holds the knob, at this share of the range: */
    float at;
    bool  less, more, page_less, page_more, home, end, coarse;
} SliderInput;

static SliderInput slider_input(BareState s, bool range) {
    SliderInput in;
    memset(&in, 0, sizeof in);
    in.said = bare_a11y_value(0, &in.value);
    /* Pressed: the knob follows the mouse, even outside the slider (the
     * press stays with it until the button comes up). */
    float w = s.rect.w - KNOB;
    const BareContext *ctx = bare_ctx_current();
    if (s.pressed && w > 0 && range) {
        float f = (bare_mouse().x - s.rect.x - KNOB * 0.5f) / w;
        in.held = true;
        in.at = f < 0 ? 0 : f > 1 ? 1 : f;
    }
    if ((s.focused || s.hovered) && range) {
        in.coarse = bare__key_down(ctx, BARE_KEY_SHIFT);
        in.less = bare__key_pressed(ctx, BARE_KEY_LEFT) || bare__key_pressed(ctx, BARE_KEY_DOWN);
        in.more = bare__key_pressed(ctx, BARE_KEY_RIGHT) || bare__key_pressed(ctx, BARE_KEY_UP);
        in.page_less = bare__key_pressed(ctx, BARE_KEY_PAGE_DOWN);
        in.page_more = bare__key_pressed(ctx, BARE_KEY_PAGE_UP);
        in.home = bare__key_pressed(ctx, BARE_KEY_HOME);
        in.end = bare__key_pressed(ctx, BARE_KEY_END);
    }
    return in;
}

static void slider_open(const BareBox *box, float v, float lo, float hi, const char *file, int line) {
    static const BareBox area = { .dir = BARE_ROW, .width = 220, .height = 24, .align = BARE_CENTER,
                                  .cursor = BARE_CURSOR_HAND };
    BareBox b = with_style(box, &area);
    b.dir = BARE_ROW;
    if (!b.a11y.role) b.a11y.role = BARE_ROLE_SLIDER;
    b.a11y.now = v;
    b.a11y.min = lo;
    b.a11y.max = hi;
    open_widget(&b, file, line);
    BareElem *e = bare__open_elem(bare_ctx_current());
    if (e) e->slider = true;
}

/* The track, its filled part (f, 0..1), then the knob between two growing spacers. */
static void slider_draw(BareState s, float f) {
    const BareTheme *t = bare_theme();
    bare_box(.position = BARE_ABSOLUTE, .anchor = BARE_LEFT, .width = BARE_GROW, .height = 4, .radius = 2,
             .color = t->border.a < 60 ? (BareColor){ t->border.r, t->border.g, t->border.b, 60 } : t->border,
             .passthrough = true);
    bare_box(.position = BARE_ABSOLUTE, .anchor = BARE_LEFT, .width = BARE_PERCENT(f * 100.0f), .height = 4,
             .radius = 2, .color = t->accent, .passthrough = true);
    bare_box(.width = BARE_GROW, .grow = f > 0 ? f : BARE_ZERO, .passthrough = true);
    bare_box(.width = KNOB, .height = KNOB, .radius = KNOB / 2, .color = BARE_WHITE, .passthrough = true,
             .shadow = s.focused ? (BareShadow){ 0, 0, 0, 4, { t->accent.r, t->accent.g, t->accent.b, 90 } }
                                 : (BareShadow){ 0, 1, 4, 0, { 0, 0, 0, 90 } },
             .scale = s.pressed ? 1.15f : s.hovered ? 1.08f : 1.0f, .animate = BARE_SPRING_SNAPPY);
    bare_box(.width = BARE_GROW, .grow = f < 1 ? 1 - f : BARE_ZERO, .passthrough = true);
}

bool bare_slider_(float *value, float lo, float hi, const BareBox *box, const char *file, int line) {
    float v = value ? *value : lo, old = v, span = hi - lo;
    slider_open(box, v, lo, hi, file, line);
    {
        BareState s = bare_this();
        SliderInput in = slider_input(s, span != 0);
        float step = span / (in.coarse ? 10.0f : 100.0f);
        if (in.said) v = in.value;
        if (in.held) v = lo + in.at * span;
        if (in.less) v -= step;
        if (in.more) v += step;
        if (in.page_less) v -= span / 10.0f;
        if (in.page_more) v += span / 10.0f;
        if (in.home) v = lo;
        if (in.end) v = hi;
        float a = lo < hi ? lo : hi, z = lo < hi ? hi : lo;
        if (v < a) v = a;
        if (v > z) v = z;
        if (v != old) late_state(false, v, BARE__LATE_NOW);
        slider_draw(s, span != 0 ? (v - lo) / span : 0);
    }
    bare_close_();
    if (value) *value = v;
    return v != old;
}

/* A share of the range as a step in whole numbers: at least 1, so that a key always moves it. */
static double whole_step(double span, double parts) {
    double step = floor(fabs(span) / parts + 0.5);
    if (step < 1) step = 1;
    return span < 0 ? -step : step;
}

/* The nearest whole number of a..z. Written so that no number at all (NaN) gives a. */
static int whole_in(double v, double a, double z) {
    v = floor(v + 0.5);
    return (int)(!(v > a) ? a : v > z ? z : v);
}

static double int_end(double v) { return v < INT_MIN ? INT_MIN : v > INT_MAX ? INT_MAX : v; }

bool bare_slider_int_(int *value, float lo, float hi, const BareBox *box, const char *file, int line) {
    double span = (double)hi - lo;
    /* The whole numbers inside the range that an int can have: (float)INT_MAX is one more than INT_MAX. */
    double a = int_end(ceil(lo < hi ? lo : hi)), z = int_end(floor(lo < hi ? hi : lo));
    if (z < a) z = a;   /* none: 0.2 to 0.8 */
    double v = value ? (double)*value : lo;   /* int : float would be a float */
    int old = value ? *value : a == a && z == z ? whole_in(lo, a, z) : 0, now;
    bool ranged = span == span;   /* an end that is no number, or both infinite: nothing to move in, and the value stays */
    if (!ranged) a = z = v = old = value ? *value : 0, span = 0;
    slider_open(box, (float)v, ranged ? lo : (float)v, ranged ? hi : (float)v, file, line);
    {
        BareState s = bare_this();
        SliderInput in = slider_input(s, span != 0);
        double step = whole_step(span, in.coarse ? 10 : 100), page = whole_step(span, 10);
        if (in.said) v = in.value;
        if (in.held) v = lo + in.at * span;
        if (in.less) v -= step;
        if (in.more) v += step;
        if (in.page_less) v -= page;
        if (in.page_more) v += page;
        if (in.home) v = lo;
        if (in.end) v = hi;
        now = ranged ? whole_in(v, a, z) : old;   /* v may have become lo */
        if (now != old) late_state(false, (float)now, BARE__LATE_NOW);
        BareElem *e = bare__open_elem(bare_ctx_current());
        if (in.said && e) e->box.a11y.now = (float)now;   /* the core gave it what the screen reader said, 69.6 */
        float f = span != 0 ? (float)(((double)now - lo) / span) : 0;
        slider_draw(s, f < 0 ? 0 : f > 1 ? 1 : f);
    }
    bare_close_();
    if (value) *value = now;
    return now != old;
}

/* ---- list item ------------------------------------------------------------------ */

BareState bare_list_item_(const char *label, bool selected, const BareBox *box, const char *file, int line) {
    const BareTheme *t = bare_theme();
    BareBox b = with_style(box, &t->row);
    b.dir = BARE_ROW;
    if (!b.width) b.width = BARE_GROW;
    if (!b.a11y.role) b.a11y.role = BARE_ROLE_LIST_ITEM;
    b.a11y.selected = selected;
    if (selected) {
        BareColor c = t->accent;
        c.a = 46;
        if (!b.color.a) b.color = c;
        if (!b.hover.color.a) { c.a = 62; b.hover.color = c; }
    }
    BareState s;
    open_widget(&b, file, line);
    bare_text(label ? label : "", .style = &t->body, .weight = selected ? BARE_SEMIBOLD : 0, .nowrap = true,
              .ellipsis = true);
    s = bare_this();
    bare_close_();
    if (activated(s, true)) s.clicked = true;
    return s;
}
