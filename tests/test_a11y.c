/* Accessibility tree (a11y.c), headless: what a screen reader would read
 * after a frame, the events between frames, and the actions it can take. */
#include "bare_test.h"
#include "bare.h"
#include "internal.h"
#include <stdio.h>
#include <string.h>

static BareContext *ctx;

static void begin(void) {
    if (!ctx) {
        ctx = bare_ctx_create(NULL);
        bare_ctx_make_current(ctx);
        bare_ctx_a11y_listen(ctx, true);
    }
    bare_ctx_begin(ctx, 800, 600, 1.0f, 0.0);
}
static const BareA11yTree *end(void) {
    bare_ctx_end(ctx, NULL);
    return bare_ctx_a11y_update(ctx);
}
static void reset(void) { bare_ctx_destroy(ctx); ctx = NULL; }

static int find(const BareA11yTree *t, const char *id) { return bare_a11y_find(t, bare_id(id)); }
static const char *name_of(const BareA11yTree *t, int i) { return i >= 0 ? bare_a11y_str(t, t->nodes[i].name) : NULL; }
static bool has_event(const BareA11yTree *t, BareA11yEventKind kind, BareId id) {
    for (int i = 0; i < t->event_count; i++)
        if (t->events[i].kind == kind && (!id || t->events[i].id == id)) return true;
    return false;
}

/* A little file manager: a toolbar of icon buttons, a list of rows, a field. */
static int sel = 1, current = 1, clicks, opens;
static char field[64] = "C:\\Users";
static bool wrap;
static bool field_changed;

static const BareA11yTree *frame(void) {
    begin();
    bare_column(.width = BARE_GROW) {
        bare_row(.id = BARE_ID("tools"), .a11y = { .role = BARE_ROLE_TOOLBAR, .label = "Navigation" }) {
            BareState s;
            {
                char label[16];
                snprintf(label, sizeof label, "%s", "Back");   /* on the stack: must be copied */
                s = bare_box(.id = BARE_ID("back"), .width = 32, .height = 32,
                             .a11y = { .role = BARE_ROLE_BUTTON, .label = label, .keys = "Alt+Left" });
            }
            if (s.clicked) clicks++;
            bare_row(.id = BARE_ID("up"), .width = 32, .height = 32, .a11y = { .role = BARE_ROLE_BUTTON }) {
                bare_text("\xEE\x80\x80");   /* an icon (U+E000): not read */
                bare_text("Up one level");
            }
            bare_text("\xEF\xA3\xBF");       /* an icon on its own (U+F8FF): no node */
        }
        field_changed = bare_input(field, sizeof field, .id = BARE_ID("address"), .label = "Address", .width = 300).changed;
        bare_checkbox("Wrap", &wrap, .id = BARE_ID("wrap"));
        bare_column(.id = BARE_ID("files"), .height = 90, .scroll = BARE_SCROLL_Y,
                    .a11y = { .role = BARE_ROLE_LIST, .label = "Files", .multiple = true }) {
            static const char *names[] = { "alpha.txt", "beta", "gamma.mp4", "delta", "epsilon" };
            for (int i = 0; i < 5; i++) {
                BareState s = { 0 };
                bare_row(.id = BARE_IDI("row", i), .height = 30, .width = BARE_GROW,
                         .a11y = { .role = BARE_ROLE_LIST_ITEM, .selected = i == sel, .focused = i == current,
                                   .index = i + 1, .count = 5, .value = i == 1 ? "Folder" : NULL }) {
                    bare_text(names[i]);
                    bare_text(i == 1 ? "12 items" : "4 KB", .size = 12);
                    s = bare_this();
                }
                if (s.clicked && !s.double_clicked) sel = current = i;
                if (s.double_clicked) opens++;
            }
        }
        bare_text("5 items");   /* the status line: read as text of its own */
    }
    return end();
}

