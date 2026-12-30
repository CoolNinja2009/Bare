/* bare_fmt, bare_every and the complaint about loading in every frame (src/core/handy.c), headless, on a clock of
 * the test's own. */
#include "bare_test.h"
#include "bare.h"
#include "internal.h"
#include "inspect.h"
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <pthread.h>
#endif

static BareContext *ctx;
static double clock_now;
static size_t heap_calls;
static int logs;
static char logged[512];
static bool out_of_memory;
static bool alone;   /* the next context is that of an app nobody tests */

static void *count_alloc(void *user, size_t size) { (void)user; heap_calls++; return malloc(size); }
static void *count_realloc(void *user, void *p, size_t old_size, size_t size) {
    (void)user; (void)old_size;
    heap_calls++;
    return out_of_memory ? NULL : realloc(p, size);
}
static void count_free(void *user, void *p, size_t size) { (void)user; (void)size; heap_calls++; free(p); }

static void capture(void *user, const char *message) {
    (void)user;
    logs++;
    snprintf(logged, sizeof logged, "%s", message);
}

static void create(void) {
    if (!ctx) {
        BareConfig config;
        memset(&config, 0, sizeof config);
        config.allocator = (BareAllocator){ count_alloc, count_realloc, count_free, NULL };
        ctx = bare_ctx_create(&config);
        bare_ctx_set_log(ctx, capture, NULL);
        bare_ctx_make_current(ctx);
        bare__name_ids(ctx, !alone);   /* as `bare test` does */
        logs = 0;
        logged[0] = 0;
    }
}
static void begin(double time) {
    create();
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
    const char *none = NULL;   /* the 0 below: Clang warns about a format from a variable with nothing after it */
    CHECK(!strcmp(bare_fmt(none, 0), ""));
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

/* A context that is only ticked, as bare.c's own without a main window: no frame ever empties its arena. */
TEST(fmt_without_frames_does_not_grow) {
    create();
    size_t before = 0;
    for (int i = 0; i < 1000; i++) {
        bare_ctx_tick(ctx, i * 0.1);
        CHECK(strlen(bare_fmt("%1000d", i)) == 1000);
        if (i == 9) before = heap_calls;
    }
    CHECK(heap_calls == before);
    reset();
}

/* The draw list of a context with frames is in the arena: a tick must leave it alone. */
TEST(fmt_between_frames_survives_a_tick) {
    frame(0, false);
    const char *a = bare_fmt("%s", "kept");
    bare_ctx_tick(ctx, 1);
    const char *b = bare_fmt("%s", "next");
    CHECK(!strcmp(a, "kept") && !strcmp(b, "next"));
    reset();
}

TEST(every_without_memory_is_logged) {
    begin(0);
    out_of_memory = true;
    CHECK(!bare_every(1));
    out_of_memory = false;
    end();
    CHECK(logs == 1);
    CHECK(strstr(logged, "out of memory") && strstr(logged, "test_handy.c:"));
    reset();
}

/* A list whose rows get new IDs all the time must not collect their timers. */
TEST(every_of_parents_that_go_is_given_back) {
    for (int i = 0; i < 100; i++) {
        begin(i * 0.1);
        bare_column(.id = BARE_IDI("parent", i)) { bare_every(1); }
        end();
    }
    CHECK(ctx->every_count <= 2);
    reset();
}

static int rows_due(double time, int from, int to) {
    int due = 0;
    begin(time);
    for (int i = from; i < to; i++) bare_column(.id = BARE_IDI("row", i)) { due += bare_every(1); }
    end();
    return due;
}

/* 40,000 timers looked for one by one take several seconds a frame. */
TEST(every_of_many_rows_is_quick) {
    alone = true;   /* keeping the names of so many IDs takes heap */
    rows_due(0, 0, 40000);
    clock_t start = clock();
    for (int i = 1; i <= 4; i++) CHECK(rows_due(i * 0.5, 0, 40000) == (i % 2 ? 0 : 40000));
    CHECK((double)(clock() - start) / CLOCKS_PER_SEC < 2);
    size_t before = heap_calls;
    rows_due(2.5, 0, 40000);
    CHECK(heap_calls == before);
    alone = false;
    reset();
}

/* A place that is given to another timer is that one's alone. */
TEST(every_of_many_rows_that_come_and_go) {
    CHECK(rows_due(0.0, 0, 100) == 0);
    CHECK(rows_due(0.5, 50, 150) == 0);      /* 50 new ones, the places of the first 50 aren't free yet */
    CHECK(rows_due(1.0, 50, 150) == 50);
    CHECK(rows_due(1.5, 0, 150) == 50);      /* the first 50 start over, in their old places or others */
    CHECK(rows_due(2.0, 0, 150) == 50);
    CHECK(rows_due(2.5, 0, 150) == 100);
    CHECK(ctx->every_count == 150);
    reset();
}

static void turns(double time, int n, bool *due) {
    due[0] = due[1] = false;
    begin(time);
    bare_column() {
        for (int i = 0; i < n; i++) due[i] = bare_every(1);
    }
    end();
}

TEST(every_of_two_turns_of_a_line_are_apart) {
    bool due[2];
    turns(0.0, 1, due); CHECK(!due[0]);
    turns(0.5, 2, due); CHECK(!due[0] && !due[1]);
    turns(1.0, 2, due); CHECK(due[0] && !due[1]);
    turns(1.5, 2, due); CHECK(!due[0] && due[1]);
    reset();
}

static bool period(double time, float seconds) {
    begin(time);
    bool due = bare_every(seconds);
    end();
    return due;
}

TEST(every_with_a_new_period_counts_from_the_last_beat) {
    CHECK(!period(0, 10));
    CHECK(period(3, 2));       /* 2 after the start: the beat of 2 */
    CHECK(!period(3.9, 2));
    CHECK(period(4, 2));
    CHECK(!period(8.9, 5));
    CHECK(period(9, 5));
    reset();
}

/* One frame that loads each of the files `times` times. A file that isn't there is loaded as much as one that is. */
static void loads(double time, int times, const char *first, const char *second) {
    begin(time);
    for (int i = 0; i < times; i++) {
        bare_doc_free(bare_doc_load(first));
        if (second) bare_doc_free(bare_doc_load(second));
    }
    end();
}

#define TOLD(path) "bare_doc_load loads \"" path "\" again in every frame: load it once, before the loop"

TEST(a_file_loaded_in_every_frame_is_told_once) {
    FILE *f = fopen("a.txt", "wb");
    CHECK(f != NULL);
    fputs("text", f);
    fclose(f);
    for (int i = 0; i < 10; i++) {
        begin(i);
        BareDoc *doc = bare_doc_load("a.txt");
        CHECK(doc != NULL);        /* the app still gets what it loads */
        bare_doc_free(doc);
        end();
        CHECK(logs == (i >= 2));
    }
    CHECK(!strcmp(logged, TOLD("a.txt")));
    reset();
    remove("a.txt");
}

TEST(loading_in_every_frame_is_told_only_in_a_test) {
    alone = true;
    for (int i = 0; i < 10; i++) loads(i, 1, "a.txt", NULL);
    CHECK(logs == 0 && ctx->shared->load_count == 0);
    alone = false;
    reset();
}

TEST(loading_twice_in_one_frame_is_fine) {
    loads(0, 5, "a.txt", NULL);
    loads(1, 5, "a.txt", NULL);
    CHECK(logs == 0);
    reset();
}

TEST(loading_with_a_frame_between_is_fine) {
    for (int i = 1; i <= 7; i++) loads(i, i % 2, "a.txt", NULL);
    CHECK(logs == 0);
    reset();
}

TEST(a_missing_file_tried_every_frame_is_told_once) {
    for (int i = 0; i < 10; i++) loads(i, 1, "no/such.txt", NULL);
    CHECK(logs == 1 && !strcmp(logged, TOLD("no/such.txt")));
    reset();
}

TEST(loading_before_the_loop_is_fine) {
    create();
    for (int i = 0; i < 5; i++) bare_doc_free(bare_doc_load("a.txt"));
    begin(0);
    end();
    for (int i = 0; i < 5; i++) bare_doc_free(bare_doc_load("a.txt"));
    CHECK(logs == 0);
    reset();
}

TEST(two_files_in_turn_are_both_told) {
    for (int i = 0; i < 3; i++) loads(i, 1, "a.txt", "b.txt");
    CHECK(logs == 2 && !strcmp(logged, TOLD("b.txt")));
    for (int i = 3; i < 10; i++) loads(i, 1, "a.txt", "b.txt");
    CHECK(logs == 2);
    reset();
}

/* A list of pictures, loaded row by row in every frame: more files than are counted must not hide each other. */
TEST(more_files_than_are_counted_are_still_told) {
    char path[16];
    for (int i = 0; i < 5; i++) {
        begin(i);
        for (int j = 0; j < 40; j++) {
            snprintf(path, sizeof path, "%d.txt", j);
            bare_doc_free(bare_doc_load(path));
        }
        end();
    }
    CHECK(logs == 16);
    reset();
}

/* The oldest goes: a file that is loaded no more makes room for a new one. */
TEST(files_of_the_past_make_room) {
    char path[16];
    for (int j = 0; j < 40; j++) {
        snprintf(path, sizeof path, "%d.txt", j);
        loads(j * 2, 1, path, NULL);
    }
    for (int i = 100; i < 103; i++) loads(i, 1, "late.txt", NULL);
    CHECK(logs == 1 && !strcmp(logged, TOLD("late.txt")));
    reset();
}

/* Each window counts its own frames. */
TEST(a_file_that_two_windows_load_is_told_once) {
    for (int i = 0; i < 7; i++) loads(i, 0, "a.txt", NULL);
    BareContext *first = ctx, *second = bare_ctx_create_shared(ctx);
    CHECK(second != NULL);
    for (int i = 0; i < 5; i++) {
        loads(10 + i, 1, "a.txt", NULL);
        bare_ctx_make_current(second);
        bare_ctx_begin(second, 800, 600, 1.0f, 10 + i);
        bare_doc_free(bare_doc_load("a.txt"));
        bare_ctx_end(second, NULL);
        bare_ctx_make_current(first);
    }
    CHECK(logs == 1);
    bare_ctx_destroy(second);
    reset();
}

/* A worker may read a document while the main thread is in a frame: it is not the frame that loads. */
static void load_one(void) { bare_doc_free(bare_doc_load("worker.txt")); }
#ifdef _WIN32
static DWORD WINAPI worker(LPVOID arg) { (void)arg; load_one(); return 0; }
static void on_a_thread(void) {
    HANDLE t = CreateThread(NULL, 0, worker, NULL, 0, NULL);
    if (!t) return;
    WaitForSingleObject(t, INFINITE);
    CloseHandle(t);
}
#else
static void *worker(void *arg) { (void)arg; load_one(); return NULL; }
static void on_a_thread(void) {
    pthread_t t;
    if (!pthread_create(&t, NULL, worker, NULL)) pthread_join(t, NULL);
}
#endif

TEST(loading_on_another_thread_is_not_counted) {
    for (int i = 0; i < 5; i++) {
        begin(i);
        on_a_thread();
        end();
    }
    CHECK(logs == 0 && ctx->shared->load_count == 0);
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
    RUN(fmt_without_frames_does_not_grow);
    RUN(fmt_between_frames_survives_a_tick);
    RUN(every_without_memory_is_logged);
    RUN(every_of_parents_that_go_is_given_back);
    RUN(every_of_two_turns_of_a_line_are_apart);
    RUN(every_with_a_new_period_counts_from_the_last_beat);
    RUN(a_file_loaded_in_every_frame_is_told_once);
    RUN(loading_in_every_frame_is_told_only_in_a_test);
    RUN(loading_twice_in_one_frame_is_fine);
    RUN(every_of_many_rows_is_quick);
    RUN(every_of_many_rows_that_come_and_go);
    RUN(loading_with_a_frame_between_is_fine);
    RUN(a_missing_file_tried_every_frame_is_told_once);
    RUN(loading_before_the_loop_is_fine);
    RUN(two_files_in_turn_are_both_told);
    RUN(more_files_than_are_counted_are_still_told);
    RUN(files_of_the_past_make_room);
    RUN(a_file_that_two_windows_load_is_told_once);
    RUN(loading_on_another_thread_is_not_counted);
    RUN(fmt_without_a_window);   /* last: it takes stderr */
    return test_report();
}
