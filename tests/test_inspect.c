/* What a test sees (core/inspect.c, test/target.c), headless: the list of elements of a frame, how one is printed, and
 * finding one by role, name and ID. */
#include "bare_test.h"
#include "bare.h"
#include "internal.h"
#include "inspect.h"
#include "test/run.h"
#include "test/script.h"
#include "test/sight.h"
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

void bare__test_line(const char *fmt, ...) { (void)fmt; }   /* sight.c's advice goes to a report (run.c), which these tests don't have */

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
static double clock_now;                             /* moves only where a test needs animations to end */
static void begin(void) { bare_ctx_begin(ctx, 800, 600, 1.0f, clock_now); }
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
               "slider \"\" #volume 40 (0..100) [382,217 240x24]   ! no name: give it .label"));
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
    CHECK(says(&l, 6, "button \"\" [0,120 100x20]   ! no name: give it .label"));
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
    bare_box(.id = bare_id(""), .width = 5, .height = 5);
    end();
    BareSeenList l = bare__inspect(ctx, false);
    CHECK(l.count == 6);
    CHECK(!strncmp(line_of(&l, 5), "box [", 5));   /* no target can mean an empty ID */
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

/* ---- in step with the app: when no frame is due, the list says what the app's variables say ---- */

static bool again;

static void event(BareEvent e) { bare_ctx_event(ctx, &e); }
static void type(const char *s) {
    BareEvent e = { .kind = BARE_EVENT_TEXT };
    e.as.text.utf8 = s;
    e.as.text.len = (int)strlen(s);
    event(e);
}
static void key(BareKey k) {
    BareEvent e = { .kind = BARE_EVENT_KEY };
    e.as.key.key = k;
    e.as.key.down = true;
    event(e);
    e.as.key.down = false;
    event(e);
}
static void move(float x, float y) {
    BareEvent e = { .kind = BARE_EVENT_MOUSE_MOVE };
    e.as.mouse.x = x;
    e.as.mouse.y = y;
    event(e);
}
static void button(bool down, float x, float y) {
    BareEvent e = { .kind = BARE_EVENT_MOUSE_BUTTON };
    e.as.button.button = BARE_MOUSE_LEFT;
    e.as.button.down = down;
    e.as.button.x = x;
    e.as.button.y = y;
    event(e);
}

/* What comes first is made from what the later elements change. */
static struct { char text[32], pass[32]; bool on; float level; int picked, submits; bool clear; BareId next; } form;

static void form_frame(void) {
    clock_now += 0.1;
    begin();
    bare_button("Save", .id = BARE_ID("save"), .disabled = !form.text[0], .width = 100, .height = 20);
    bare_textf("level %.0f, picked %d, %s", (double)form.level, form.picked, form.on ? "on" : "off");
    BareState s = bare_input(form.text, sizeof form.text, .id = BARE_ID("text"), .label = "Text", .width = 200);
    if (s.submitted) {
        form.submits++;
        if (form.clear) form.text[0] = 0;
        if (form.next) bare_focus(form.next);
    }
    bare_input(form.pass, sizeof form.pass, .id = BARE_ID("pass"), .label = "Pass", .password = true,
               .width = 200);
    bare_checkbox("On", &form.on, .id = BARE_ID("on"), .position = BARE_ABSOLUTE, .y = 200, .width = 100, .height = 20);
    bare_slider(&form.level, 0, 100, .id = BARE_ID("level"), .position = BARE_ABSOLUTE, .y = 250, .width = 118, .height = 24);
    bare_column(.position = BARE_ABSOLUTE, .y = 300, .width = 100) {
        for (int i = 0; i < 2; i++)
            if (bare_list_item(i ? "One" : "Zero", form.picked == i, .id = BARE_IDI("item", i), .height = 30).clicked)
                form.picked = i;
    }
    bare_ctx_end(ctx, &again);
}
/* Until no frame is due. */
static int settle(void) {
    int n = 0;
    do { form_frame(); n++; } while (again && n < 200);
    return n;
}
static void form_start(void) {
    memset(&form, 0, sizeof form);
    start(true);
    settle();
}
static const BareSeen *seen(const char *id) {
    static BareSeenList l;
    l = bare__inspect(ctx, false);
    int i = only(&l, target(0, NULL, id));
    return i >= 0 ? &l.at[i] : NULL;
}
static bool label_is(const char *want) {
    BareSeenList l = bare__inspect(ctx, false);
    return count(&l, target(BARE_ROLE_TEXT, want, NULL)) == 1;
}