TEST(names_roles_and_structure) {
    reset();
    const BareA11yTree *t = frame();
    CHECK(t && t->count > 0);
    int tools = find(t, "tools"), back = find(t, "back"), up = find(t, "up");
    CHECK(tools >= 0 && back >= 0 && up >= 0);
    CHECK(t->nodes[tools].role == BARE_ROLE_TOOLBAR);
    CHECK(!strcmp(name_of(t, back), "Back"));
    CHECK(!strcmp(bare_a11y_str(t, t->nodes[back].keys), "Alt+Left"));
    CHECK(!strcmp(name_of(t, up), "Up one level"));                 /* the text inside it */
    CHECK(t->nodes[back].parent == tools && t->nodes[up].parent == tools);
    CHECK(t->nodes[tools].first_child == back && t->nodes[back].next == up && t->nodes[up].prev == back);

    int address = find(t, "address");
    CHECK(address >= 0 && t->nodes[address].role == BARE_ROLE_EDIT);
    CHECK(!strcmp(name_of(t, address), "Address"));
    CHECK(!strcmp(bare_a11y_str(t, t->nodes[address].value), "C:\\Users"));
    CHECK(t->nodes[address].first_child < 0);                       /* its text is its value, not a child */

    int wrapbox = find(t, "wrap");
    CHECK(wrapbox >= 0 && t->nodes[wrapbox].role == BARE_ROLE_CHECKBOX && !t->nodes[wrapbox].checked);
    CHECK(!strcmp(name_of(t, wrapbox), "Wrap"));

    int list = find(t, "files");
    CHECK(list >= 0 && t->nodes[list].multiple);
    int row1 = bare_a11y_find(t, bare_id_index("row", 1));
    CHECK(row1 >= 0 && t->nodes[row1].parent == list && t->nodes[row1].container == list);
    CHECK(!strcmp(name_of(t, row1), "beta 12 items"));
    CHECK(!strcmp(bare_a11y_str(t, t->nodes[row1].value), "Folder"));
    CHECK(t->nodes[row1].selected && t->nodes[row1].index == 2 && t->nodes[row1].count == 5);

    /* Text outside any control is a node of its own; the top level is linked. */
    bool status = false;
    for (int i = 0; i < t->count; i++)
        if (t->nodes[i].role == BARE_ROLE_TEXT && !strcmp(name_of(t, i), "5 items") && t->nodes[i].parent < 0)
            status = true;
    CHECK(status);
    CHECK(t->nodes[tools].parent < 0 && t->nodes[tools].next == address);
    CHECK(t->nodes[up].next < 0);   /* the lone icon made no text node in the toolbar */
}

TEST(offscreen_rows_in_a_scrolled_list) {
    reset();
    frame();
    const BareA11yTree *t = frame();
    int row0 = bare_a11y_find(t, bare_id_index("row", 0)), row4 = bare_a11y_find(t, bare_id_index("row", 4));
    CHECK(row0 >= 0 && row4 >= 0);
    CHECK(!t->nodes[row0].offscreen);
    CHECK(t->nodes[row4].offscreen);   /* 90 px tall: rows 3 and 4 are clipped away */
}

TEST(focus_follows_the_app_then_bare) {
    reset();
    frame();
    const BareA11yTree *t = frame();
    CHECK(t->focus == bare_a11y_find(t, bare_id_index("row", 1)));
    current = 3;
    t = frame();
    CHECK(t->focus == bare_a11y_find(t, bare_id_index("row", 3)));
    CHECK(has_event(t, BARE_A11Y_FOCUS, bare_id_index("row", 3)));
    current = 1;
}

TEST(events_for_changes) {
    reset();
    sel = 1;
    const BareA11yTree *t = frame();
    CHECK(has_event(t, BARE_A11Y_STRUCTURE, 0));   /* the first tree */
    t = frame();
    CHECK(t->event_count == 0);                    /* nothing changed */
    sel = 2;
    t = frame();
    CHECK(has_event(t, BARE_A11Y_ADDED, bare_id_index("row", 2)));     /* a multiple-selection list */
    CHECK(has_event(t, BARE_A11Y_REMOVED, bare_id_index("row", 1)));
    snprintf(field, sizeof field, "%s", "D:\\");
    t = frame();
    CHECK(has_event(t, BARE_A11Y_VALUE, bare_id("address")));
    CHECK(!has_event(t, BARE_A11Y_STRUCTURE, 0));
    sel = 1;
    snprintf(field, sizeof field, "%s", "C:\\Users");
}

