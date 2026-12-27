/* What a test sees (core/inspect.c, test/target.c), headless: the list of elements of a frame, how one is printed, and
 * finding one by role, name and ID. */
#include "bare_test.h"
#include "bare.h"
#include "internal.h"
#include "inspect.h"
#include "test/target.h"
#include <stdlib.h>
#include <string.h>

static BareContext *ctx;
static size_t heap_now, heap_calls;

static void *count_alloc(void *user, size_t size) { (void)user; heap_now += size; heap_calls++; return malloc(size); }
static void *count_realloc(void *user, void *p, size_t old_size, size_t size) {
    (void)user;
    heap_now += size - old_size;
    heap_calls++;
    return realloc(p, size);
}
static void count_free(void *user, void *p, size_t size) { (void)user; heap_now -= size; free(p); }

static void quiet(void *user, const char *message) { (void)user; (void)message; }

static void start(bool names) {
    BareConfig config;
    memset(&config, 0, sizeof config);
    config.allocator = (BareAllocator){ count_alloc, count_realloc, count_free, NULL };
    ctx = bare_ctx_create(&config);
    bare_ctx_make_current(ctx);
    if (names) bare__name_ids(ctx, true);
}
static void stop(void) { bare_ctx_destroy(ctx); ctx = NULL; }
static void begin(void) { bare_ctx_begin(ctx, 800, 600, 1.0f, 0.0); }
static void end(void) { bare_ctx_end(ctx, NULL); }

static char secret[32] = "hunter2", name_text[32] = "Ada";
static float volume = 40;

static void screen(void) {
    static const char *const todo[] = { "Milk", "Bread" };
    bool night = true;
    begin();
    for (int i = 0; i < 2; i++) {
        bare_row(.id = BARE_IDI("todo", i), .width = 300, .height = 40) {
            bare_text(todo[i], .size = 14);
            bare_button("Delete");
        }
    }
    bare_checkbox("Night mode", &night, .position = BARE_ABSOLUTE, .x = 296, .y = 143, .width = 118, .height = 21);
    bare_slider(&volume, 0, 100, .id = BARE_ID("volume"), .position = BARE_ABSOLUTE, .x = 382, .y = 217, .width = 240,
                .height = 24);
    bare_input(name_text, sizeof name_text, .id = BARE_ID("name"), .label = "Name", .width = 200);
    bare_input(secret, sizeof secret, .id = BARE_ID("secret"), .label = "Password", .password = true, .width = 200);
    bare_row(.id = BARE_ID("card"), .position = BARE_ABSOLUTE, .x = 500, .y = 300, .width = 200, .height = 50,
             .hover = { .color = BARE_RGB(60, 60, 60) }) {
        bare_text("Open the card", .size = 14);
    }
    bare_list_item("Kitchen", true, .id = BARE_IDI("room", 1), .position = BARE_ABSOLUTE, .x = 52, .y = 122, .width = 180,
                   .height = 41);
    end();
}

static BareTarget target(BareRole role, const char *name, const char *id) {
    BareTarget t;
    memset(&t, 0, sizeof t);
    t.role = role;
    if (name) { t.has_name = true; snprintf(t.name, sizeof t.name, "%s", name); }
    if (id) snprintf(t.id, sizeof t.id, "%s", id);
    return t;
}
static int count(const BareSeenList *l, BareTarget t) { return bare__find(l, &t, NULL, 0); }
static int only(const BareSeenList *l, BareTarget t) {
    int i = -1;
    return bare__find(l, &t, &i, 1) == 1 ? i : -1;
}
static const char *line_of(const BareSeenList *l, int i) {
    static char buf[BARE_SEEN_LINE];
    bare__seen_print(l, i, false, buf, sizeof buf);
    return buf;
}
static bool says(const BareSeenList *l, int i, const char *want) {
    const char *got = line_of(l, i);
    if (!strcmp(got, want)) return true;
    printf("       got  %s\n       want %s\n", got, want);
    return false;
}

