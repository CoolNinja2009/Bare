/* bare_fmt and bare_every (src/core/handy.c), headless, on a clock of the test's own. */
#include "bare_test.h"
#include "bare.h"
#include "internal.h"
#include <stdlib.h>
#include <string.h>

static BareContext *ctx;
static double clock_now;
static size_t heap_calls;
static int logs;
static char logged[512];

static void *count_alloc(void *user, size_t size) { (void)user; heap_calls++; return malloc(size); }
static void *count_realloc(void *user, void *p, size_t old_size, size_t size) {
    (void)user; (void)old_size;
    heap_calls++;
    return realloc(p, size);
}
static void count_free(void *user, void *p, size_t size) { (void)user; (void)size; heap_calls++; free(p); }

static void capture(void *user, const char *message) {
    (void)user;
    logs++;
    snprintf(logged, sizeof logged, "%s", message);
}

static void begin(double time) {
    if (!ctx) {
        BareConfig config;
        memset(&config, 0, sizeof config);
        config.allocator = (BareAllocator){ count_alloc, count_realloc, count_free, NULL };
        ctx = bare_ctx_create(&config);
        bare_ctx_set_log(ctx, capture, NULL);
        bare_ctx_make_current(ctx);
        logs = 0;
        logged[0] = 0;
    }
    clock_now = time;
    bare_ctx_begin(ctx, 800, 600, 1.0f, clock_now);
}
static void end(void) { bare_ctx_end(ctx, NULL); }
static void reset(void) { bare_ctx_destroy(ctx); ctx = NULL; }

/* One frame with one bare_every(1) in it. */
static bool frame(double time, bool call) {
    bool due = false;
    begin(time);
    if (call) due = bare_every(1);
    end();
    return due;
}

TEST(fmt_makes_text_that_lives_for_the_frame) {
    begin(0);
    const char *a = bare_fmt("%d", 1);
    const char *b = bare_fmt("%d", 2);
    CHECK(!strcmp(a, "1") && !strcmp(b, "2"));
    bare_text(a, .size = 16);
    bare_text(b, .size = 16);
    CHECK(!strcmp(a, "1") && !strcmp(b, "2"));
    end();
    CHECK(!strcmp(a, "1") && !strcmp(b, "2"));
    const char *between = bare_fmt("%s", "between frames");
    CHECK(!strcmp(between, "between frames"));
    reset();
}

TEST(fmt_takes_long_text) {
    static char s[5001];
    memset(s, 'x', 5000);
    begin(0);
    const char *got = bare_fmt("%s", s);
    CHECK(strlen(got) == 5000 && !strcmp(got, s));
    end();
    reset();
}

TEST(fmt_of_null_is_empty) {
    begin(0);
    const char *none = NULL;
    CHECK(!strcmp(bare_fmt(none), ""));
    end();
    reset();
}

/* The message goes to stderr, as there is no context to have a log of its own: read it back from a file.
 * stderr stays in the file afterwards; failures print to stdout. */
TEST(fmt_without_a_window) {
    bare_ctx_make_current(NULL);
    CHECK(freopen("test_handy_stderr.txt", "w", stderr) != NULL);
    const char *got = bare_fmt("%d", 1);
    fflush(stderr);
    char text[256] = { 0 };
    FILE *f = fopen("test_handy_stderr.txt", "r");
    CHECK(f != NULL);
    size_t n = fread(text, 1, sizeof text - 1, f);
    fclose(f);
    text[n] = 0;
    CHECK(!strcmp(got, ""));
    CHECK(strstr(text, "bare_fmt called before bare_window") != NULL);
}

TEST(every_is_true_once_a_period) {
    int times = 0;
    for (int i = 0; i <= 30; i++) times += frame(i * 0.1, true);
    times += frame(3.05, true);
    CHECK(times == 3);
    reset();
}

TEST(every_wakes_the_app) {
    CHECK(!frame(0, true));
    CHECK_NEAR(bare_ctx_wake_time(ctx), 1.0, 1e-9);
    reset();
}

TEST(every_starts_over_when_not_called) {
    CHECK(!frame(0, true));
    CHECK(!frame(0.5, true));
    frame(0.9, false);
    CHECK(!frame(1.0, true));
    CHECK(!frame(1.9, true));
    CHECK(frame(2.0, true));
    reset();
}

TEST(every_makes_up_nothing) {
    CHECK(!frame(0, true));
    CHECK(frame(3600.0, true));
    CHECK(!frame(3600.1, true));
    reset();
}

static bool component(void) { return bare_every(1); }

static void two(double time, bool second, bool *a, bool *b) {
    *a = *b = false;
    begin(time);
    bare_column() { *a = component(); }
    if (second) bare_column() { *b = component(); }
    end();
}