TEST(actions_click_open_type_focus) {
    reset();
    frame();
    clicks = 0;
    bare_ctx_a11y_act(ctx, bare_id("back"), BARE_A11Y_CLICK, NULL);
    frame();
    CHECK(clicks == 1);
    frame();
    CHECK(clicks == 1);   /* once only */

    bare_ctx_a11y_act(ctx, bare_id_index("row", 4), BARE_A11Y_CLICK, NULL);
    const BareA11yTree *t = frame();
    CHECK(sel == 4 && current == 4);
    t = frame();
    CHECK(t->nodes[bare_a11y_find(t, bare_id_index("row", 4))].selected);

    opens = 0;
    bare_ctx_a11y_act(ctx, bare_id_index("row", 0), BARE_A11Y_DOUBLE, NULL);
    frame();
    CHECK(opens == 1);

    bare_ctx_a11y_act(ctx, bare_id("wrap"), BARE_A11Y_CLICK, NULL);
    frame();
    CHECK(wrap);
    t = frame();
    CHECK(t->nodes[bare_a11y_find(t, bare_id("wrap"))].checked);

    bare_ctx_a11y_act(ctx, bare_id("address"), BARE_A11Y_SET_TEXT, "E:\\\xD0\x9F\xD1\x80\xD0\xB8");   /* E:\При */
    frame();
    CHECK(field_changed);
    CHECK(!strcmp(field, "E:\\\xD0\x9F\xD1\x80\xD0\xB8"));

    bare_ctx_a11y_act(ctx, bare_id("address"), BARE_A11Y_SET_FOCUS, NULL);
    frame();
    CHECK(bare_focused() == bare_id("address"));
    sel = current = 1;
    wrap = false;
    snprintf(field, sizeof field, "%s", "C:\\Users");
}

TEST(set_text_fits_the_buffer) {
    reset();
    frame();
    char long_text[200];
    memset(long_text, 'x', sizeof long_text - 3);
    memcpy(long_text + sizeof long_text - 3, "\xC3\xA9", 3);   /* ends in a two-byte character */
    bare_ctx_a11y_act(ctx, bare_id("address"), BARE_A11Y_SET_TEXT, long_text);
    frame();
    CHECK(strlen(field) == sizeof field - 1);
    snprintf(field, sizeof field, "%s", "C:\\Users");
}

TEST(announce_once) {
    reset();
    frame();
    begin();
    bare_announce("Copied 3 items", false);
    bare_ctx_end(ctx, NULL);
    const BareA11yTree *t = bare_ctx_a11y_update(ctx);
    CHECK(t->announce && !strcmp(t->announce, "Copied 3 items") && !t->interrupt);
    t = frame();
    CHECK(!t->announce);
}

TEST(nothing_is_built_until_asked) {
    reset();
    ctx = bare_ctx_create(NULL);
    bare_ctx_make_current(ctx);
    bare_ctx_begin(ctx, 800, 600, 1.0f, 0.0);
    bare_box(.a11y = { .role = BARE_ROLE_BUTTON, .label = "Go" });
    bare_ctx_end(ctx, NULL);
    CHECK(bare_ctx_a11y_update(ctx) == NULL);   /* starts listening: names are kept from the next frame */
    bare_ctx_begin(ctx, 800, 600, 1.0f, 0.0);
    bare_box(.a11y = { .role = BARE_ROLE_BUTTON, .label = "Go" });
    bare_ctx_end(ctx, NULL);
    const BareA11yTree *t = bare_ctx_a11y_update(ctx);
    CHECK(t && t->count == 1 && !strcmp(name_of(t, 0), "Go"));
}

TEST(a_style_never_carries_a_role) {
    reset();
    static const BareBox look = { .radius = 4, .a11y = { .role = BARE_ROLE_BUTTON, .label = "Styled" } };
    begin();
    bare_box(.style = &look, .id = BARE_ID("plain"));
    const BareA11yTree *t = end();
    CHECK(find(t, "plain") < 0);
}

/* A table of 1,000 rows, only those on screen declared, under a header with a sorted column. */
static const BareA11yTree *table_frame(void) {
    begin();
    bare_column(.width = BARE_GROW) {
        bare_row(.id = BARE_ID("head"), .a11y = { .role = BARE_ROLE_HEADER }) {
            bare_box(.id = BARE_ID("h_name"), .width = 100, .height = 20,
                     .a11y = { .role = BARE_ROLE_HEADER_ITEM, .label = "Name", .status = "Sorted ascending" });
            bare_box(.id = BARE_ID("h_size"), .width = 100, .height = 20,
                     .a11y = { .role = BARE_ROLE_HEADER_ITEM, .label = "Size" });
        }
        bare_column(.id = BARE_ID("grid"), .height = 200, .scroll = BARE_SCROLL_Y,
                    .a11y = { .role = BARE_ROLE_TABLE, .label = "Files" }) {
            bare_visible(i, 1000, 20) {
                char name[16];
                snprintf(name, sizeof name, "file %d", i);
                bare_row(.id = BARE_IDI("r", (uint32_t)i), .height = 20,
                         .a11y = { .role = BARE_ROLE_ROW, .label = name, .index = i + 1, .count = 1000 }) {
                    bare_row(.width = 100, .a11y = { BARE_ROLE_CELL }) { bare_text(name); }
                    bare_row(.width = 100, .a11y = { BARE_ROLE_CELL }) { bare_text("1 KB"); }
                }
            }
        }
    }
    return end();
}

