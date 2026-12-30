/* Widgets (M8), headless: synthetic mouse and keys against the last frame.
 *
 * The widgets are given explicit sizes, so they sit in one column from the
 * top left: button (0,0 100x40), checkbox (0,40 200x24), slider (0,64
 * 220x24), then two list items 30 px tall across the window. */
#include "bare_test.h"
#include "bare.h"
#include "internal.h"
#include <math.h>
#include <string.h>

static BareContext *ctx;
static bool again;

static void begin(void) {
    if (!ctx) {
        ctx = bare_ctx_create(NULL);
        bare_ctx_make_current(ctx);
    }
    bare_ctx_begin(ctx, 800, 600, 1.0f, 0.0);
}
static void end(void) { bare_ctx_end(ctx, &again); }
static void reset(void) { bare_ctx_destroy(ctx); ctx = NULL; }

static void move(float x, float y) {
    BareEvent e = { .kind = BARE_EVENT_MOUSE_MOVE };
    e.as.mouse.x = x; e.as.mouse.y = y;
    bare_ctx_event(ctx, &e);
}
static void button(bool down, float x, float y) {
    BareEvent e = { .kind = BARE_EVENT_MOUSE_BUTTON };
    e.as.button.button = BARE_MOUSE_LEFT; e.as.button.down = down; e.as.button.x = x; e.as.button.y = y;
    bare_ctx_event(ctx, &e);
}
static void key(BareKey k) {
    BareEvent e = { .kind = BARE_EVENT_KEY };
    e.as.key.key = k; e.as.key.down = true;
    bare_ctx_event(ctx, &e);
    e.as.key.down = false;
    bare_ctx_event(ctx, &e);
}

typedef struct Ui {
    bool pressed, toggled, moved;
    BareState item[2];
} Ui;

static bool check;
static float value = 50;
static int selected;

static Ui ui(void) {
    Ui u;
    memset(&u, 0, sizeof u);
    begin();
    bare_column(.width = BARE_GROW) {
        u.pressed = bare_button("Save", .id = BARE_ID("button"), .width = 100, .height = 40).clicked;
        u.toggled = bare_checkbox("Wrap", &check, .id = BARE_ID("check"), .width = 200, .height = 24);
        u.moved = bare_slider(&value, 0, 100, .id = BARE_ID("slider"), .width = 220, .height = 24);
        for (int i = 0; i < 2; i++) {
            u.item[i] = bare_list_item(i ? "Two" : "One", i == selected, .id = BARE_IDI("item", i), .height = 30);
            if (u.item[i].clicked) selected = i;
        }
    }
    end();
    return u;
}

static void click(float x, float y) {
    move(x, y);
    button(true, x, y);
    button(false, x, y);
}

TEST(button_click_returns_true_once) {
    ui();
    click(50, 20);
    CHECK(ui().pressed);
    CHECK(!ui().pressed);
    reset();
}

TEST(button_is_pressed_by_enter_and_space_when_focused) {
    ui();
    click(50, 20);                   /* clicking focuses it */
    ui();
    key(BARE_KEY_ENTER);
    CHECK(ui().pressed);
    key(BARE_KEY_SPACE);
    CHECK(ui().pressed);
    CHECK(!ui().pressed);
    reset();
}

TEST(checkbox_toggles_by_click_and_space) {
    check = false;
    ui();
    click(10, 52);
    Ui u = ui();
    CHECK(u.toggled && check);
    CHECK(!ui().toggled && check);   /* once */
    key(BARE_KEY_SPACE);
    u = ui();
    CHECK(u.toggled && !check);
    reset();
}

TEST(slider_maps_the_mouse_and_clamps) {
    value = 50;
    ui();
    /* the knob's centre travels from 9 to 211 (220 minus an 18 px knob) */
    move(9 + 202 * 0.25f, 76);
    button(true, 9 + 202 * 0.25f, 76);
    Ui u = ui();
    CHECK(u.moved);
    CHECK_NEAR(value, 25, 0.01f);
    move(700, 300);                  /* far outside while held: still dragging, clamped */
    ui();
    CHECK_NEAR(value, 100, 0.01f);
    move(-50, 76);
    ui();
    CHECK_NEAR(value, 0, 0.01f);
    button(false, -50, 76);
    ui();
    move(150, 76);                   /* released: moving no longer drags */
    u = ui();
    CHECK(!u.moved);
    CHECK_NEAR(value, 0, 0.01f);
    reset();
}