TEST(prints_like_the_spec) {
    start(true);
    screen();
    BareSeenList l = bare__inspect(ctx, false);
    CHECK(says(&l, only(&l, target(BARE_ROLE_CHECKBOX, NULL, NULL)), "checkbox \"Night mode\" checked [296,143 118x21]"));
    CHECK(says(&l, only(&l, target(BARE_ROLE_SLIDER, NULL, NULL)),
               "slider \"\" #volume 40 (0..100) [382,217 240x24]   ! no name: give it .a11y.label"));
    CHECK(says(&l, only(&l, target(0, NULL, "card")),
               "box #card \"Open the card\" clickable? [500,300 200x50]   ! no role"));
    BareTarget room = target(0, NULL, "room");
    room.has_index = true;
    room.index = 1;
    CHECK(says(&l, only(&l, room), "list-item \"Kitchen\" #room[1] selected [52,122 180x41]"));
    CHECK(strstr(line_of(&l, only(&l, target(0, NULL, "name"))), "edit \"Name\" #name value \"Ada\" ["));
    room = target(0, NULL, "todo");   /* a box with an ID that nothing says is clickable: no hint */
    room.has_index = true;
    CHECK(says(&l, only(&l, room), "box #todo[0] [0,0 300x40]"));
    stop();
}

TEST(prints_states_and_numbers) {
    start(true);
    float half = 0.5f, big = 1234567;
    bool off = false;
    begin();
    bare_checkbox("Off", &off, .width = 100, .height = 20);
    bare_checkbox("Some", &off, .width = 100, .height = 20, .a11y = { .mixed = true });
    bare_slider(&half, -1, 1, .width = 100, .height = 20, .a11y = { .label = "Half" });
    bare_slider(&big, 0, 2000000, .width = 100, .height = 20, .a11y = { .label = "Big" });
    bare_box(.width = 100, .height = 20, .a11y = { .role = BARE_ROLE_PROGRESS, .label = "Copy", .now = 3, .max = 8,
                                                   .value = "3 of 8 files" });
    bare_column(.width = 100, .height = 20, .a11y = { .role = BARE_ROLE_LIST }) { bare_box(.width = 5, .height = 5); }
    bare_button("", .width = 100, .height = 20);
    end();
    BareSeenList l = bare__inspect(ctx, false);
    CHECK(l.count == 7);
    CHECK(says(&l, 0, "checkbox \"Off\" unchecked [0,0 100x20]"));
    CHECK(says(&l, 1, "checkbox \"Some\" mixed [0,20 100x20]"));
    CHECK(says(&l, 2, "slider \"Half\" 0.5 (-1..1) [0,40 100x20]"));
    CHECK(says(&l, 3, "slider \"Big\" 1234567 (0..2000000) [0,60 100x20]"));
    CHECK(says(&l, 4, "progress \"Copy\" 3 (0..8) value \"3 of 8 files\" [0,80 100x20]"));
    CHECK(says(&l, 5, "list [0,100 100x20]"));
    CHECK(says(&l, 6, "button \"\" [0,120 100x20]   ! no name: give it .a11y.label"));
    stop();
}

TEST(indents_by_nesting) {
    start(true);
    screen();
    BareSeenList l = bare__inspect(ctx, false);
    int i = only(&l, target(BARE_ROLE_TEXT, "Milk", NULL));
    CHECK(i >= 0);
    char buf[256];
    bare__seen_print(&l, i, true, buf, sizeof buf);
    CHECK(!strncmp(buf, "  text \"Milk\" [", 15));
    BareTarget row = target(0, NULL, "todo");
    row.has_index = true;
    CHECK(l.at[i].parent == only(&l, row));
    bare__seen_print(&l, l.at[i].parent, true, buf, sizeof buf);
    CHECK(!strncmp(buf, "box ", 4));
    stop();
}