TEST(typed_text_is_seen_at_once) {
    form_start();
    bare_ctx_a11y_act(ctx, bare_id("text"), BARE_A11Y_SET_FOCUS, NULL);
    settle();
    CHECK(!strcmp(seen("text")->value, ""));
    type("abc");
    form_frame();
    CHECK(!strcmp(form.text, "abc") && !strcmp(seen("text")->value, "abc"));
    CHECK(ctx->elems[seen("text")->hit].box.a11y.value[0] == 0);   /* a screen reader gets it with the next frame, as before */
    key(BARE_KEY_BACKSPACE);
    form_frame();
    CHECK(!strcmp(seen("text")->value, "ab"));
    bare_ctx_a11y_act(ctx, bare_id("text"), BARE_A11Y_SET_TEXT, "said");
    form_frame();
    CHECK(!strcmp(form.text, "said") && !strcmp(seen("text")->value, "said"));
    bare_ctx_a11y_act(ctx, bare_id("pass"), BARE_A11Y_SET_FOCUS, NULL);
    settle();
    type("hunter2");
    form_frame();
    CHECK(!strcmp(form.pass, "hunter2") && !seen("pass")->value);
    stop();
}

/* Typing brings one more frame, as a click does: elements before the field were declared with the old text. */
TEST(typing_reaches_what_came_before) {
    form_start();
    bare_ctx_a11y_act(ctx, bare_id("text"), BARE_A11Y_SET_FOCUS, NULL);
    settle();
    CHECK(seen("save")->disabled);
    type("abc");
    form_frame();
    CHECK(again);
    settle();
    CHECK(!seen("save")->disabled);
    form.clear = true;                       /* the app empties the field after bare_input returned */
    key(BARE_KEY_ENTER);
    settle();
    CHECK(form.submits == 1 && !strcmp(seen("text")->value, "") && seen("save")->disabled);
    stop();
}

TEST(slider_is_seen_at_once) {
    form_start();
    move(59, 262);
    settle();
    button(true, 59, 262);
    form_frame();
    CHECK_NEAR(form.level, 50, 0.01);
    CHECK_NEAR(seen("level")->now, form.level, 0);
    settle();
    CHECK(label_is("level 50, picked 0, off"));
    move(84, 262);                           /* held */
    form_frame();
    CHECK_NEAR(form.level, 75, 0.01);
    CHECK_NEAR(seen("level")->now, form.level, 0);
    settle();
    CHECK(label_is("level 75, picked 0, off"));
    CHECK(settle() == 1);                    /* held still: no more frames */
    button(false, 84, 262);
    settle();
    key(BARE_KEY_HOME);
    form_frame();
    CHECK(form.level == 0 && seen("level")->now == 0);
    settle();
    form.level = 400;                        /* the app's mistake: the slider puts it in range */
    form_frame();
    CHECK(form.level == 100 && seen("level")->now == 100);
    stop();
}

TEST(checkbox_and_item_are_in_step) {
    form_start();
    move(10, 210);
    settle();
    button(true, 10, 210);
    settle();
    CHECK(!seen("on")->checked);
    button(false, 10, 210);
    form_frame();
    CHECK(form.on && seen("on")->checked);
    settle();
    CHECK(label_is("level 0, picked 0, on"));
    key(BARE_KEY_SPACE);
    form_frame();
    CHECK(!form.on && !seen("on")->checked);
    settle();
    bare_ctx_a11y_act(ctx, bare_id("on"), BARE_A11Y_CLICK, NULL);
    form_frame();
    CHECK(form.on && seen("on")->checked);
    move(10, 345);
    settle();
    button(true, 10, 345);
    button(false, 10, 345);
    settle();
    BareSeenList l = bare__inspect(ctx, false);
    CHECK(form.picked == 1 && l.at[only(&l, target(BARE_ROLE_LIST_ITEM, "One", NULL))].selected);
    CHECK(!l.at[only(&l, target(BARE_ROLE_LIST_ITEM, "Zero", NULL))].selected);
    stop();
}

/* A focus that moves while the frame is being declared is drawn in the next one, so there must be one. */
TEST(focus_is_in_step) {
    form_start();
    bare_ctx_a11y_act(ctx, bare_id("text"), BARE_A11Y_SET_FOCUS, NULL);
    settle();
    CHECK(seen("text")->focused);
    key(BARE_KEY_ESCAPE);
    form_frame();
    CHECK(!seen("text")->focused && again);
    settle();
    CHECK(!seen("text")->focused);
    bare_ctx_a11y_act(ctx, bare_id("text"), BARE_A11Y_SET_FOCUS, NULL);
    settle();
    form.next = bare_id("on");
    key(BARE_KEY_ENTER);
    settle();
    CHECK(seen("on")->focused && !seen("text")->focused);
    stop();
}

static BareDoc *doc;
static bool parts;

static void editor_frame(void) {
    begin();
    bare_editor(doc, .id = BARE_ID("code"), .label = "Code", .minimap = parts, .overview = parts);
    bare_ctx_end(ctx, &again);
}