TEST(slider_takes_arrow_keys_when_focused) {
    value = 50;
    ui();
    button(true, 110, 76);           /* press focuses it and sets the value */
    button(false, 110, 76);
    ui();
    float at = value;
    move(400, 400);                  /* not hovered: the keys still go to the focused slider */
    key(BARE_KEY_RIGHT);
    ui();
    CHECK_NEAR(value, at + 1, 0.01f);
    key(BARE_KEY_END);
    ui();
    CHECK_NEAR(value, 100, 0.01f);
    key(BARE_KEY_HOME);
    ui();
    CHECK_NEAR(value, 0, 0.01f);
    reset();
}

TEST(list_item_selection_follows_clicks) {
    selected = 0;
    ui();
    click(400, 88 + 30 + 15);        /* the second item */
    Ui u = ui();
    CHECK(u.item[1].clicked && selected == 1);
    u = ui();
    CHECK(u.item[1].rect.w == 800);  /* items fill the list's width */
    reset();
}

/* ---- .disabled ------------------------------------------------------------- */

TEST(disabled_button_ignores_space) {
    for (int off = 0; off < 2; off++) {
        for (int frame = 0; frame < 3; frame++) {
            begin();
            BareState s = bare_button("Save", .id = BARE_ID("button"), .disabled = off && frame > 0);
            end();
            CHECK(s.clicked == (frame == 2 && !off));
            if (frame == 0) bare_focus(bare_id("button"));
            if (frame == 1) key(BARE_KEY_SPACE);
        }
        reset();
    }
}

static char text[32];

static BareState name_field(bool off) {
    BareState s = { 0 };
    begin();
    bare_column(.disabled = off) s = bare_input(text, sizeof text, .id = BARE_ID("name"), .width = 200);
    end();
    return s;
}

static void type(const char *s) {
    BareEvent e = { .kind = BARE_EVENT_TEXT };
    e.as.text.utf8 = s;
    e.as.text.len = (int)strlen(s);
    bare_ctx_event(ctx, &e);
}

TEST(disabled_input_ignores_text) {
    memcpy(text, "Ada", 4);
    name_field(false);
    click(50, 15);
    type("!");
    BareState s = name_field(false);
    CHECK(s.focused && !strcmp(text, "Ada!"));
    type("?");                       /* typed before the frame that disables it */
    s = name_field(true);
    CHECK(!s.focused && !s.changed && !strcmp(text, "Ada!"));
    click(50, 15);
    type("?");
    s = name_field(true);
    CHECK(!s.focused && !s.hovered && !strcmp(text, "Ada!"));
    CHECK(bare_focused() == 0);
    CHECK(bare_ctx_text_input(ctx, NULL) == BARE_TEXT_INPUT_NONE);
    bare_ctx_a11y_act(ctx, bare_id("name"), BARE_A11Y_SET_TEXT, "Eve");
    name_field(true);
    CHECK(!strcmp(text, "Ada!"));
    reset();
}

static BareState off_field(bool off, bool panel) {
    BareState s = { 0 };
    begin();
    bare_column(.disabled = panel) s = bare_input(text, sizeof text, .id = BARE_ID("name"), .width = 200, .disabled = off);
    end();
    return s;
}

static float opacity_of(const char *id) {
    for (int i = 0; i < ctx->elem_count; i++)
        if (ctx->elems[i].id == bare_id(id)) return ctx->elems[i].opacity;
    return -1;
}

TEST(input_option_disabled) {
    memcpy(text, "Ada", 4);
    off_field(false, false);
    click(50, 15);
    CHECK(off_field(false, false).focused);
    type("?");                       /* typed before the frame that disables it */
    BareState s = off_field(true, false);
    CHECK(!s.focused && !s.changed && !strcmp(text, "Ada"));
    bare_ctx_a11y_listen(ctx, true);
    click(50, 15);
    type("?");
    key(BARE_KEY_BACKSPACE);
    s = off_field(true, false);
    CHECK(!s.clicked && !s.hovered && !s.focused && !strcmp(text, "Ada"));
    CHECK(bare_focused() == 0 && bare_ctx_text_input(ctx, NULL) == BARE_TEXT_INPUT_NONE);
    const BareA11yTree *t = bare_ctx_a11y_update(ctx);
    int i = bare_a11y_find(t, bare_id("name"));
    CHECK(i >= 0 && t->nodes[i].disabled && !t->nodes[i].focusable);
    for (int panel = 0; panel < 2; panel++) {   /* in a disabled box too: dimmed once */
        reset();                     /* the first frame has no fade */
        off_field(true, panel == 1);
        CHECK_NEAR(opacity_of("name"), 0.5f, 1e-6);
    }
    reset();
}

