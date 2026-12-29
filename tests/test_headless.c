/* A whole app with BARE_TEST set: the real bare.c on the headless platform and the CPU renderer. No window, no GPU, and
 * a clock of its own. */
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L   /* setenv, clock_gettime */
#endif
#include "bare_test.h"
#include "bare.h"
#include "backend/headless/headless.h"
#include "test/alone.h"
#include "thread.h"
#include <SDL3/SDL.h>
#include <stdlib.h>
#include <string.h>

static double real(void) {
#ifdef _WIN32
    LARGE_INTEGER f, c;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    return (double)c.QuadPart / (double)f.QuadPart;
#else
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
#endif
}

static void nap(int ms) {
#ifdef _WIN32
    Sleep((DWORD)ms);
#else
    struct timespec t = { ms / 1000, (long)(ms % 1000) * 1000000L };
    nanosleep(&t, NULL);
#endif
}

static const BareColor RED = { 255, 0, 0, 255 }, GREEN = { 0, 255, 0, 255 }, BLUE = { 0, 0, 255, 255 };

/* A new app: the last test may have stopped halfway. */
static bool open_app(BareHeadlessOptions o, int w, int h) {
    bare_quit();
    bare__headless_drive(NULL, NULL);
    bare__headless_options(&o);
    return bare_window(w, h, "Test");
}
static bool open_drawn(int w, int h) { return open_app((BareHeadlessOptions){ .draw_always = true }, w, h); }

/* The next frame. An app with nothing to do would sleep instead. It ends the frame before, so call it once more to see a picture. */
static bool frame(void) {
    bare_wake();
    return bare_frame();
}

static uint32_t pixel(int window, int x, int y) {   /* 0xAARRGGBB, 0: no picture or outside of it */
    int w = 0, h = 0;
    const uint32_t *p = bare__headless_pixels(bare__headless_window(window), &w, &h);
    return p && x < w && y < h ? p[(size_t)y * (size_t)w + (size_t)x] : 0;
}

TEST(a_sound_before_the_first_window_is_not_heard) {   /* first: once a window is open it never was */
    static const float samples[4800] = { 0 };
    BareSound s = bare_sound(samples, 4800, 1, 48000);
    CHECK(s != 0);
    bare_sound_loop(s, 1);
    CHECK(!SDL_WasInit(SDL_INIT_AUDIO));
    CHECK(bare_sound_position(s) >= 0);   /* it plays, on the clock of the test */
    bare_sound_free(s);
}

TEST(draws_without_a_window) {
    CHECK(open_drawn(200, 100));
    CHECK(frame());
    bare_background(BLUE);
    bare_box(.width = 50, .height = 50, .color = RED);
    CHECK(frame());
    CHECK(pixel(0, 10, 10) == 0xFFFF0000u);
    CHECK(pixel(0, 150, 50) == 0xFF0000FFu);
    CHECK(!bare__headless_needs_gpu() && !bare__headless_used_canvas());
    CHECK(!strcmp(bare__window_title(bare__headless_window(0)), "Test"));
    bare_title("Other");
    CHECK(!strcmp(bare__window_title(bare__headless_window(0)), "Other"));
    CHECK(bare__window_ctx(bare__headless_window(0)) == bare_ctx_current());
    CHECK(!bare__window_ctx(NULL));
    CHECK(!bare_system_contrast(NULL));
    CHECK(!bare_window_native(0));
}

TEST(draws_only_when_asked) {
    CHECK(open_app((BareHeadlessOptions){ 0 }, 200, 100));
    for (int i = 0; i < 3; i++) {
        CHECK(frame());
        bare_box(.width = 50, .height = 50, .color = RED);
    }
    CHECK(!bare__headless_pixels(bare__headless_window(0), NULL, NULL));
    bare__headless_draw_next();
    CHECK(frame());
    CHECK(pixel(0, 10, 10) == 0xFFFF0000u);
    bare_box(.width = 50, .height = 50, .color = GREEN);
    CHECK(frame());
    CHECK(pixel(0, 10, 10) == 0xFFFF0000u);   /* of the last drawn frame */
}