TEST(every_of_two_components_are_apart) {
    bool a, b;
    two(0.0, false, &a, &b); CHECK(!a && !b);
    two(0.5, true, &a, &b);  CHECK(!a && !b);
    two(1.0, true, &a, &b);  CHECK(a && !b);
    two(1.5, true, &a, &b);  CHECK(!a && b);
    reset();
}

/* A timer on the line of an element must not count as one of that line's elements. */
TEST(every_leaves_automatic_ids_alone) {
    BareId id[2];
    for (int i = 0; i < 2; i++) {
        begin(i);
        (void)(i && bare_every(1)); bare_box(.width = 10, .height = 10);
        id[i] = ctx->elems[ctx->elem_count - 1].id;
        end();
    }
    CHECK(id[0] == id[1]);
    reset();
}

TEST(every_needs_a_positive_time) {
    for (int i = 0; i < 3; i++) {
        begin(i);
        CHECK(!bare_every(0));
        end();
    }
    CHECK(logs == 1);
    CHECK(strstr(logged, "bare_every") && strstr(logged, "test_handy.c:"));
    reset();
}

/* The text stays the same: a digit never drawn before would put a glyph in the cache. */
static void steady(double time) {
    begin(time);
    bare_column() {
        bare_every(1);
        bare_text(bare_fmt("Total: %d", 7), .size = 20);
    }
    end();
}

TEST(every_steady_frame_allocates_nothing) {
    int i = 0;
    for (; i < 20; i++) steady(i * 0.1);
    size_t before = heap_calls;
    for (; i < 120; i++) steady(i * 0.1);
    CHECK(heap_calls == before);
    reset();
}

/* One frame that shows a counter before the call that steps it; true if another frame was asked for. */
static int ticks;
static bool shows_then_steps(double time) {
    bool more = false;
    begin(time);
    bare_text(bare_fmt("%d", ticks), .size = 16);
    if (bare_every(1)) ticks++;
    bare_ctx_end(ctx, &more);
    return more;
}
static char shown(void) { return ctx->elems[ctx->elem_count - 1].text->str[0]; }

TEST(every_shows_the_new_value_at_once) {
    ticks = 0;
    CHECK(!shows_then_steps(0.0));
    CHECK(!shows_then_steps(0.5));
    CHECK(shows_then_steps(1.0));      /* stepped after the text was declared */
    CHECK(shown() == '0');
    CHECK(!shows_then_steps(1.0));     /* the follow-up, and no other after it */
    CHECK(shown() == '1');
    reset();
}

/* Runs as bare_frame does: the next frame at once when asked for, otherwise at the wake time. */
TEST(every_true_frame_is_followed_by_one_frame) {
    ticks = 0;
    double t = 0;
    int frames = 0, asked = 0;
    while (t < 3.5) {
        int before = ticks;
        bool more = shows_then_steps(t);
        frames++;
        asked += more;
        CHECK(more == (ticks != before));
        if (more) t += 0.016;
        else t = bare_ctx_wake_time(ctx);
        CHECK(t >= 0 && frames < 20);
    }
    CHECK(ticks == 3 && asked == 3);
    CHECK(frames == 7);                /* the first, then two for each period */
    reset();
}

/* The older calls stand beside the new ones. */
TEST(textf_still_shows_its_text) {
    begin(0);
    bare_textf("Count: %d", 3);
    const BareText *t = ctx->elems[ctx->elem_count - 1].text;
    CHECK(t && t->len == 8 && !memcmp(t->str, "Count: 3", 8));
    end();
    reset();
}

TEST(wake_in_and_every_the_earlier_wins) {
    begin(0);
    bare_wake_in(0.5f);
    component();                 /* bare_every(1), from one line in both frames: one timer */
    end();
    CHECK_NEAR(bare_ctx_wake_time(ctx), 0.5, 1e-9);
    begin(0.5);
    component();
    bare_wake_in(2.0f);
    end();
    CHECK_NEAR(bare_ctx_wake_time(ctx), 1.0, 1e-9);
    reset();
}

int main(void) {
    RUN(fmt_makes_text_that_lives_for_the_frame);
    RUN(fmt_takes_long_text);
    RUN(fmt_of_null_is_empty);
    RUN(every_is_true_once_a_period);
    RUN(every_wakes_the_app);
    RUN(every_starts_over_when_not_called);
    RUN(every_makes_up_nothing);
    RUN(every_of_two_components_are_apart);
    RUN(every_leaves_automatic_ids_alone);
    RUN(every_needs_a_positive_time);
    RUN(every_shows_the_new_value_at_once);
    RUN(every_true_frame_is_followed_by_one_frame);
    RUN(every_steady_frame_allocates_nothing);
    RUN(textf_still_shows_its_text);
    RUN(wake_in_and_every_the_earlier_wins);
    RUN(fmt_without_a_window);   /* last: it takes stderr */
    return test_report();
}