TEST(finds) {
    start(true);
    screen();
    BareSeenList l = bare__inspect(ctx, false);
    BareTarget del = target(BARE_ROLE_BUTTON, "Delete", NULL);
    int two[2] = { -1, -1 };
    CHECK(bare__find(&l, &del, two, 2) == 2);
    CHECK(two[0] >= 0 && two[0] < two[1]);
    int one[2] = { -1, -7 };
    CHECK(bare__find(&l, &del, one, 1) == 2 && one[0] == two[0] && one[1] == -7);   /* counts all, writes what fits */

    BareTarget row = target(0, NULL, "todo");
    row.has_index = true;
    row.index = 1;
    del.in = &row;
    CHECK(only(&l, del) == two[1]);

    CHECK(count(&l, target(BARE_ROLE_EDIT, "Name", "name")) == 1);
    CHECK(count(&l, target(BARE_ROLE_EDIT, "Name", "nome")) == 0);
    CHECK(count(&l, target(BARE_ROLE_EDIT, "name", NULL)) == 0);      /* the case counts */
    CHECK(count(&l, target(BARE_ROLE_EDIT, "Nam", NULL)) == 0);
    CHECK(count(&l, target(BARE_ROLE_SLIDER, "", NULL)) == 1);        /* as the tree prints it */
    CHECK(count(&l, target(0, NULL, "todo")) == 0);                   /* #todo isn't #todo[0] */

    BareTarget slider = target(BARE_ROLE_SLIDER, NULL, NULL), vol = target(0, NULL, "volume");
    slider.in = &vol;
    CHECK(count(&l, slider) == 1);

    CHECK(count(&l, target(BARE_ROLE_TEXT, "Kitchen", NULL)) == 0);   /* it's the list item's name */
    CHECK(count(&l, target(BARE_ROLE_LIST_ITEM, "Kitchen", NULL)) == 1);

    BareTarget box = target(0, NULL, NULL);
    box.any_box = true;
    CHECK(count(&l, box) == 3);                                       /* two rows and the card */
    stop();
}

/* A text in a control is listed when the app gave it an ID, but not as a text: it's part of the name. */
TEST(text_with_an_id_in_a_control) {
    start(true);
    begin();
    bare_row(.a11y = { .role = BARE_ROLE_BUTTON }) { bare_text("Save", .id = BARE_ID("label")); }
    end();
    BareSeenList l = bare__inspect(ctx, false);
    CHECK(l.count == 2 && l.at[1].parent == 0 && l.at[1].text);
    CHECK(strstr(line_of(&l, 1), "box #label \"Save\" ["));
    CHECK(count(&l, target(BARE_ROLE_TEXT, "Save", NULL)) == 0);
    stop();
}

/* A box that isn't listed doesn't come between an element and the `in` around it. */
TEST(in_reaches_through_boxes) {
    start(true);
    begin();
    bare_column(.id = BARE_ID("panel")) {
        bare_row(.id = BARE_ID("inner")) { bare_row() { bare_button("Go"); } }
    }
    end();
    BareSeenList l = bare__inspect(ctx, false);
    BareTarget go = target(BARE_ROLE_BUTTON, "Go", NULL), inner = target(0, NULL, "inner"), panel = target(0, NULL, "panel");
    go.in = &inner;
    inner.in = &panel;
    CHECK(count(&l, go) == 1);
    go.in = &panel;
    panel.in = &inner;                                                /* the wrong way around */
    inner.in = NULL;
    CHECK(count(&l, go) == 0);
    stop();
}

/* IDs are found by the hash the app made, with no table. */
TEST(finds_ids_without_names) {
    start(false);
    bare_ctx_a11y_listen(ctx, true);
    screen();
    BareSeenList l = bare__inspect(ctx, false);
    int i = only(&l, target(0, NULL, "card"));
    CHECK(i >= 0 && !l.at[i].id_name);
    CHECK(strstr(line_of(&l, i), "box \"Open the card\" clickable? ["));
    stop();
}