TEST(an_editor_is_one_element) {
    start(true);
    doc = bare_doc_create();
    bare_doc_set_text(doc, "one\ntwo", -1);
    parts = true;
    for (int i = 0; i < 3; i++) editor_frame();
    BareSeenList l = bare__inspect(ctx, false);
    CHECK(l.count == 1);
    int i = only(&l, target(BARE_ROLE_EDIT, "Code", "code"));
    CHECK(i == 0 && only(&l, target(0, NULL, "code")) == 0);
    CHECK(strstr(line_of(&l, 0), "edit \"Code\" #code value \"one\\ntwo\" ["));   /* all of it, where a screen reader has a line */
    CHECK(!strstr(line_of(&l, 0), "clickable?") && ctx->hits[l.at[0].hit].id == l.at[0].id);

    bare_ctx_a11y_act(ctx, l.at[0].id, BARE_A11Y_SET_FOCUS, NULL);
    editor_frame();
    editor_frame();
    type("X");
    editor_frame();                          /* the value is the text as it is now */
    l = bare__inspect(ctx, false);
    CHECK(l.at[0].focused && !strcmp(l.at[0].value, "Xone\ntwo"));
    bare_doc_set_text(doc, "", -1);
    CHECK(!strcmp(bare__inspect(ctx, false).at[0].value, "Xone\ntwo"));   /* what the last frame showed */
    bare_doc_set_text(doc, "Xone\ntwo", -1);

    bare_editor_open(doc, BARE_EDITOR_BAR_FIND);
    for (int k = 0; k < 3; k++) editor_frame();
    l = bare__inspect(ctx, false);
    BareTarget next = target(BARE_ROLE_BUTTON, "Next", NULL), code = target(0, NULL, "code");
    next.in = &code;
    CHECK(count(&l, next) == 1);             /* the bar's controls are the user's, its boxes aren't */
    for (int k = 0; k < l.count; k++) CHECK(l.at[k].role && l.at[k].parent < k);
    stop();
    bare_doc_free(doc);
}

TEST(brackets_in_a_name) {
    static const struct { bool literal, indexed; } both[] = { { true, false }, { false, true }, { true, true } };
    for (int k = 0; k < 3; k++) {
        start(true);
        begin();
        if (both[k].literal) { bare_row(.id = bare_id("row[3]")) { bare_button("Go", .id = bare_id("go")); } }
        if (both[k].indexed) { bare_row(.id = bare_id_index("row", 3)) { bare_button("Go", .id = bare_id("go2")); } }
        end();
        BareSeenList l = bare__inspect(ctx, false);
        BareTarget row = target(0, NULL, "row"), go = target(BARE_ROLE_BUTTON, "Go", NULL);
        row.has_index = true;
        row.index = 3;
        go.in = &row;
        CHECK(count(&l, row) == both[k].literal + both[k].indexed);
        CHECK(count(&l, go) == both[k].literal + both[k].indexed);
        CHECK(!strncmp(line_of(&l, 0), "box #row[3] [", 13));
        row.index = 4;
        CHECK(count(&l, row) == 0);
        CHECK(count(&l, target(0, NULL, "row")) == 0);
        stop();
    }
}

/* Two elements with one ID are a mistake the test should be able to show. */
TEST(a_duplicate_id_is_printed) {
    start(true);
    bare_ctx_set_log(ctx, quiet, NULL);
    begin();
    bare_button("A", .id = BARE_ID("same"));
    bare_button("B", .id = BARE_ID("same"));
    end();
    BareSeenList l = bare__inspect(ctx, false);
    CHECK(strstr(line_of(&l, 0), "button \"A\" #same [") && strstr(line_of(&l, 1), "button \"B\" #same ["));
    CHECK(count(&l, target(0, NULL, "same")) == 2 && only(&l, target(0, "B", "same")) == 1);
    stop();
}

/* Switched off in the middle of a frame: some labels are the app's own strings, and may be gone. */
TEST(switching_off_in_a_frame) {
    for (int listen = 0; listen < 2; listen++) {
        start(!listen);
        if (listen) bare_ctx_a11y_listen(ctx, true);
        begin();
        bare_button("A", .a11y = { .label = "a" });
        if (listen) bare_ctx_a11y_listen(ctx, false);
        else bare__name_ids(ctx, false);
        bare_button("B", .a11y = { .label = "b" });
        if (listen) bare_ctx_a11y_listen(ctx, true);
        else bare__name_ids(ctx, true);
        end();
        CHECK(bare__inspect(ctx, false).count == 0);
        screen();
        CHECK(bare__inspect(ctx, false).count > 0);
        stop();
    }
}