TEST(tables_and_rows_not_declared) {
    reset();
    table_frame();
    const BareA11yTree *t = table_frame();
    int g = find(t, "grid"), h = find(t, "head");
    CHECK(g >= 0 && h >= 0);
    CHECK(t->nodes[g].header == h);
    CHECK(t->nodes[g].items == 1000);
    CHECK(t->nodes[g].virt);
    CHECK(t->nodes[find(t, "h_size")].column == 1);
    CHECK(!strcmp(bare_a11y_str(t, t->nodes[find(t, "h_name")].status), "Sorted ascending"));
    int r0 = bare_a11y_find(t, bare_id_index("r", 0));
    CHECK(r0 >= 0 && t->nodes[r0].container == g);
    int cells = 0;
    for (int c = t->nodes[r0].first_child; c >= 0; c = t->nodes[c].next) {
        CHECK(t->nodes[c].role == BARE_ROLE_CELL && t->nodes[c].column == cells && t->nodes[c].container == g);
        cells++;
    }
    CHECK(cells == 2);
    CHECK(!strcmp(name_of(t, t->nodes[r0].first_child), "file 0"));
    CHECK(bare_a11y_find(t, bare_id_index("r", 600)) < 0);   /* not declared */

    /* A screen reader asks for row 601: it's declared two frames on (scroll, then lay out). */
    bare_ctx_a11y_show_item(ctx, bare_id("grid"), 601);
    table_frame();
    t = table_frame();
    int r = bare_a11y_find(t, bare_id_index("r", 600));
    CHECK(r >= 0);
    CHECK(r >= 0 && !t->nodes[r].offscreen);
    CHECK(bare_a11y_find(t, bare_id_index("r", 0)) < 0);

    /* and a declared row shown again: back to the top */
    bare_ctx_a11y_show_item(ctx, bare_id("grid"), 1);
    table_frame();
    t = table_frame();
    r = bare_a11y_find(t, bare_id_index("r", 0));
    CHECK(r >= 0 && !t->nodes[r].offscreen);

    /* the sort changes: a status event */
    begin();
    bare_row(.id = BARE_ID("head"), .a11y = { .role = BARE_ROLE_HEADER }) {
        bare_box(.id = BARE_ID("h_name"), .width = 100, .height = 20,
                 .a11y = { .role = BARE_ROLE_HEADER_ITEM, .label = "Name", .status = "Sorted descending" });
    }
    t = end();
    CHECK(has_event(t, BARE_A11Y_STATUS, bare_id("h_name")));
}

/* Tiles: several items to a declared row of the bare_visible run. */
static const BareA11yTree *tiles_frame(void) {
    begin();
    bare_column(.id = BARE_ID("tiles"), .height = 100, .scroll = BARE_SCROLL_Y,
                .a11y = { .role = BARE_ROLE_LIST, .label = "Tiles" }) {
        bare_visible(r, 250, 50) {
            bare_row(.id = BARE_IDI("trow", (uint32_t)r), .height = 50) {
                for (int c = 0; c < 4; c++) {
                    int i = r * 4 + c;
                    bare_box(.id = BARE_IDI("tile", (uint32_t)i), .width = 40, .height = 40,
                             .a11y = { .role = BARE_ROLE_LIST_ITEM, .label = "t", .index = i + 1, .count = 1000 });
                }
            }
        }
    }
    return end();
}

/* Rows that don't say which they are: they are counted, also when the list is scrolled already. */
static const BareA11yTree *plain_rows_frame(void) {
    begin();
    bare_column(.id = BARE_ID("plain"), .height = 100, .scroll = BARE_SCROLL_Y, .a11y = { .role = BARE_ROLE_LIST, .label = "Plain" }) {
        bare_visible(i, 1000, 20) {
            bare_box(.id = BARE_IDI("prow", (uint32_t)i), .width = 40, .height = 20, .a11y = { .role = BARE_ROLE_LIST_ITEM, .label = "r" });
        }
    }
    return end();
}

TEST(rows_without_an_index_scroll_to_the_right_row) {
    reset();
    plain_rows_frame();
    plain_rows_frame();
    static const int to[] = { 601, 11, 901 };
    for (int k = 0; k < 3; k++) {
        bare_ctx_a11y_show_item(ctx, bare_id("plain"), to[k]);
        plain_rows_frame();
        const BareA11yTree *t = plain_rows_frame();
        int r = bare_a11y_find(t, bare_id_index("prow", (uint32_t)to[k] - 1));
        CHECK(r >= 0 && !t->nodes[r].offscreen);
    }
}