TEST(password_is_hidden) {
    start(true);
    for (int all = 0; all < 2; all++) {
        screen();
        BareSeenList l = bare__inspect(ctx, all);
        int i = only(&l, target(0, NULL, "secret"));
        CHECK(i >= 0 && l.at[i].password && !l.at[i].value);
        for (int k = 0; k < l.count; k++) {
            CHECK(!strstr(line_of(&l, k), "hunter2"));
            CHECK(!strstr(line_of(&l, k), "\xE2\x80\xA2"));   /* nor how many dots there are */
        }
        CHECK(!strstr(line_of(&l, i), "value"));
    }
    stop();
}

TEST(a11y_disabled_is_marked) {
    start(true);
    begin();
    bare_button("Old", .a11y = { .disabled = true });
    bare_column(.disabled = true) { bare_button("New"); }
    end();
    BareSeenList l = bare__inspect(ctx, false);
    int old = only(&l, target(BARE_ROLE_BUTTON, "Old", NULL)), now = only(&l, target(BARE_ROLE_BUTTON, "New", NULL));
    CHECK(old >= 0 && !l.at[old].disabled && l.at[old].only_a11y_disabled);
    CHECK(strstr(line_of(&l, old), "\"Old\" disabled? [") && strstr(line_of(&l, old), "   ! "));
    CHECK(now >= 0 && l.at[now].disabled && !l.at[now].only_a11y_disabled);
    CHECK(strstr(line_of(&l, now), "\"New\" disabled [") && !strstr(line_of(&l, now), "!"));
    stop();
}

TEST(visible_part_is_clipped) {
    start(true);
    begin();
    bare_column(.id = BARE_ID("view"), .width = 100, .height = 50, .clip = true) {
        bare_box(.id = BARE_ID("half"), .width = 80, .height = 40, .shrink = BARE_ZERO);
        bare_box(.id = BARE_ID("cut"), .width = 80, .height = 40, .shrink = BARE_ZERO);
        bare_box(.id = BARE_ID("out"), .width = 80, .height = 40, .shrink = BARE_ZERO);
    }
    bare_box(.id = BARE_ID("edge"), .position = BARE_ABSOLUTE, .x = 780, .y = 100, .width = 50, .height = 50);
    bare_box(.id = BARE_ID("ghost"), .position = BARE_ABSOLUTE, .x = 300, .y = 100, .width = 50, .height = 50,
             .opacity = BARE_ZERO);
    end();
    BareSeenList l = bare__inspect(ctx, false);
    const BareSeen *half = &l.at[only(&l, target(0, NULL, "half"))], *cut = &l.at[only(&l, target(0, NULL, "cut"))];
    const BareSeen *out = &l.at[only(&l, target(0, NULL, "out"))], *edge = &l.at[only(&l, target(0, NULL, "edge"))];
    const BareSeen *ghost = &l.at[only(&l, target(0, NULL, "ghost"))];
    CHECK(half->visible.w == 80 && half->visible.h == 40);
    CHECK(cut->rect.h == 40 && cut->visible.y == 40 && cut->visible.h == 10 && cut->visible.w == 80);
    CHECK(out->visible.w == 0 || out->visible.h == 0);
    CHECK(edge->rect.w == 50 && edge->visible.w == 20);              /* the window clips too */
    CHECK(ghost->rect.w == 50 && ghost->visible.w == 0 && ghost->visible.h == 0);
    stop();
}

TEST(hit_is_the_place_in_the_hit_list) {
    start(true);
    screen();
    BareSeenList l = bare__inspect(ctx, false);
    for (int i = 0; i < l.count; i++) CHECK(ctx->hits[l.at[i].hit].id == l.at[i].id);
    stop();
}