/* The advice has to compile, and to work: bare_input, bare_editor and every box have .label. */
TEST(the_missing_name_advice_fits) {
    start(true);
    static char buf[8];
    doc = bare_doc_create();
    begin();
    bare_input(buf, sizeof buf, .id = BARE_ID("field"), .width = 100);
    bare_input(buf, sizeof buf, .id = BARE_ID("off"), .width = 100, .disabled = true);
    bare_editor(doc, .id = BARE_ID("code"), .width = 100, .height = 100);
    bare_box(.id = BARE_ID("own"), .width = 100, .height = 20, .a11y = { .role = BARE_ROLE_EDIT });
    end();
    BareSeenList l = bare__inspect(ctx, false);
    static const char *const ids[] = { "field", "off", "code", "own" };
    for (int i = 0; i < 4; i++) {
        const char *line = line_of(&l, only(&l, target(BARE_ROLE_EDIT, "", ids[i])));
        CHECK(strstr(line, "   ! no name: give it .label"));
    }
    int v = 40;
    begin();
    bare_input(buf, sizeof buf, .id = BARE_ID("field"), .width = 100, .label = "N");
    bare_editor(doc, .id = BARE_ID("code"), .width = 100, .height = 100, .label = "N");
    bare_box(.id = BARE_ID("own"), .width = 100, .height = 20, .a11y = { .role = BARE_ROLE_EDIT }, .label = "N");
    bare_slider(&v, 0, 100, .id = BARE_ID("v"), .label = "N");
    end();
    l = bare__inspect(ctx, false);
    CHECK(l.count == 4);
    for (int i = 0; i < l.count; i++) CHECK(!strcmp(l.at[i].name, "N") && !strstr(line_of(&l, i), "no name"));
    stop();
    bare_doc_free(doc);
}

/* Two rows with the same button, and one more that nothing tells from the next. */
TEST(a_line_that_means_several_says_what_to_write) {
    char hint[BARE_SEEN_LINE];
    start(true);
    begin();
    for (int i = 0; i < 2; i++) bare_row(.id = BARE_IDI("row", i)) { bare_button("Delete"); }
    for (int i = 0; i < 2; i++) bare_row(.gap = 1) { bare_text("Same", .size = 14); }
    bare_button("Save");
    end();
    BareSeenList l = bare__inspect(ctx, false);
    CHECK(l.count == 7);
    bare__seen_hint(&l, 1, hint, sizeof hint);
    CHECK(!strcmp(hint, "   ! one of 2: write button \"Delete\" in box #row[0]"));
    bare__seen_hint(&l, 4, hint, sizeof hint);
    CHECK(!strcmp(hint, "   ! one of 2: give it an .id"));
    bare__seen_hint(&l, 6, hint, sizeof hint);
    CHECK(!hint[0]);
    bare__seen_hint(&l, 0, hint, sizeof hint);
    CHECK(!hint[0]);

    /* the same with the boxes that no target can mean */
    l = bare__inspect(ctx, true);
    int plain = 0;
    for (int i = 0; i < l.count; i++) {
        plain += !bare__seen_listed(&l.at[i]);
        bare__seen_hint(&l, i, hint, sizeof hint);
        if (l.at[i].role == BARE_ROLE_BUTTON && !strcmp(l.at[i].name, "Delete")) CHECK(strstr(hint, " in box #row["));
    }
    CHECK(plain > 0);
    stop();
}

TEST(near_is_the_name_then_the_role) {
    int at[BARE_NEAR];
    start(true);
    begin();
    bare_button("Load");
    bare_button("Cancel");
    bare_button("Sava");
    bare_text("Save", .size = 14);
    bare_box(.id = BARE_ID("saved"), .width = 5, .height = 5);
    bare_list_item("Other", false, .id = BARE_ID("thing"));
    bare_button("Unseen", .opacity = BARE_ZERO);
    end();
    BareSeenList l = bare__inspect(ctx, false);
    BareTarget t = target(BARE_ROLE_BUTTON, "Save", NULL);
    CHECK(bare__near(&l, &t, -1, at, BARE_NEAR) == 3 && at[0] == 3 && at[1] == 2 && at[2] == 0);
    CHECK(bare__near(&l, &t, 3, at, BARE_NEAR) == 3 && at[0] == 2);
    t = target(0, NULL, "save");
    CHECK(bare__near(&l, &t, -1, at, BARE_NEAR) == 2 && at[0] == 4);
    t = target(BARE_ROLE_BUTTON, "Save", "thing");   /* its very ID comes before all names */
    CHECK(bare__near(&l, &t, -1, at, BARE_NEAR) == 3 && at[0] == 5 && at[1] == 3);
    t = target(BARE_ROLE_LINK, "Nothing like it", NULL);
    CHECK(bare__near(&l, &t, -1, at, BARE_NEAR) == 0);
    stop();
}

static char told[128], logged[128];
static void tell(void *user, const char *message) { snprintf(user, sizeof told, "%s", message); }

TEST(a_mistake_is_logged_and_told) {
    start(true);
    bare_ctx_set_log(ctx, tell, logged);
    bare__mistake(ctx, "mistake %d", 1);
    CHECK(!strcmp(logged, "mistake 1") && !told[0]);
    ctx->mistake = tell;
    ctx->mistake_user = told;
    bare__log(ctx, "only a note");
    CHECK(!strcmp(logged, "only a note") && !told[0]);
    BareContext *other = bare_ctx_create_shared(ctx);   /* another window */
    bare__mistake(other, "mistake 2");
    CHECK(!strcmp(logged, "mistake 2") && !strcmp(told, "mistake 2"));
    bare_ctx_destroy(other);
    stop();
}

/* ---- what is printed can be written in a test ---- */