TEST(rows_of_tiles_scroll_to_the_right_row) {
    reset();
    tiles_frame();
    tiles_frame();
    bare_ctx_a11y_show_item(ctx, bare_id("tiles"), 803);   /* row 200 */
    tiles_frame();
    const BareA11yTree *t = tiles_frame();
    int k = bare_a11y_find(t, bare_id_index("tile", 802));
    CHECK(k >= 0 && !t->nodes[k].offscreen);
}

TEST(a_dialog_is_named_by_its_title) {
    reset();
    begin();
    bare_stack(.id = BARE_ID("sheet"), .a11y = { .role = BARE_ROLE_DIALOG }) {
        bare_column() {
            bare_text("\xEE\x80\x81");   /* its icon */
            bare_text("Delete 3 items?");
            bare_text("They go to the Recycle Bin.");
        }
    }
    end();
    begin();
    bare_stack(.id = BARE_ID("sheet"), .a11y = { .role = BARE_ROLE_DIALOG }) {
        bare_column() {
            bare_text("\xEE\x80\x81");
            bare_text("Delete 3 items?");
            bare_text("They go to the Recycle Bin.");
        }
    }
    const BareA11yTree *t = end();
    CHECK(!strcmp(name_of(t, find(t, "sheet")), "Delete 3 items?"));
}

/* A screen reader sets a slider: the value, the node and the event in the next frame. */
static float level = 20;
static bool level_moved;
static const BareA11yTree *slider_frame(void) {
    begin();
    level_moved = bare_slider(&level, 0, 100, .id = bare_id("level"));
    bare_box(.id = bare_id("plain"), .width = 10, .height = 10, .focusable = true);
    return end();
}

TEST(a_screen_reader_sets_a_slider) {
    reset();
    level = 20;
    slider_frame();
    slider_frame();
    bare_ctx_a11y_set_value(ctx, bare_id("level"), 70);
    const BareA11yTree *t = slider_frame();
    CHECK(level_moved);
    CHECK(level == 70);
    int k = find(t, "level");
    CHECK(k >= 0 && t->nodes[k].now == 70);
    CHECK(has_event(t, BARE_A11Y_RANGE, bare_id("level")));
    slider_frame();
    CHECK(!level_moved);   /* once only */

    bare_ctx_a11y_set_value(ctx, bare_id("level"), 500);   /* the core clamps it */
    slider_frame();
    CHECK(level == 100);

    bare_ctx_a11y_set_value(ctx, bare_id("plain"), 5);     /* not a slider: nothing, and gone after a frame */
    slider_frame();
    CHECK(level == 100 && !level_moved);
    CHECK(ctx->a11y_value_id == 0);
}

/* The focus ring: one border command around the focused box, for the keyboard (or always). */
static int ring_frame(void) {
    begin();
    bare_box(.id = bare_id("knob"), .x = 100, .y = 100, .width = 40, .height = 20, .focusable = true,
             .position = BARE_ABSOLUTE);
    bare_ctx_end(ctx, NULL);
    const BareDrawList *l = &ctx->list;
    int rings = 0;
    for (int i = 0; i < l->cmd_count; i++) {
        const BareRectCmd *r = &l->cmds[i].as.rect;
        if (l->cmds[i].kind == BARE_CMD_RECT && r->border == 2 && r->rect.x == 97 && r->rect.y == 97 &&
            r->rect.w == 46 && r->rect.h == 26 && r->border_color.r > 0.99f)
            rings++;
    }
    return rings;
}

TEST(a_focus_ring_for_the_keyboard) {
    reset();
    ring_frame();
    bare_ctx_set_focus_ring(ctx, (BareFocusRing){ { 255, 0, 0, 255 }, 2, 1, false });
    bare_ctx_a11y_act(ctx, bare_id("knob"), BARE_A11Y_SET_FOCUS, NULL);   /* as bare_focus */
    CHECK(ring_frame() == 1);
    ctx->focus_how = 1;                                                   /* from a mouse press */
    CHECK(ring_frame() == 0);
    bare_ctx_set_focus_ring(ctx, (BareFocusRing){ { 255, 0, 0, 255 }, 2, 1, true });
    CHECK(ring_frame() == 1);
    bare_ctx_set_focus_ring(ctx, (BareFocusRing){ { 255, 0, 0, 255 }, 0, 1, true });
    CHECK(ring_frame() == 0);
}