TEST(focus_is_on_one_element) {
    start(true);
    screen();
    bare_ctx_a11y_act(ctx, bare_id("name"), BARE_A11Y_SET_FOCUS, NULL);
    screen();
    BareSeenList l = bare__inspect(ctx, false);
    int n = 0;
    for (int i = 0; i < l.count; i++) n += l.at[i].focused;
    int i = only(&l, target(0, NULL, "name"));
    CHECK(n == 1 && i >= 0 && l.at[i].focused);
    CHECK(strstr(line_of(&l, i), "value \"Ada\" focused ["));
    stop();
}

TEST(all_has_every_element) {
    start(true);
    begin();
    bare_column(.id = BARE_ID("list"), .width = 100, .height = 50, .scroll = BARE_SCROLL_Y) {
        for (int i = 0; i < 9; i++) { bare_box(.width = 20, .height = 20, .shrink = BARE_ZERO); }
    }
    bare_column(.width = 100, .height = 50, .scroll = BARE_SCROLL_Y) { bare_box(.width = 20, .height = 20); }
    end();
    screen();                                                        /* the bars are there from the second frame on */
    begin();
    bare_column(.id = BARE_ID("list"), .width = 100, .height = 50, .scroll = BARE_SCROLL_Y) {
        for (int i = 0; i < 9; i++) { bare_box(.width = 20, .height = 20, .shrink = BARE_ZERO); }
    }
    bare_column(.width = 100, .height = 50, .scroll = BARE_SCROLL_Y) { bare_box(.width = 20, .height = 20); }
    end();
    BareSeenList l = bare__inspect(ctx, false);
    CHECK(l.count == 1);                       /* scrolling alone doesn't list a box, nor does Bare's scrollbar */
    l = bare__inspect(ctx, true);
    CHECK(l.count == ctx->elem_count);
    CHECK(l.at[1].file && strstr(l.at[1].file, "test_inspect") && l.at[1].line > 0);
    stop();
}

TEST(names_are_escaped) {
    start(true);
    begin();
    bare_button("Gr\xC3\xB6\xC3\x9F" "e \"L\"\\\n\tx\x1b\r\x7f");
    bare_button("bad\xE9.");                       /* Latin-1, not UTF-8 */
    bare_button("a\xE2\x80\xA8" "b\xC2\x85");      /* line breaks beyond ASCII */
    bare_box(.id = BARE_ID("my \"row\""), .width = 5, .height = 5);
    bare_box(.id = BARE_IDI("a b", 3), .width = 5, .height = 5);
    end();
    BareSeenList l = bare__inspect(ctx, false);
    CHECK(l.count == 5);
    CHECK(strstr(line_of(&l, 0), "button \"Gr\xC3\xB6\xC3\x9F" "e \\\"L\\\"\\\\\\n\\tx\\x1b\\x0d\\x7f\" ["));
    CHECK(strstr(line_of(&l, 1), "button \"bad\\xe9.\" ["));
    CHECK(strstr(line_of(&l, 2), "button \"a\\xe2\\x80\\xa8" "b\\xc2\\x85\" ["));
    CHECK(strstr(line_of(&l, 3), "box #\"my \\\"row\\\"\" ["));
    CHECK(strstr(line_of(&l, 4), "box #\"a b[3]\" ["));
    CHECK(count(&l, target(BARE_ROLE_BUTTON, "bad\xE9.", NULL)) == 1);
    stop();
}

TEST(long_values_are_cut) {
    static char longish[600];
    memset(longish, 'v', sizeof longish - 1);
    memcpy(longish + 254, "\xC3\xA9", 2);          /* the limit falls inside it */
    char fits[256];
    memset(fits, 'n', 255);
    fits[255] = 0;
    start(true);
    begin();
    bare_input(longish, sizeof longish, .id = BARE_ID("long"), .label = fits);
    end();
    BareSeenList l = bare__inspect(ctx, false);
    char want[700];
    snprintf(want, sizeof want, "edit \"%s\" #long value \"%.254s\"... [", fits, longish);
    CHECK(!strncmp(line_of(&l, 0), want, strlen(want)));
    CHECK(count(&l, target(BARE_ROLE_EDIT, fits, NULL)) == 1);       /* what is printed whole can be a target */
    stop();
}