static uint32_t dice_seed = 7;
static uint32_t dice(uint32_t n) { dice_seed = dice_seed * 1664525u + 1013904223u; return (dice_seed >> 8) % n; }

static void random_text(char *out, int most) {
    static const char *const bits[] = { "a", "Z", "7", " ", "\"", "\\", "\n", "\t", "\r", "\x1b", "#", ";", "'", "[", "]", "[3]", "[0]", "[03]",
        "[4294967295]", "[4294967296]", "...", "!", "\xC3\xA9", "\xE6\x9D\xB1", "\xF0\x9F\x98\x80", "\xE9", "\xFF", "\xC2\x85", "\xC2\xA0",
        "\xE2\x80\xA8", "\xE2\x80\x9C", "\xEF\xBF\xBD", "\xEF\xBB\xBF", "/", ":", ".", "-", "_", "in", " is ", "\\x41", "\\n", "\x7f", "," };
    int n = 0;
    for (int k = (int)dice(dice(8) ? 6 : 200); k >= 0; k--) {
        const char *b = bits[dice(sizeof bits / sizeof bits[0])];
        if (n + (int)strlen(b) > most) break;
        n += snprintf(out + n, (size_t)(most + 1 - n), "%s", b);
    }
    out[n] = 0;
}

TEST(what_is_printed_can_be_read) {
    start(true);
    bare_ctx_set_log(ctx, quiet, NULL);
    for (int round = 0; round < 3000; round++) {
        enum { N = 6 };
        static char names[N][BARE_SEEN_TEXT + 1], ids[N][BARE__ID_BYTES];
        static const BareRole roles[] = { 0, BARE_ROLE_BUTTON, BARE_ROLE_TEXT, BARE_ROLE_LIST, BARE_ROLE_LIST_ITEM, BARE_ROLE_SLIDER };
        begin();
        for (int i = 0; i < N; i++) {
            random_text(names[i], BARE_SEEN_TEXT);
            random_text(ids[i], BARE__ID_BYTES - 1);
            if (round == 0) ids[i][0] = 0;              /* BARE_IDI("", 2), BARE_ID("") */
            BareId id = dice(2) ? bare_id_index(ids[i], dice(2) ? dice(5) : UINT32_MAX - dice(2)) : bare_id(ids[i]);
            BareRole role = roles[dice(sizeof roles / sizeof roles[0])];
            if (role) { bare_box(.id = id, .width = 9, .height = 9, .a11y = { .role = role, .label = names[i] }); }
            else { bare_row(.id = id, .width = 9, .height = 9, .focusable = dice(2)) { bare_text(names[i], .size = 9); } }
        }
        end();
        BareSeenList l = bare__inspect(ctx, false);
        CHECK(l.count >= N);
        for (int i = 0; i < l.count; i++) {
            char line[BARE_SEEN_LINE + 16];
            snprintf(line, sizeof line, "click %s", line_of(&l, i));
            const BareSeen *e = &l.at[i];
            char *tail = strrchr(line, '[');            /* the rectangle: what follows it has no '[' */
            CHECK(tail);
            *tail = 0;
            char *hint = strstr(line, " clickable? ");  /* and what isn't a role, name or ID */
            if (hint) hint[0] = 0;
            if (e->role == BARE_ROLE_SLIDER) { tail = strstr(line, " 0 (0..0) "); CHECK(tail); tail[0] = 0; }
            BareScript s;
            if (!bare__script_parse(line, strlen(line), false, &s)) { printf("       %s\n       %s\n", line, s.error); CHECK(!"can be read"); }
            CHECK(s.count == 1);
            const BareTarget *t = &s.at[0].target;
            CHECK(t->role == e->role && t->any_box == !e->role);
            CHECK(!t->has_name || !strcmp(t->name, e->name ? e->name : ""));
            CHECK(t->has_name || !e->name || !e->name[0]);
            CHECK((t->id[0] || t->has_index) == (e->id_name && e->id_name[1]));
            int found[64], n = bare__find(&l, t, found, 64);
            bool it = false;
            for (int k = 0; k < n && k < 64; k++) it |= found[k] == i;
            CHECK(it);
            for (int k = 0; k < n && k < 64; k++)       /* others only if they're printed the same */
                CHECK(!e->id_name || !e->id_name[1] || (l.at[found[k]].id_name && !strcmp(l.at[found[k]].id_name, e->id_name)));
            bare__script_free(&s);
        }
    }
    stop();
}

TEST(roles_have_names) {
    CHECK(!strcmp(bare__role_name(BARE_ROLE_NONE), "box"));
    CHECK(!strcmp(bare__role_name(BARE_ROLE_LIST_ITEM), "list-item"));
    CHECK(!strcmp(bare__role_name(BARE_ROLE_CELL), "cell"));
    for (int r = 1; r < BARE_ROLE_COUNT; r++) CHECK((int)bare__role_from(bare__role_name((BareRole)r)) == r);
    CHECK(!bare__role_from("box") && !bare__role_from("Button") && !bare__role_from("") && !bare__role_from(NULL));
}