/* A dialog keeps Tab inside it; without it, Tab goes round everything. */
static bool dialog_open = true;
static void dialog_frame(void) {
    begin();
    bare_box(.id = bare_id("outside1"), .width = 10, .height = 10, .focusable = true);
    if (dialog_open)
        bare_column(.id = bare_id("dialog"), .a11y = { .role = BARE_ROLE_DIALOG, .label = "Ask" }) {
            bare_box(.id = bare_id("yes"), .width = 10, .height = 10, .focusable = true);
            bare_box(.id = bare_id("no"), .width = 10, .height = 10, .focusable = true);
        }
    bare_box(.id = bare_id("outside2"), .width = 10, .height = 10, .focusable = true);
    end();
}
static void press_tab(bool back) {
    bare_ctx_event(ctx, &(BareEvent){ .kind = BARE_EVENT_KEY,
                                      .as.key = { .key = BARE_KEY_TAB, .down = true, .mods = back ? BARE_MOD_SHIFT : 0 } });
    bare_ctx_event(ctx, &(BareEvent){ .kind = BARE_EVENT_KEY, .as.key = { .key = BARE_KEY_TAB, .down = false } });
    dialog_frame();
}

TEST(a_dialog_keeps_tab_inside) {
    reset();
    dialog_open = true;
    dialog_frame();
    dialog_frame();
    press_tab(false);
    CHECK(bare_focused() == bare_id("yes"));
    press_tab(false);
    CHECK(bare_focused() == bare_id("no"));
    press_tab(false);
    CHECK(bare_focused() == bare_id("yes"));   /* round inside the dialog */
    press_tab(true);
    CHECK(bare_focused() == bare_id("no"));
    dialog_open = false;
    dialog_frame();
    press_tab(false);
    CHECK(bare_focused() == bare_id("outside1") || bare_focused() == bare_id("outside2"));
}

TEST(a_field_reports_its_caret) {
    reset();
    const BareA11yTree *t = frame();
    int i = find(t, "address");
    CHECK(i >= 0 && t->nodes[i].caret == -1 && t->nodes[i].anchor == -1);   /* no focus: no caret */
    bare_ctx_a11y_act(ctx, bare_id("address"), BARE_A11Y_SET_FOCUS, NULL);
    frame();
    t = frame();
    i = find(t, "address");
    int len = (int)strlen(field);
    CHECK(t->nodes[i].caret == len && t->nodes[i].anchor == len);   /* focused by a screen reader: at the end */
    bare_ctx_a11y_select_text(ctx, bare_id("address"), 3, 1);
    frame();
    t = frame();
    i = find(t, "address");
    CHECK(t->nodes[i].anchor == 3 && t->nodes[i].caret == 1);
    bare_ctx_a11y_select_text(ctx, bare_id("address"), 0, 99);   /* past the end: clamped */
    t = frame();
    i = find(t, "address");
    CHECK(t->nodes[i].caret == len && t->nodes[i].anchor == 0);
    CHECK(has_event(t, BARE_A11Y_CARET, bare_id("address")));
    CHECK(!strcmp(field, "C:\\Users"));   /* moving the caret never changes the text */
}

static BareState off_button;

static const BareA11yTree *off_frame(bool panel) {
    begin();
    bare_column(.id = BARE_ID("panel"), .disabled = panel, .a11y = { .role = BARE_ROLE_GROUP })
        off_button = bare_button("Save", .id = BARE_ID("save"), .disabled = !panel);
    bare_button("Other", .id = BARE_ID("other"));
    return end();
}

TEST(disabled_a11y) {
    for (int panel = 0; panel < 2; panel++) {   /* by itself, then by what it is in */
        reset();
        const BareA11yTree *t = off_frame(panel);
        CHECK(t->nodes[find(t, "save")].disabled && !t->nodes[find(t, "save")].focusable);
        CHECK(t->nodes[find(t, "panel")].disabled == (panel == 1));
        CHECK(!t->nodes[find(t, "other")].disabled && t->nodes[find(t, "other")].focusable);
        bare_ctx_a11y_act(ctx, bare_id("save"), BARE_A11Y_CLICK, NULL);
        off_frame(panel);
        CHECK(!off_button.clicked);
        bare_ctx_a11y_act(ctx, bare_id("save"), BARE_A11Y_DOUBLE, NULL);
        off_frame(panel);
        CHECK(!off_button.clicked && !off_button.double_clicked);
        bare_ctx_a11y_act(ctx, bare_id("other"), BARE_A11Y_SET_FOCUS, NULL);
        off_frame(panel);
        bare_ctx_a11y_act(ctx, bare_id("save"), BARE_A11Y_SET_FOCUS, NULL);
        off_frame(panel);
        CHECK(bare_focused() == bare_id("other"));   /* focus isn't taken from where it was */
    }
}