/* Every size of buffer: ends in a NUL inside it, holds whole characters, and says when it's cut. */
TEST(print_never_overflows) {
    start(true);
    begin();
    bare_button("\xE6\x9D\xB1\xE4\xBA\xAC \"\xF0\x9F\x98\x80\"\n", .id = BARE_ID("t\xC3\xA9st"));
    end();
    BareSeenList l = bare__inspect(ctx, false);
    char whole[BARE_SEEN_LINE], buf[BARE_SEEN_LINE + 1];
    bare__seen_print(&l, 0, false, whole, sizeof whole);
    size_t n = strlen(whole);
    CHECK(strstr(whole, "#t\xC3\xA9st"));
    for (size_t size = 0; size <= n + 2; size++) {
        memset(buf, '~', sizeof buf);
        bare__seen_print(&l, 0, false, buf, size);
        CHECK(buf[size] == '~');
        if (!size) continue;
        size_t len = strlen(buf);
        CHECK(len < size);
        for (int i = 0; i < (int)len;) CHECK(bare__utf8_decode(buf, (int)len, &i) != 0xFFFD);
        if (size > n) CHECK(!strcmp(buf, whole));
        else if (size > 8) CHECK(!strcmp(buf + len - 3, "..."));
    }
    bare__seen_print(&l, 99, false, buf, sizeof buf);
    CHECK(!buf[0]);
    bare__seen_print(&l, -1, false, buf, sizeof buf);
    CHECK(!buf[0]);
    stop();
}

/* The list is the test's: frames go on, the app's own strings change, and it still says what it said. */
TEST(list_survives_frames) {
    start(true);
    char label[32] = "First", id[32] = "row-a";
    begin();
    bare_button(label, .id = bare_id(id), .a11y = { .label = label, .value = label });
    end();
    BareSeenList l = bare__inspect(ctx, false);
    memset(label, 'x', sizeof label - 1);
    memset(id, 'x', sizeof id - 1);
    for (int i = 0; i < 5; i++) screen();
    bare__name_ids(ctx, false);
    CHECK(l.count == 1 && !strcmp(l.at[0].name, "First") && !strcmp(l.at[0].value, "First"));
    CHECK(!strcmp(l.at[0].id_name, "#row-a"));
    stop();
}

TEST(nothing_to_see) {
    start(true);
    CHECK(bare__inspect(NULL, false).count == 0);
    CHECK(bare__inspect(ctx, true).count == 0);    /* before the first frame */
    begin();
    CHECK(bare__inspect(ctx, true).count == 0);    /* during one */
    end();
    stop();
    /* Names weren't kept in this frame: they may point at strings that are gone. The next one has them. */
    start(false);
    screen();
    CHECK(bare__inspect(ctx, false).count == 0);
    screen();
    CHECK(bare__inspect(ctx, false).count > 0);
    stop();
}

TEST(names_have_a_limit) {
    start(true);
    bare_ctx_set_log(ctx, quiet, NULL);
    char buf[200];
    size_t most = 0;
    for (int f = 0; f < 60; f++) {
        begin();
        bare_box(.id = BARE_ID("fixed"), .width = 5, .height = 5);
        for (int i = 0; i < 1000; i++) {
            snprintf(buf, sizeof buf, "clock %d", f * 1000 + i);
            bare_id(buf);
        }
        bare_box(.id = bare_id(buf), .width = 5, .height = 5);
        end();
        BareSeenList l = bare__inspect(ctx, false);
        CHECK(l.count == 2 && l.at[0].id_name && !strcmp(l.at[0].id_name, "#fixed"));   /* used every frame: never forgotten */
        CHECK(l.at[1].id_name && !strcmp(l.at[1].id_name + 1, buf));
        if (f == 30) most = heap_now;
    }
    CHECK(heap_now <= most + most / 4);
    memset(buf, 'a', sizeof buf - 1);              /* longer than a target can be: found, not printed */
    buf[sizeof buf - 1] = 0;
    begin();
    bare_box(.id = bare_id(buf), .width = 5, .height = 5);
    end();
    BareSeenList l = bare__inspect(ctx, false);
    CHECK(l.count == 1 && !l.at[0].id_name);
    stop();
}