static float bar(float width) {
    return bare_box(.id = BARE_ID("bar"), .width = width, .height = 50, .color = RED,
                    .animate = BARE_EASE(2.0f, BARE_EASE_IN_OUT)).rect.w;
}

TEST(clock_is_virtual) {
    CHECK(open_app((BareHeadlessOptions){ 0 }, 400, 100));
    for (int i = 0; i < 3; i++) {
        CHECK(frame());
        bar(100);
    }
    CHECK(frame());
    double t = bare_time(), start = real();
    float wide = bar(300);
    int moving = 0;
    while (bare_time() - t < 2 - 1e-6) {   /* 120 frames of 1/60 s, which is not exact */
        CHECK(frame());
        wide = bar(300);
        moving += wide > 100 && wide < 300;
    }
    CHECK(frame());   /* the rect is the last frame's */
    CHECK(bar(300) == 300 && moving > 100);
    CHECK(real() - start < 0.5);
}

TEST(a_timer_is_jumped_to) {
    CHECK(open_app((BareHeadlessOptions){ 0 }, 200, 100));
    for (int i = 0; i < 3; i++) CHECK(frame());
    double t = bare_time(), start = real();
    bare_wake_in(30);
    CHECK(bare_frame());
    CHECK_NEAR(bare_time() - t, 30, 0.1);
    CHECK(real() - start < 5);
}

static volatile int woke;
#ifdef _WIN32
static DWORD WINAPI wakes(LPVOID arg)
#else
static void *wakes(void *arg)
#endif
{
    (void)arg;
    nap(100);
    woke = 1;
    bare_wake();
    return 0;
}

/* Frames until the one that another thread's wake brings. Returns how many, 0 when something failed. */
static int sleep_until_woken(void) {
    woke = 0;
    Thread t;
#ifdef _WIN32
    t = CreateThread(NULL, 0, wakes, NULL, 0, NULL);
    if (!t) return 0;
#else
    if (pthread_create(&t, NULL, wakes, NULL)) return 0;
#endif
    int frames = 0;
    bool ok = true;
    do ok = bare_frame(), frames++;   /* first: the thread can be done before this one gets here, and its wake is kept */
    while (ok && !woke && frames < 1000);
#ifdef _WIN32
    WaitForSingleObject(t, INFINITE);
    CloseHandle(t);
#else
    pthread_join(t, NULL);
#endif
    return ok && woke ? frames : 0;
}

TEST(idle_app_wakes_from_a_thread) {
    CHECK(open_app((BareHeadlessOptions){ 0 }, 200, 100));
    int frames = sleep_until_woken();
    CHECK(frames > 0 && frames < 10);   /* the first ones, then it slept until the thread */
}

/* Apps divide by bare_dt(). */
TEST(a_wake_frame_takes_time) {
    CHECK(open_app((BareHeadlessOptions){ 0 }, 200, 100));
    for (int i = 0; i < 3; i++) {   /* the second one comes with the focus */
        CHECK(frame());
        CHECK_NEAR(bare_dt(), 1.0 / 60, 1e-6);
    }
    CHECK(sleep_until_woken() == 1);
    CHECK_NEAR(bare_dt(), 1.0 / 60, 1e-6);
}

TEST(a_rest_lasts_or_a_wake_ends_it) {
    CHECK(open_app((BareHeadlessOptions){ 0 }, 200, 100));
    for (int i = 0; i < 3; i++) CHECK(frame());
    double start = real();
    CHECK(!bare__headless_rest(0.12));
    CHECK(real() - start >= 0.119);
    CHECK(!bare__headless_rest(0) && !bare__headless_rest(-1));
    bare_wake();              /* nobody waits: it is kept */
    start = real();
    CHECK(bare__headless_rest(20));
    CHECK(real() - start < 10);
    CHECK(bare_frame());      /* ... and still brings its frame */
    CHECK(!bare__headless_rest(0));
    bare_quit();
    bare_wake();              /* after the end: nothing happens */
}