/* ---- mistakes in the layout: `bare tree --all` ---- */

/* The line of the tree is want. An exact line: a mark that is there by mistake fails too. */
static bool tree_says(const char *want) {
    static char line[BARE_TREE_LINE];
    BareSeenList l = bare__inspect(ctx, true);
    for (int i = 0; i < l.count; i++) {
        bare__tree_line(ctx, &l, i, true, line, sizeof line);
        if (!strcmp(line, want)) return true;
    }
    printf("       want %s\n", want);
    for (int i = 0; i < l.count; i++) {
        bare__tree_line(ctx, &l, i, true, line, sizeof line);
        printf("       got  %s\n", line);
    }
    return false;
}
/* No line has a mark, except the one that is given. */
static bool tree_is_clean(const char *but) {
    static char line[BARE_TREE_LINE];
    BareSeenList l = bare__inspect(ctx, true);
    bool clean = l.count > 0;
    for (int i = 0; i < l.count; i++) {
        bare__tree_line(ctx, &l, i, true, line, sizeof line);
        if (strstr(line, "   ! ") && !strstr(line, but)) { printf("       marked %s\n", line); clean = false; }
    }
    return clean;
}
static void box_at(int line, BareBox b) { bare_box_(&b, "src/app.c", line); }

TEST(all_says_what_is_clipped) {
    start(true);
    begin();
    bare_row(.width = 200, .height = 100, .clip = true) {
        bare_row(.width = 200, .height = 200, .position = BARE_ABSOLUTE) {
            box_at(12, (BareBox){ .width = 40, .height = 200 });
            bare_box(.id = BARE_ID("whole"), .width = 40, .height = 100);
        }
        bare_row(.id = BARE_ID("side"), .width = 100, .height = 40, .position = BARE_ABSOLUTE, .x = 175) { bare_box(.width = 5, .height = 5); }
        bare_box(.id = BARE_ID("edge"), .width = 100, .height = 40, .position = BARE_ABSOLUTE, .x = 100.6f, .focusable = true);   /* rounding */
        bare_box(.id = BARE_ID("away"), .width = 100, .height = 40, .position = BARE_ABSOLUTE, .x = 300);
    }
    bare_button("Save", .width = 100, .height = 40, .position = BARE_ABSOLUTE, .x = 710, .y = 300);
    end();
    CHECK(tree_says("      (box) [0,0 40x200]   from app.c:12   ! clipped 50%"));
    CHECK(tree_says("      box #whole [40,0 40x100]"));
    CHECK(tree_says("    box #side [175,0 100x40]   ! clipped 75%"));
    CHECK(tree_says("    box #edge clickable? [101,0 100x40]   ! no role"));
    CHECK(tree_says("    box #away [300,0 100x40]   ! out of sight"));
    CHECK(tree_says("  button \"Save\" [710,300 100x40]   ! clipped 10%"));
    BareSeenList l = bare__inspect(ctx, false);   /* it costs time, and says nothing in the plain tree */
    static char line[BARE_TREE_LINE];
    for (int i = 0; i < l.count; i++) {
        bare__tree_line(ctx, &l, i, false, line, sizeof line);
        CHECK(!strstr(line, "clipped"));
    }
    stop();
}

TEST(all_says_what_is_covered) {
    start(true);
    begin();
    box_at(5, (BareBox){ .width = 100, .height = 40 });
    bare_button("Under", .width = 100, .height = 40);
    bare_box(.id = BARE_ID("dialog"), .width = 300, .height = 80, .position = BARE_ABSOLUTE, .color = BARE_RGB(9, 9, 9));
    bare_column(.id = BARE_ID("bar"), .y = 200, .width = 100, .height = 10, .position = BARE_ABSOLUTE) {   /* the layers of one thing */
        box_at(7, (BareBox){ .width = 100, .height = 10, .position = BARE_ABSOLUTE, .color = BARE_RGB(9, 9, 9) });
        box_at(8, (BareBox){ .width = 100, .height = 10, .position = BARE_ABSOLUTE, .color = BARE_RGB(90, 9, 9) });
    }
    end();
    CHECK(tree_says("  (box) [0,0 100x40]   from app.c:5   ! covered by box #dialog [0,0 300x80]"));
    CHECK(tree_says("  button \"Under\" [0,40 100x40]   ! covered by box #dialog [0,0 300x80]"));
    CHECK(tree_says("    (box) [0,200 100x10]   from app.c:7"));
    stop();
}

/* Is there a line that starts like this, and does it end in the mark (NULL: it has none)? */
static bool marked(const char *start_of, const char *mark) {
    static char line[BARE_TREE_LINE];
    BareSeenList l = bare__inspect(ctx, true);
    for (int i = 0; i < l.count; i++) {
        bare__tree_line(ctx, &l, i, true, line, sizeof line);
        const char *at = line + strspn(line, " "), *first = strstr(at, "   ! ");
        if (strncmp(at, start_of, strlen(start_of))) continue;
        if (mark ? first && !strcmp(first + 5, mark) : !first) return true;
        printf("       got  %s\n", line);
        return false;
    }
    printf("       no line starts with %s\n", start_of);
    return false;
}