TEST(free_when_off) {
    start(false);
    size_t calls = heap_calls;
    for (int i = 0; i < 1000; i++) bare_id_index("row", (uint32_t)i);
    CHECK(heap_calls == calls);
    bare__name_ids(ctx, true);
    bare_id("seen");
    CHECK(heap_calls > calls);
    bare__name_ids(ctx, false);
    calls = heap_calls;
    bare_id("not seen");
    CHECK(heap_calls == calls);
    bare_ctx_make_current(NULL);
    CHECK(bare_id("early") == bare_id("early"));   /* before any window */
    bare_ctx_make_current(ctx);
    bare__name_ids(ctx, true);                     /* left on: the context frees it */
    screen();
    bare__inspect(ctx, true);
    stop();
    CHECK(heap_now == 0);
}

/* A screen reader reads the same tree and gets the same events when a test looks in between. */
TEST(screen_readers_notice_nothing) {
    start(true);
    screen();
    const BareA11yTree *t = bare_ctx_a11y_update(ctx);
    CHECK(!t);                                     /* it listens from now on */
    screen();
    t = bare_ctx_a11y_update(ctx);
    CHECK(t && t->event_count > 0);
    int nodes = t->count;
    bare_ctx_a11y_act(ctx, bare_id("name"), BARE_A11Y_SET_FOCUS, NULL);
    screen();
    bare_announce("Saved", false);
    bare__inspect(ctx, false);
    bare__inspect(ctx, true);
    CHECK(t->count == nodes && !strcmp(bare_a11y_str(t, t->nodes[0].name), "Milk"));   /* still whole */
    t = bare_ctx_a11y_update(ctx);
    bool focus = false;
    for (int i = 0; i < t->event_count; i++) focus |= t->events[i].kind == BARE_A11Y_FOCUS && t->events[i].id == bare_id("name");
    CHECK(focus && t->announce && !strcmp(t->announce, "Saved"));
    stop();
}

TEST(roles_have_names) {
    CHECK(!strcmp(bare__role_name(BARE_ROLE_NONE), "box"));
    CHECK(!strcmp(bare__role_name(BARE_ROLE_LIST_ITEM), "list-item"));
    CHECK(!strcmp(bare__role_name(BARE_ROLE_CELL), "cell"));
    for (int r = 1; r < BARE_ROLE_COUNT; r++) CHECK((int)bare__role_from(bare__role_name((BareRole)r)) == r);
    CHECK(!bare__role_from("box") && !bare__role_from("Button") && !bare__role_from("") && !bare__role_from(NULL));
}

int main(void) {
    RUN(prints_like_the_spec);
    RUN(prints_states_and_numbers);
    RUN(indents_by_nesting);
    RUN(finds);
    RUN(text_with_an_id_in_a_control);
    RUN(in_reaches_through_boxes);
    RUN(finds_ids_without_names);
    RUN(password_is_hidden);
    RUN(a11y_disabled_is_marked);
    RUN(visible_part_is_clipped);
    RUN(hit_is_the_place_in_the_hit_list);
    RUN(focus_is_on_one_element);
    RUN(all_has_every_element);
    RUN(names_are_escaped);
    RUN(long_values_are_cut);
    RUN(print_never_overflows);
    RUN(list_survives_frames);
    RUN(nothing_to_see);
    RUN(names_have_a_limit);
    RUN(free_when_off);
    RUN(screen_readers_notice_nothing);
    RUN(roles_have_names);
    return test_report();
}