/* All five widgets, each disabled by itself (the field by its style) or by the panel around them. */
static void all(bool panel, bool each, float opacity) {
    static const BareBox off = { .disabled = true };
    begin();
    bare_column(.disabled = panel) {
        bare_button("Save", .id = BARE_ID("button"), .disabled = each, .opacity = opacity);
        bare_checkbox("Wrap", &check, .id = BARE_ID("check"), .disabled = each, .opacity = opacity);
        bare_slider(&value, 0, 100, .id = BARE_ID("slider"), .disabled = each, .opacity = opacity);
        bare_list_item("One", false, .id = BARE_ID("item"), .disabled = each, .opacity = opacity);
        bare_input(text, sizeof text, .id = BARE_ID("name"), .style = each ? &off : NULL);
    }
    end();
}

TEST(disabled_widgets_are_dimmed_once) {
    static const char *const ids[] = { "button", "check", "slider", "item", "name" };
    for (int how = 0; how < 4; how++) {   /* bit 0: the panel, bit 1: each widget */
        all(how & 1, (how & 2) != 0, 0);
        for (int i = 0; i < 5; i++) CHECK_NEAR(opacity_of(ids[i]), how ? 0.5f : 1.0f, 1e-6);
        reset();
    }
    all(true, true, 0.4f);                /* the app's own opacity still applies */
    for (int i = 0; i < 4; i++) CHECK_NEAR(opacity_of(ids[i]), 0.2f, 1e-6);
    reset();
}

TEST(disabled_widgets_keep_their_values) {
    check = false;
    value = 50;
    all(true, false, 0);
    BareRect r;
    const char *const ids[] = { "check", "slider" };
    for (int i = 0; i < 2; i++) {
        CHECK(bare_ctx_rect(ctx, bare_id(ids[i]), &r));
        click(r.x + 12, r.y + r.h / 2);
        key(BARE_KEY_RIGHT);              /* over the slider the arrows would move it */
        all(true, false, 0);
        CHECK(!check && value == 50);
    }
    bare_ctx_a11y_set_value(ctx, bare_id("slider"), 80);
    all(true, false, 0);
    CHECK(value == 50);
    reset();
}

/* ---- a slider for whole numbers ----------------------------------------------- */

static int whole = 40;
static float low = 0, high = 100;

static bool int_ui(void) {
    begin();
    bool moved = bare_slider(&whole, low, high, .id = BARE_ID("whole"), .width = 220, .height = 24);
    end();
    return moved;
}

static void int_start(int v, float lo, float hi) {
    whole = v; low = lo; high = hi;
    int_ui();
}

/* Presses k with the slider focused; returns whether it moved. */
static bool int_key(BareKey k) {
    bare_focus(bare_id("whole"));
    int_ui();
    key(k);
    return int_ui();
}

TEST(slider_takes_an_int) {
    int_start(40, 0, 100);
    button(true, 110, 12);
    CHECK(int_ui() && whole == 50);
    button(false, 110, 12);
    CHECK(!int_ui() && whole == 50);
    button(true, 9 + 202 * 0.254f, 12);   /* 25.4: the nearest whole number */
    CHECK(int_ui() && whole == 25);
    move(9 + 202 * 0.256f, 12);
    CHECK(int_ui() && whole == 26);
    move(9 + 202 * 0.257f, 12);           /* the same number: it didn't move */
    CHECK(!int_ui() && whole == 26);
    move(900, 12);
    CHECK(int_ui() && whole == 100);
    button(false, 900, 12);
    begin();
    CHECK(!bare_slider((int *)NULL, 5, 100));   /* no value: it only shows */
    CHECK(!bare_slider((int *)NULL, 100, 5));
    end();
    reset();
}

TEST(int_slider_moves_by_at_least_one) {
    int_start(5, 0, 10);
    CHECK(int_key(BARE_KEY_RIGHT) && whole == 6);
    CHECK(int_key(BARE_KEY_LEFT) && whole == 5);
    CHECK(int_key(BARE_KEY_PAGE_UP) && whole == 6);
    CHECK(int_key(BARE_KEY_END) && whole == 10);
    CHECK(!int_key(BARE_KEY_RIGHT) && whole == 10);
    CHECK(int_key(BARE_KEY_HOME) && whole == 0);
    int_start(5, 10, 0);                  /* a range that runs down: right goes to its end, as with a float */
    CHECK(int_key(BARE_KEY_RIGHT) && whole == 4);
    int_start(100, 0, 1000);              /* a hundredth of the range, where that is more than 1 */
    CHECK(int_key(BARE_KEY_RIGHT) && whole == 110);
    CHECK(int_key(BARE_KEY_PAGE_DOWN) && whole == 10);
    reset();
}