TEST(all_says_what_text_is_cut) {
    start(true);
    begin();
    bare_column(.width = 60) {
        bare_text("An ellipsis for this one", .nowrap = true, .ellipsis = true);
        bare_text("Two lines are all it gets, however long it is", .max_lines = 2);
        bare_text("Fits", .nowrap = true, .ellipsis = true, .max_lines = 1);
        bare_text("Ends\n", .max_lines = 1);   /* nothing that a user could read is missing */
        bare_text("This wraps into several lines", .size = 16);
    }
    bare_row(.width = 60, .height = 30, .clip = true) { bare_text("Wider than what clips it", .nowrap = true); }
    bare_row(.width = 60, .height = 30, .clip = true) { bare_text("Slides", .nowrap = true, .position = BARE_ABSOLUTE, .x = 35); }
    bare_row(.width = 60, .height = 30, .scroll = BARE_SCROLL_X) { bare_text("Longer, but it scrolls", .nowrap = true); }
    bare_row(.width = 60, .height = 28, .clip = true) { bare_text("Room", .line_height = 2); }   /* only blank is cut off */
    end();
    CHECK(marked("text \"An ellipsis", "cut"));
    CHECK(marked("text \"Two lines", "cut"));
    CHECK(marked("text \"Fits", NULL));
    CHECK(marked("text \"Ends", NULL));
    CHECK(marked("text \"This wraps", NULL));
    CHECK(marked("text \"Wider", "cut"));
    CHECK(marked("text \"Slides", "clipped 45%"));
    CHECK(marked("text \"Longer", NULL));
    CHECK(marked("text \"Room", NULL));
    stop();
}

TEST(all_says_what_overflows) {
    start(true);
    begin();
    bare_open_(&(BareBox){ .dir = BARE_ROW, .width = 200, .height = 40 }, "src/app.c", 30);
    bare_box(.width = 120, .height = 40);
    bare_box(.width = 120, .height = 40);
    bare_close_();
    bare_column(.id = BARE_ID("text"), .width = 30, .height = 40) { bare_text("Unbreakable", .size = 16); }
    bare_column(.id = BARE_ID("tall"), .width = 100, .height = 50) { bare_box(.width = 40, .height = 75); }
    bare_column(.id = BARE_ID("near"), .width = 100, .height = 50) { bare_box(.width = 40, .height = 50.7f); }
    end();
    CHECK(tree_says("  (box) [0,0 200x40]   from app.c:30   ! overflows by 40 px"));
    CHECK(tree_says("  box #tall [0,80 100x50]   ! overflows by 25 px"));
    CHECK(tree_says("  box #near [0,130 100x50]"));
    BareSeenList l = bare__inspect(ctx, true);
    CHECK(l.at[only(&l, target(0, NULL, "text"))].overflow > 20);
    stop();
}

TEST(all_sees_the_text_of_a_field) {
    static char name[16] = "Ada", empty[16] = "";
    for (int squeezed = 0; squeezed < 2; squeezed++) {
        start(true);
        begin();
        bare_input(name, sizeof name, .label = "Name", .width = 100, .height = squeezed ? 16.0f : 40.0f);
        bare_input(empty, sizeof empty, .placeholder = "Much longer than the field", .width = 100, .height = 40);
        end();
        BareSeenList l = bare__inspect(ctx, true);
        int clipped = 0;
        for (int i = 0; i < l.count; i++) clipped += l.at[i].shown < 1;
        CHECK(clipped == squeezed);
        stop();
    }
}