static const BareA11yTree *field_frame(bool off) {
    begin();
    bare_input(field, sizeof field, .id = BARE_ID("address"), .width = 300, .disabled = off);
    return end();
}

/* Ignored, not kept until the field is enabled: also by a field that never had focus (no editing state yet). */
TEST(a_disabled_field_ignores_a_selection) {
    for (int had_focus = 0; had_focus < 2; had_focus++) {
        reset();
        field_frame(false);
        if (had_focus) {
            bare_ctx_a11y_act(ctx, bare_id("address"), BARE_A11Y_SET_FOCUS, NULL);
            field_frame(false);
        }
        field_frame(true);
        bare_ctx_a11y_select_text(ctx, bare_id("address"), 3, 1);
        field_frame(true);
        field_frame(false);
        bare_ctx_a11y_act(ctx, bare_id("address"), BARE_A11Y_SET_FOCUS, NULL);
        field_frame(false);
        const BareA11yTree *t = field_frame(false);
        int i = find(t, "address"), len = (int)strlen(field);
        CHECK(t->nodes[i].caret == len && t->nodes[i].anchor == len);
    }
}

/* ---- .label -------------------------------------------------------------------------- */

static bool is(const BareA11yTree *t, int i, BareRole role, const char *name) {
    return i >= 0 && t->nodes[i].role == role && name_of(t, i) && !strcmp(name_of(t, i), name);
}

TEST(label_names_a_slider) {
    reset();
    int v = 40;
    float f = 40;
    char name[16];
    begin();
    snprintf(name, sizeof name, "Volume");
    bare_slider(&v, 0, 100, .id = BARE_ID("int"), .label = name);
    bare_slider(&f, 0, 100, .id = BARE_ID("float"), .label = name);
    snprintf(name, sizeof name, "gone");   /* copied as it was declared, like the names in .a11y */
    const BareA11yTree *t = end();
    CHECK(is(t, find(t, "int"), BARE_ROLE_SLIDER, "Volume") && t->nodes[find(t, "int")].now == 40);
    CHECK(is(t, find(t, "float"), BARE_ROLE_SLIDER, "Volume"));
}

TEST(label_names_the_other_widgets) {      /* over the text they show */
    reset();
    bool on = false;
    begin();
    bare_button("x", .id = BARE_ID("button"), .label = "Close");
    bare_checkbox("Wrap", &on, .id = BARE_ID("check"), .label = "Wrap lines");
    bare_checkbox("Wrap", &on, .id = BARE_ID("check2"), .label = "A", .a11y.label = "B");
    bare_list_item("1", false, .id = BARE_ID("item"), .label = "First");
    const BareA11yTree *t = end();
    CHECK(is(t, find(t, "button"), BARE_ROLE_BUTTON, "Close"));
    CHECK(is(t, find(t, "check"), BARE_ROLE_CHECKBOX, "Wrap lines"));
    CHECK(is(t, find(t, "check2"), BARE_ROLE_CHECKBOX, "B"));
    CHECK(is(t, find(t, "item"), BARE_ROLE_LIST_ITEM, "First"));
}

TEST(label_makes_a_button_of_what_reacts) {
    static const BareBox look = { .cursor = BARE_CURSOR_HAND };
    reset();
    int went = 0;
    for (int frame = 0; frame < 2; frame++) {
        begin();
        if (bare_box(.id = BARE_ID("box"), .width = 9, .height = 9, .label = "Go", .focusable = true).clicked) went++;
        bare_row(.id = BARE_ID("back"), .label = "Back", .hover = { .scale = 1.1f }) { bare_text("<", .size = 14); }
        bare_row(.id = BARE_ID("styled"), .label = "Styled", .style = &look) {}
        const BareA11yTree *t = end();
        CHECK(is(t, find(t, "back"), BARE_ROLE_BUTTON, "Back"));
        CHECK(t->nodes[find(t, "back")].first_child < 0);   /* its text isn't read a second time */
        CHECK(is(t, find(t, "box"), BARE_ROLE_BUTTON, "Go"));
        CHECK(is(t, find(t, "styled"), BARE_ROLE_BUTTON, "Styled"));
        bare_ctx_a11y_act(ctx, bare_id("box"), BARE_A11Y_CLICK, NULL);
    }
    CHECK(went == 1);
}