static double turn_wait[16];
static int turns;
static int drive(void *user, double wait, BareEvent *out, void **windows, int max) {
    (void)max;
    if (turns < 16) turn_wait[turns] = wait;
    turns++;
    if (user) bare_wake();    /* during the turn: it comes with this poll */
    bare__headless_advance(0.25);
    out[0] = (BareEvent){ .kind = BARE_EVENT_MOUSE_MOVE, .as.mouse = { 10, 10 } };
    windows[0] = bare__headless_window(0);
    return 1;
}

TEST(a_driver_moves_the_clock_and_the_mouse) {
    CHECK(open_app((BareHeadlessOptions){ 0 }, 200, 100));
    turns = 0;
    bare__headless_drive(drive, NULL);
    for (int i = 0; i < 4; i++) {
        double t = bare_time();
        CHECK(bare_frame());
        if (i) CHECK_NEAR(bare_time() - t, 0.25, 1e-9);
        bare_box(.width = 50, .height = 50, .color = RED);
    }
    CHECK(turns == 4);
    CHECK(turn_wait[0] == 0);   /* the first frame is due */
    CHECK(bare_mouse().x == 10 && bare_mouse().y == 10);
    for (int i = 0; i < 8; i++) CHECK(bare_frame());
    CHECK(turn_wait[11] < 0);   /* nothing left to do */
    turns = 0;
    int other;
    bare__headless_drive(drive, &other);
    CHECK(bare_frame());
    CHECK(!bare__headless_rest(0));   /* the poll took the wake */
}

static int event_only(void *user, double wait, BareEvent *out, void **windows, int max) {
    (void)wait, (void)max;
    bare__headless_advance(*(double *)user);
    out[0] = (BareEvent){ .kind = BARE_EVENT_EXPOSE };
    windows[0] = NULL;
    return 1;
}

TEST(a_driver_frame_takes_time) {
    CHECK(open_app((BareHeadlessOptions){ 0 }, 200, 100));
    double by = 0;
    bare__headless_drive(event_only, &by);
    for (int i = 0; i < 4; i++) {
        CHECK(bare_frame());
        CHECK_NEAR(bare_dt(), 1.0 / 60, 1e-6);
    }
    by = 0.5;
    for (int i = 0; i < 4; i++) {
        CHECK(bare_frame());
        CHECK(bare_dt() == 0.5f);
    }
    by = 0;
    CHECK(bare_frame());
    CHECK_NEAR(bare_dt(), 1.0 / 60, 1e-6);
}

/* What a thread of the app's does to a frame that nobody asked for, in the order that each case is about: no thread, no waiting. */
TEST(only_a_frame_that_goes_by_the_time_is_the_tests_alone) {
    CHECK(open_app((BareHeadlessOptions){ 0 }, 200, 100));
    double by = 5;
    bare__headless_drive(event_only, &by);   /* the test's frames */
    CHECK(bare_frame());
    CHECK(!bare__headless_rest(0));

    CHECK(bare__alone_from());
    CHECK(bare_frame());
    bare_time();
    CHECK(bare__alone_was());
    CHECK(bare__alone_was());    /* also for the next check of the same frame */

    CHECK(bare__alone_from());
    CHECK(bare_frame());
    bare_dt();
    CHECK(bare__alone_was());

    /* The app had settled, the thread stored its result and woke it, and only then the check began: that wake is counted already, and
     * the frame takes it. */
    bare_wake();
    bool alone = bare__alone_from();
    CHECK(bare_frame());
    CHECK(!bare__headless_rest(0));
    bare_time();
    CHECK(!alone);

    CHECK(bare__alone_from());
    bare_wake();                 /* before the frame reads the result, and after it */
    CHECK(bare_frame());
    bare_time();
    CHECK(!bare__alone_was());
    CHECK(bare__alone_from());
    CHECK(bare_frame());
    bare_time();
    bare_wake();
    CHECK(!bare__alone_was());
    CHECK(bare_frame());

    /* The thread stored its result, and its wake is still to come, however long it takes: the app didn't look at the time, so what is
     * new in the frame can't come from the time that the test let pass. */
    CHECK(bare__alone_from());
    CHECK(bare_frame());
    CHECK(!bare__alone_was());
}