/* What an app does on purpose has no mark. */
TEST(all_marks_no_layout_that_is_fine) {
    start(true);
    for (int frame = 0; frame < 2; frame++) {
        begin();
        bare_row(.gap = 10, .pad = { 5, 5, 5, 5 }) {
            bare_column(.width = 100, .height = 100, .scroll = BARE_SCROLL_Y) {   /* a row is half in view */
                for (int i = 0; i < 3; i++) bare_box(.width = 80, .height = 35, .color = BARE_RGB(9, 9, 9));
            }
            bare_column(.width = 100, .height = 60) {
                bare_box(.width = 20, .height = 20, .position = BARE_ABSOLUTE, .x = 90, .y = -5);   /* a badge */
                bare_box(.width = 100, .height = 50, .offset = { 10, 20 }, .shadow = { .blur = 30, .color = BARE_RGB(0, 0, 0) });
                bare_box(.width = 100, .height = 10, .scale = 1.5f);
            }
            bare_row(.width = 60, .height = 18, .align = BARE_CENTER) { bare_text("Tight", .line_height = 1.6f); }   /* its letters fit */
            bare_box(.width = 90, .height = 90, .position = BARE_ABSOLUTE, .x = -40, .y = -40, .color = BARE_RGB(9, 9, 99));   /* a glow */
            bare_column(.width = 50, .height = 50, .border = 3, .clip = true) { bare_box(.width = BARE_GROW, .height = BARE_GROW); }
            bare_box(.width = 30);                                                           /* only for its room */
        }
        end();
    }
    CHECK(tree_is_clean("nothing"));

    begin();
    bare_column(.gap = 10, .padding = 20) {
        bare_text("", .size = 16);
        bare_text("  ", .size = 16);
        bare_row(.width = 200, .height = 4, .align = BARE_CENTER, .color = BARE_RGB(9, 9, 9)) {   /* a track and its knob */
            bare_box(.width = 80, .height = 4);
            bare_box(.width = 18, .height = 18, .radius = 9);
        }
        bare_stack(.width = 4, .height = 60, .align = BARE_CENTER) { bare_box(.width = 18, .height = 18); }
        bare_stack(.width = 200, .height = 6) {                                                   /* a full one */
            bare_box(.width = 200, .height = 6, .color = BARE_RGB(9, 9, 9));
            bare_box(.width = 200, .height = 6, .color = BARE_RGB(90, 9, 9));
        }
        bare_stack(.width = 200, .height = 60) {                                                  /* a backdrop under a card */
            bare_box(.width = 200, .height = 60, .color = BARE_RGB(9, 9, 9));
            bare_column(.width = 200, .height = 60) { bare_box(.width = 200, .height = 60, .color = BARE_RGB(90, 9, 9)); }
        }
        bare_column(.width = 100, .height = 50, .clip = true) {                                   /* zoomed by a hover */
            bare_box(.width = 100, .height = 50, .scale = 1.1f, .color = BARE_RGB(9, 9, 9));
        }
    }
    end();
    bool clean = tree_is_clean("nothing");

    begin();   /* the second of three pages is in view */
    bare_row(.width = 100, .height = 40, .clip = true) {
        bare_row(.offset = { -100, 0 }) { for (int i = 0; i < 3; i++) bare_box(.width = 100, .height = 40, .color = BARE_RGB(9, 9, 9)); }
    }
    end();
    clean = tree_is_clean("out of sight") && clean;
    CHECK(clean);
    stop();
}

/* What looks like the layouts above, but is a mistake. */
TEST(all_still_marks_mistakes) {
    start(true);
    begin();
    bare_column(.width = 800, .height = 700) {
        bare_column(.id = BARE_ID("wide"), .width = 60, .height = 30) { bare_text("Too wide for it", .nowrap = true); }
        bare_column(.id = BARE_ID("tall"), .width = 60, .height = 30) { bare_text("Wrapped into far too many lines", .size = 16); }
        bare_row(.id = BARE_ID("thin"), .width = 100, .height = 8, .align = BARE_CENTER) { bare_text("Letters", .size = 16); }
        bare_row(.id = BARE_ID("low"), .width = 100, .height = 8) { bare_box(.width = 18, .height = 18); }
        bare_row(.id = BARE_ID("long"), .width = 100, .height = 8, .align = BARE_CENTER) { bare_box(.width = 130, .height = 8); }
        bare_row(.width = 100, .height = 40, .clip = true) {
            bare_row(.id = BARE_ID("menu"), .position = BARE_ABSOLUTE, .x = 50, .width = 100, .height = 40) {
                bare_box(.width = 20, .height = 20, .position = BARE_ABSOLUTE);
            }
        }
    }
    end();
    CHECK(marked("box #low", "overflows by 10 px"));
    CHECK(marked("box #long", "overflows by 30 px"));
    CHECK(marked("box #menu", "clipped 50%"));
    CHECK(marked("(box) [0,0 800x700]", "clipped 14%"));
    BareSeenList l = bare__inspect(ctx, true);
    CHECK(l.at[only(&l, target(0, NULL, "wide"))].overflow > 20);
    CHECK(l.at[only(&l, target(0, NULL, "tall"))].overflow > 20);
    CHECK(l.at[only(&l, target(0, NULL, "thin"))].overflow > 2);
    stop();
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
    RUN(typed_text_is_seen_at_once);
    RUN(typing_reaches_what_came_before);
    RUN(slider_is_seen_at_once);
    RUN(checkbox_and_item_are_in_step);
    RUN(focus_is_in_step);
    RUN(an_editor_is_one_element);
    RUN(brackets_in_a_name);
    RUN(a_duplicate_id_is_printed);
    RUN(switching_off_in_a_frame);
    RUN(the_missing_name_advice_fits);
    RUN(a_line_that_means_several_says_what_to_write);
    RUN(near_is_the_name_then_the_role);
    RUN(a_mistake_is_logged_and_told);
    RUN(what_is_printed_can_be_read);
    RUN(roles_have_names);
    RUN(all_says_what_is_clipped);
    RUN(all_says_what_is_covered);
    RUN(all_says_what_text_is_cut);
    RUN(all_says_what_overflows);
    RUN(all_sees_the_text_of_a_field);
    RUN(all_marks_no_layout_that_is_fine);
    RUN(all_still_marks_mistakes);
    return test_report();
}