TEST(int_slider_leaves_a_large_value_alone) {   /* a float has no 16777217 */
    int_start(16777217, 0, 20000000);
    CHECK(!int_ui() && whole == 16777217);
    int_start(16777217, 16777200, 16777300);
    CHECK(int_key(BARE_KEY_RIGHT) && whole == 16777218);
    CHECK(int_key(BARE_KEY_RIGHT) && whole == 16777219);
    int_start(2147483647, 0, 2147483648.0f);    /* as a float, the end of this range is no int any more */
    CHECK(!int_ui() && whole == 2147483647);
    CHECK(!int_key(BARE_KEY_END) && whole == 2147483647);
    reset();
}

TEST(int_slider_comes_into_its_range) {
    whole = 500; low = 0; high = 100;
    CHECK(int_ui() && whole == 100);
    whole = -3;
    CHECK(int_ui() && whole == 0);
    whole = 9; high = 5.5f;                     /* never past an end that isn't whole */
    CHECK(int_ui() && whole == 5);
    value = 500;                                /* the float one, as ever */
    begin();
    CHECK(bare_slider(&value, 0, 100) && value == 100);
    end();
    reset();
}

/* No range at all: the value stays, whatever is done to the slider. */
TEST(int_slider_without_a_range) {
    float none = NAN;
    const float ends[][2] = { { none, none }, { 0, none }, { none, 100 }, { INFINITY, INFINITY } };
    for (int i = 0; i < 4; i++) {
        whole = 7; low = ends[i][0]; high = ends[i][1];
        CHECK(!int_ui() && whole == 7);
        CHECK(!int_key(BARE_KEY_RIGHT) && whole == 7);
        CHECK(!int_key(BARE_KEY_HOME) && whole == 7);
        CHECK(!int_key(BARE_KEY_END) && whole == 7);
        reset();
    }
    low = 0; high = 100;
}

/* A control for either kind: each call takes the slider for its own type. */
TEST(slider_still_takes_float_pointers) {
    struct { float f; int n; } both = { 0.25f, 3 }, *s = &both;
    float f = 0.5f, *p = &f, many[2] = { 0.1f, 0.2f };
    const BareBox look = { .height = 24 };
    int *const n = &s->n;
    for (int frame = 0; frame < 2; frame++) {
        begin();
        bool moved = false;
        bare_column(.width = 220) {
            moved |= bare_slider(&f, 0, 1);
            moved |= bare_slider(p, 0, 1, .id = BARE_ID("p"), .width = 220, .height = 24);
            moved |= bare_slider(&s->f, 0, 1, .style = &look);
            moved |= bare_slider(many + 1, 0, 1);
            moved |= bare_slider(many, 0, 1);
            moved |= bare_slider(n, 0, 10);
        }
        end();
        CHECK(!moved && f == 0.5f && both.f == 0.25f && both.n == 3 && many[0] == 0.1f && many[1] == 0.2f);
    }
    BareRect r;
    CHECK(bare_ctx_rect(ctx, bare_id("p"), &r));
    button(true, r.x + 9 + 202 * 0.254f, r.y + 12);   /* and it isn't rounded */
    begin();
    bare_column(.width = 220) {
        bare_slider(&f, 0, 1);
        CHECK(bare_slider(p, 0, 1, .id = BARE_ID("p"), .width = 220, .height = 24));
    }
    end();
    CHECK_NEAR(f, 0.254f, 1e-4f);
    reset();
}

int main(void) {
    RUN(button_click_returns_true_once);
    RUN(button_is_pressed_by_enter_and_space_when_focused);
    RUN(checkbox_toggles_by_click_and_space);
    RUN(slider_maps_the_mouse_and_clamps);
    RUN(slider_takes_arrow_keys_when_focused);
    RUN(list_item_selection_follows_clicks);
    RUN(disabled_button_ignores_space);
    RUN(disabled_input_ignores_text);
    RUN(input_option_disabled);
    RUN(disabled_widgets_are_dimmed_once);
    RUN(disabled_widgets_keep_their_values);
    RUN(slider_takes_an_int);
    RUN(int_slider_moves_by_at_least_one);
    RUN(int_slider_leaves_a_large_value_alone);
    RUN(int_slider_comes_into_its_range);
    RUN(int_slider_without_a_range);
    RUN(slider_still_takes_float_pointers);
    return test_report();
}