TEST(two_windows_have_their_own_pictures) {
    CHECK(open_drawn(200, 100));
    BareWindow second = bare_window_new(.width = 120, .height = 80, .title = "Second");
    CHECK(second);
    for (int i = 0; i < 4; i++) {
        CHECK(frame());
        bare_box(.width = 50, .height = 50, .color = RED);
        if (bare_use(second)) bare_box(.width = 50, .height = 50, .color = GREEN);
    }
    int w = 0, h = 0;
    CHECK(bare__headless_pixels(bare__headless_window(1), &w, &h) && w == 120 && h == 80);
    CHECK(pixel(0, 10, 10) == 0xFFFF0000u);
    CHECK(pixel(1, 10, 10) == 0xFF00FF00u);
    CHECK(!strcmp(bare__window_title(bare__headless_window(1)), "Second"));
    CHECK(!bare__headless_window(2) && !bare__headless_window(-1));
    CHECK(bare_window_focused(second));    /* a window that opens takes the keyboard */
    bare_window_resize(second, 60, 40);
    for (int i = 0; i < 2; i++) {
        CHECK(frame());
        if (bare_use(second)) bare_box(.width = 50, .height = 50, .color = BLUE);
    }
    CHECK(frame());
    CHECK(bare__headless_pixels(bare__headless_window(1), &w, &h) && w == 60 && h == 40);
    CHECK(pixel(1, 10, 10) == 0xFF0000FFu);
    if (bare_use(second)) bare_box(.width = 50, .height = 50, .color = BLUE);
    bare_window_free(second);              /* with its frame open */
    CHECK(!bare__headless_window(1));
    CHECK(frame());
    bare_box(.width = 50, .height = 50, .color = GREEN);
    CHECK(frame());
    CHECK(pixel(0, 10, 10) == 0xFF00FF00u);
}

static bool chosen(const char *name, const char *want) {
    const char *p = bare_file_chosen(bare_id(name));
    return want ? p && !strcmp(p, want) : !p;
}

/* Answers come in the order of the dialogs, whichever was there first, and one that has none stays open. */
TEST(dialogs_and_answers_queue_up) {
    CHECK(open_app((BareHeadlessOptions){ 0 }, 200, 100));
    BareWindow w = bare_window_new(.width = 100, .height = 80);
    CHECK(w);
    CHECK(frame());
    if (bare_use(w)) bare_box(.width = 5, .height = 5);
    CHECK(frame());
    CHECK(!bare__headless_unanswered() && !bare__headless_dialog());
    bare__headless_answer("first");
    bare__headless_answer(NULL);
    CHECK(frame());
    bare_file_dialog(bare_id("a"), BARE_FILE_OPEN, "Text:txt", NULL);
    bare_file_dialog(bare_id("b"), BARE_FILE_SAVE, NULL, "x");
    bare_file_dialog(bare_id("c"), BARE_FILE_FOLDER, NULL, NULL);
    CHECK(bare__headless_unanswered());
    CHECK(bare__headless_dialog()->kind == BARE_FILE_FOLDER && bare__headless_dialog()->request == bare_id("c"));
    CHECK(frame());
    CHECK(chosen("a", "first") && chosen("b", NULL));
    CHECK(!bare_window_focused(w));        /* the third dialog has the keyboard */
    CHECK(frame());
    CHECK(chosen("b", "") && chosen("c", NULL));
    bare__headless_answer("last");
    CHECK(!bare__headless_unanswered());
    CHECK(frame());
    CHECK(chosen("c", "last"));
    CHECK(bare_window_focused(w));
    CHECK(frame());
    CHECK(chosen("c", NULL));
    bare_file_dialog(bare_id("a"), BARE_FILE_OPEN, NULL, NULL);
    CHECK(bare__headless_unanswered());
    CHECK(open_app((BareHeadlessOptions){ 0 }, 200, 100));
    CHECK(!bare__headless_unanswered());
}

TEST(a_closed_window_is_never_another_one) {
    CHECK(open_app((BareHeadlessOptions){ 0 }, 200, 100));
    void *was[8];
    for (int i = 0; i < 8; i++) {
        BareWindow w = bare_window_new(.width = 100, .height = 80);
        CHECK(w);
        was[i] = bare__headless_window(1);
        for (int k = 0; k < i; k++) CHECK(was[k] != was[i]);
        CHECK(!bare__headless_shown(was[i]));
        bare_window_free(w);
    }
    CHECK(!bare__headless_shown(was[0]));
}