TEST(label_makes_a_group_of_the_rest) {
    reset();
    begin();
    bare_row(.id = BARE_ID("tools"), .label = "Tools") { bare_button("Cut", .id = BARE_ID("cut")); }
    const BareA11yTree *t = end();
    int tools = find(t, "tools"), cut = find(t, "cut");
    CHECK(is(t, tools, BARE_ROLE_GROUP, "Tools"));
    CHECK(is(t, cut, BARE_ROLE_BUTTON, "Cut") && t->nodes[cut].parent == tools);
}

TEST(a11y_wins_over_label) {
    reset();
    begin();
    bare_box(.id = BARE_ID("link"), .label = "A", .a11y = { .role = BARE_ROLE_LINK, .label = "B" });
    bare_box(.id = BARE_ID("role"), .label = "A", .a11y = { .role = BARE_ROLE_LINK });
    const BareA11yTree *t = end();
    CHECK(is(t, find(t, "link"), BARE_ROLE_LINK, "B"));
    CHECK(is(t, find(t, "role"), BARE_ROLE_LINK, "A"));
}

TEST(a11y_label_alone_is_as_before) {
    reset();
    begin();
    bare_box(.id = BARE_ID("still"), .a11y = { .label = "B" });
    bare_box(.id = BARE_ID("reacts"), .cursor = BARE_CURSOR_HAND, .a11y.label = "B");
    bare_box(.id = BARE_ID("role"), .a11y = { .role = BARE_ROLE_BUTTON, .label = "B" });
    const BareA11yTree *t = end();
    CHECK(find(t, "still") < 0 && find(t, "reacts") < 0);
    CHECK(is(t, find(t, "role"), BARE_ROLE_BUTTON, "B"));
}

TEST(a_style_passes_no_label_on) {
    static const BareBox look = { .radius = 4, .label = "Styled", .cursor = BARE_CURSOR_HAND };
    reset();
    begin();
    bare_box(.style = &look, .id = BARE_ID("plain"));
    bare_button("", .style = &look, .id = BARE_ID("button"));
    const BareA11yTree *t = end();
    CHECK(find(t, "plain") < 0);
    CHECK(is(t, find(t, "button"), BARE_ROLE_BUTTON, ""));
}

/* The value it takes is a whole number, also in the tree of that very frame. */
TEST(a_screen_reader_sets_an_int_slider) {
    reset();
    int v = 20;
    bool moved = false;
    static const double says[] = { 0, 69.6, 70.3, 500 };
    static const int want[] = { 20, 70, 70, 100 };
    for (int i = 0; i < 4; i++) {
        if (i) bare_ctx_a11y_set_value(ctx, bare_id("v"), says[i]);
        begin();
        moved = bare_slider(&v, 0, 100, .id = BARE_ID("v"));
        const BareA11yTree *t = end();
        CHECK(v == want[i] && moved == (i == 1 || i == 3));
        CHECK(t->nodes[find(t, "v")].now == (float)want[i]);
    }
}

int main(void) {
    RUN(names_roles_and_structure);
    RUN(offscreen_rows_in_a_scrolled_list);
    RUN(focus_follows_the_app_then_bare);
    RUN(events_for_changes);
    RUN(actions_click_open_type_focus);
    RUN(set_text_fits_the_buffer);
    RUN(announce_once);
    RUN(nothing_is_built_until_asked);
    RUN(a_style_never_carries_a_role);
    RUN(tables_and_rows_not_declared);
    RUN(rows_without_an_index_scroll_to_the_right_row);
    RUN(rows_of_tiles_scroll_to_the_right_row);
    RUN(a_dialog_is_named_by_its_title);
    RUN(a_screen_reader_sets_a_slider);
    RUN(a_focus_ring_for_the_keyboard);
    RUN(a_dialog_keeps_tab_inside);
    RUN(a_field_reports_its_caret);
    RUN(disabled_a11y);
    RUN(a_disabled_field_ignores_a_selection);
    RUN(label_names_a_slider);
    RUN(label_names_the_other_widgets);
    RUN(label_makes_a_button_of_what_reacts);
    RUN(label_makes_a_group_of_the_rest);
    RUN(a11y_wins_over_label);
    RUN(a11y_label_alone_is_as_before);
    RUN(a_style_passes_no_label_on);
    RUN(a_screen_reader_sets_an_int_slider);
    reset();
    return test_report();
}