TEST(focus_returns_when_a_window_closes) {
    CHECK(open_app((BareHeadlessOptions){ 0 }, 200, 100));
    BareWindow w[4];
    for (int i = 0; i < 4; i++) {
        w[i] = bare_window_new(.width = 100, .height = 80, .no_focus = i == 3);
        CHECK(w[i]);
        CHECK(frame());
        CHECK(bare_use(w[i]));   /* it shows after this frame, so they show in this order */
        CHECK(frame());
    }
    bare_window_focus(w[0]);
    CHECK(frame());
    CHECK(bare_window_focused(w[0]));
    bare_window_free(w[0]);
    CHECK(frame());
    CHECK(bare_window_focused(w[2]) && !bare_window_focused(w[3]));   /* the last one shown that takes the keyboard */
    bare_window_show(w[2], false);
    CHECK(frame());
    CHECK(bare_window_focused(w[1]) && !bare_window_focused(w[2]));
}

TEST(windows_close_and_an_app_starts_again) {
    CHECK(open_drawn(200, 100));
    CHECK(frame());
    bare_window_close();
    CHECK(!bare_frame());
    bare_quit();
    CHECK(!bare__headless_window(0));
    CHECK(open_drawn(100, 100));
    CHECK(frame());
    bare_box(.width = 50, .height = 50, .color = GREEN);
    CHECK(frame());
    CHECK(pixel(0, 10, 10) == 0xFF00FF00u);
}

TEST(a_window_changes_its_size) {
    CHECK(open_drawn(200, 100));
    CHECK(frame());
    bare_window_set_size(300, 150, false);
    CHECK(frame());
    CHECK(bare_window_size().x == 300 && bare_window_size().y == 150);
    CHECK(frame());
    int w = 0, h = 0;
    CHECK(bare__headless_pixels(bare__headless_window(0), &w, &h) && w == 300 && h == 150);
    bare_window_maximize();
    CHECK(frame());
    CHECK(bare_window_maximized() && bare_window_size().x == 3840 && bare_window_size().y == 2160);
    bare_window_maximize();
    CHECK(frame());
    CHECK(!bare_window_maximized() && bare_window_size().x == 300 && bare_window_size().y == 150);
    BareMonitor m;
    CHECK(bare_monitors(&m, 1) == 1 && m.primary && m.area.w == 3840 && m.area.h == 2160 && m.scale == 1 && m.refresh == 60);
}

TEST(scale_two_doubles_pixels) {
    CHECK(open_app((BareHeadlessOptions){ .scale = 2, .draw_always = true }, 200, 100));
    CHECK(frame());
    bare_box(.width = 50, .height = 50, .color = RED);
    CHECK(frame());
    int w = 0, h = 0;
    CHECK(bare__headless_pixels(bare__headless_window(0), &w, &h) && w == 400 && h == 200);
    CHECK(bare_window_size().x == 200 && bare_window_size().y == 100);
    CHECK(pixel(0, 95, 95) == 0xFFFF0000u);
}

TEST(options_change_the_size) {
    CHECK(open_app((BareHeadlessOptions){ .width = 320, .height = 240 }, 200, 100));
    CHECK(bare_window_size().x == 320 && bare_window_size().y == 240);
}

static bool grey(uint32_t p) { return (p & 255) == (p >> 8 & 255) && (p & 255) == (p >> 16 & 255) && (p & 255) > 40 && (p & 255) < 220; }

TEST(canvas_is_a_placeholder) {
    CHECK(open_drawn(200, 100));
    CHECK(frame());
    BareImage canvas = bare_canvas(.width = 64, .height = 64);
    bare_background(BLUE);
    bare_box(.width = 64, .height = 64, .image = canvas);
    CHECK(frame());
    CHECK(bare__headless_used_canvas() && !bare__headless_needs_gpu());
    int kinds = 0;
    uint32_t first = pixel(0, 2, 2);
    for (int x = 2; x < 62; x++) {
        CHECK(grey(pixel(0, x, 2)));
        kinds |= pixel(0, x, 2) != first;
    }
    CHECK(kinds);   /* squares, not one grey */
    CHECK(pixel(0, 150, 50) == 0xFF0000FFu);
}

static int reads;
static void got(void *user, const BarePixels *p) { *(bool *)user = p->pixels == NULL; reads++; }

TEST(read_needs_gpu) {
    CHECK(open_app((BareHeadlessOptions){ 0 }, 200, 100));
    CHECK(frame());
    CHECK(!bare__headless_needs_gpu());
    BareImage canvas = bare_canvas(.width = 16, .height = 16);
    bool empty = false;
    reads = 0;
    bare_canvas_read(canvas, got, &empty);
    CHECK(frame());
    CHECK(reads == 1 && empty);
    CHECK(bare__headless_needs_gpu() != NULL);
    CHECK(open_app((BareHeadlessOptions){ 0 }, 200, 100));
    CHECK(!bare__headless_needs_gpu() && !bare__headless_used_canvas());
}

/* More uploads than the log of soft.c may hold (64 MB): a long test must go on drawing. */
TEST(many_uploads_do_not_fill_it) {
    enum { SIDE = 1024 };
    uint32_t *px = malloc(SIDE * SIDE * 4);
    CHECK(px);
    memset(px, 255, SIDE * SIDE * 4);
    bool ok = open_drawn(200, 100) && frame();
    BareImage im = ok ? bare_image_from_pixels(SIDE, SIDE, px) : 0;
    for (int i = 0; ok && i < 24; i++) {
        for (int k = 0; k < SIDE * SIDE; k++) px[k] = i == 23 ? 0xFF00FF00u : 0xFF0000FFu;   /* RGBA in memory */
        ok = bare_image_update(im, px);
        bare_box(.width = 100, .height = 100, .image = im);
        ok = ok && frame();
    }
    free(px);
    CHECK(ok);
    CHECK(pixel(0, 50, 50) == 0xFF00FF00u);
}

TEST(clipboard_is_its_own) {
    CHECK(open_app((BareHeadlessOptions){ 0 }, 200, 100));
    CHECK(!strcmp(bare_clipboard(), ""));
    bare_set_clipboard("text");
    CHECK(!strcmp(bare_clipboard(), "text"));
    bare_set_clipboard(NULL);
    CHECK(!strcmp(bare_clipboard(), ""));
}

/* Files that aren't there. A loader can be done with one at once, so this doesn't ask for busy, only for what comes after it. */
TEST(loaders_say_when_they_are_busy) {
    CHECK(!bare__pictures_busy() && !bare__videos_busy());
    CHECK(open_app((BareHeadlessOptions){ 0 }, 200, 100));
    CHECK(frame());
    const char *none = "bare_test_no_such_file.png";
    CHECK(bare_picture(none, .width = 8, .height = 8) == 0);
    BareVideo v = bare_video_load("bare_test_no_such_file.mp4", .width = 8);
    CHECK(v);
    double start = real();
    while ((bare__pictures_busy() || bare__videos_busy()) && real() - start < 20) nap(2);
    CHECK(!bare__pictures_busy() && !bare__videos_busy());
    CHECK(bare_video_info(v).failed);
    CHECK(bare__headless_rest(0));   /* by then the wake is there too */
    CHECK(frame());
    CHECK(bare_picture(none, .width = 8, .height = 8) == 0);
    CHECK(bare_picture_failed(none, (BarePictureOptions){ .width = 8, .height = 8 }));
}

static void set_env(const char *name, const char *value) {
#ifdef _WIN32
    _putenv_s(name, value);
#else
    setenv(name, value, 1);
#endif
}

/* The driver of `bare test` (src/test/run.c), with its report compared to `want`. */
static bool reports(const char *want, bool endless) {
    const char *path = "test_headless_report.txt", *script = "test_headless_script.test";   /* in this build's own folder */
    remove(path);
    FILE *empty = fopen(script, "wb");
    if (!empty) return false;
    fclose(empty);
    set_env("BARE_TEST", script);
    set_env("BARE_TEST_REPORT", path);
    set_env("BARE_TEST_OPTIONS", "all;size=320x240;scale=2");
    bare_quit();
    bool ok = bare_window(200, 100, "Test");
    float scale = bare_pixel_scale(), width = bare_window_size().x, height = bare_window_size().y;
    int frames = 0;
    for (; ok && bare_frame() && frames < 1000; frames++) {
        bare_continuous(endless);
        bare_box(.width = 50, .height = 50, .color = RED);
    }
    bare_quit();
    char text[256] = "";
    FILE *f = fopen(path, "rb");
    if (f) {
        text[fread(text, 1, sizeof text - 1, f)] = 0;
        fclose(f);
    }
    remove(path);
    ok = ok && frames < 1000 && scale == 2 && width == 320 && height == 240 && !strcmp(text, want);
    if (!ok) printf("       %d frames, %gx%g at %g, report:\n%s", frames, (double)width, (double)height, (double)scale, text);
    char left[8] = "";                       /* for an app that this one starts: hidden too, and with no report */
#ifdef _WIN32
    GetEnvironmentVariableA("BARE_TEST_REPORT", left, sizeof left);
#else
    snprintf(left, sizeof left, "%s", getenv("BARE_TEST_REPORT") ? getenv("BARE_TEST_REPORT") : "");
#endif
    ok = ok && !strcmp(left, "-");
    ok = ok && bare_window(200, 100, "Again") && !bare_frame();   /* opened again after the end, it ends again */
    bare_quit();
    remove(script);
    return ok;
}

TEST(the_test_driver_settles_and_ends_the_app) {
    CHECK(reports("begin\nover\ndone\n", false));
    CHECK(reports("begin\nover\nnote still animating after 5 seconds\ndone\n", true));
}

/* The root context never has a frame. What bare_fmt makes on it, after bare_use said no, must go with the turn: the next
 * turn's text then lies where the last one's did. */
TEST(fmt_on_the_root_does_not_pile_up) {
    CHECK(open_app((BareHeadlessOptions){ 0 }, 64, 64));
    const char *first = NULL;
    for (int i = 0; i < 5; i++) {
        CHECK(frame());
        CHECK(!bare_use(9999));
        const char *s = bare_fmt("%1000d", i);
        CHECK(strlen(s) == 1000);
        if (!first) first = s;
        CHECK(s == first);
    }
}

int main(void) {
    set_env("BARE_TEST", "x");
    set_env("BARE_TEST_REPORT", "-");       /* nobody reads one */
    set_env("SDL_AUDIO_DRIVER", "dummy");   /* if one ever was heard */
    RUN(a_sound_before_the_first_window_is_not_heard);
    RUN(draws_without_a_window);
    RUN(draws_only_when_asked);
    RUN(clock_is_virtual);
    RUN(a_timer_is_jumped_to);
    RUN(idle_app_wakes_from_a_thread);
    RUN(a_wake_frame_takes_time);
    RUN(a_rest_lasts_or_a_wake_ends_it);
    RUN(a_driver_moves_the_clock_and_the_mouse);
    RUN(a_driver_frame_takes_time);
    RUN(only_a_frame_that_goes_by_the_time_is_the_tests_alone);
    RUN(two_windows_have_their_own_pictures);
    RUN(focus_returns_when_a_window_closes);
    RUN(dialogs_and_answers_queue_up);
    RUN(a_closed_window_is_never_another_one);
    RUN(windows_close_and_an_app_starts_again);
    RUN(a_window_changes_its_size);
    RUN(scale_two_doubles_pixels);
    RUN(options_change_the_size);
    RUN(canvas_is_a_placeholder);
    RUN(read_needs_gpu);
    RUN(many_uploads_do_not_fill_it);
    RUN(clipboard_is_its_own);
    RUN(loaders_say_when_they_are_busy);
    RUN(fmt_on_the_root_does_not_pile_up);
    RUN(the_test_driver_settles_and_ends_the_app);   /* last: the driver stays */
    bare_quit();
    return test_report();
}
