/* time.c: `bare time`, how long an app takes to its first finished frame, with no window.
 *
 * The app is started again and again, one after the other so that they don't disturb each other. Each start is measured from right before
 * it, on a clock that this tool and the app share (src/test/clock.h). The app draws one frame, says when that was finished, and ends
 * (src/test/run.h). It says only that: what a user sees comes later, and what isn't in the numbers is told below them.
 *
 * On Windows the CPU draws an app's first frame while the GPU is still starting, so there are two numbers, each from starts of its own.
 * Elsewhere the first frame is the GPU's. */
#include "timing.h"
#include "launch.h"
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define SYSTEM "windows"
#define RIGHTS "administrator rights"
#define BOTH   true    /* the CPU can draw the first frame */
#else
#define RIGHTS "root rights"
#define BOTH   false
#ifdef __APPLE__
#define SYSTEM "macos"
#else
#define SYSTEM "linux"
#endif
#endif

#define RUNS      12
#define COLD_RUNS 3
#define CPU_ROW "first finished frame (CPU)"
#define GPU_ROW "first finished frame (GPU)"

typedef struct Series {        /* the starts in which one of the two draws */
    double *window, *frame;    /* ms; NULL: it wasn't tried */
    double *faults;            /* reads from the disk, -1: unknown */
    int     n;                 /* how many count */
    bool    refused;           /* this computer has no GPU for it */
    bool    debug, first_cpu;
    char    why[400];          /* why there are none */
} Series;

static int by_size(const void *a, const void *b) {
    double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}

bool bare_time_summary(const double *ms, int n, double *median, double *low, double *high) {
    double *sorted = n > 0 ? malloc((size_t)n * sizeof *sorted) : NULL;
    if (!sorted) return false;
    memcpy(sorted, ms, (size_t)n * sizeof *sorted);
    qsort(sorted, (size_t)n, sizeof *sorted, by_size);
    *median = (sorted[(n - 1) / 2] + sorted[n / 2]) / 2;
    *low = sorted[0];
    *high = sorted[n - 1];
    free(sorted);
    return true;
}

static double median_of(const double *x, int n) {
    double median = -1, low, high;
    bare_time_summary(x, n, &median, &low, &high);
    return median;
}

static void free_series(Series *s) { free(s->window), free(s->frame), free(s->faults); }

/* The app didn't get to a finished frame, or crashed after it. */
static void say_ended(const Options *o, const BareLaunch *l) {
    const char *when = l->report.done ? "while closing, after its first frame" : "before its first frame was finished";
    if (l->end.crashed) printf("crashed  %s: %s, %s\n", o->app, l->end.why, when);
    else if (l->end.timed_out) printf("timed out  %s: killed after %g s, %s\n", o->app, o->timeout, when);
    else printf("not measured  %s: the app ended %s, with exit code %d\n", o->app, when, l->end.exit_code);
    if (l->end.timed_out && !l->report.text) printf("  is it a Bare app, built with a version that has bare time, and not with BARE_TESTABLE=OFF?\n");
    bare_print_tail(l->output);
}

/* One start. False: it stops everything, and that has been said. number: from 1; 0 doesn't count. */
static bool run_once(const Options *o, const char *exe, int number, int runs, Series *s) {
    bool count = number > 0;
    if (o->cold && count && !bare_empty_cache()) {
        printf("cold start: not measured (the system didn't empty its file cache)\n");
        return false;
    }
    BareLaunch l;
    bool ok = bare_launch(o, exe, "", 0, &l);
    const BareReport *r = &l.report;
    const char *why = r->refused ? r->refused : r->unfinished;
    if (ok && why && count) {   /* the first one could do it, so something broke: numbers of the rest would hide that */
        printf("not measured  %s: start %d of %d had no finished frame: %.*s\n", o->app, number, runs, (int)strcspn(why, "\n"), why);
        ok = false;
    } else if (ok && why) {
        s->refused = r->refused != NULL;
        snprintf(s->why, sizeof s->why, "%.*s", (int)strcspn(why, "\n"), why);
    } else if (ok && (!r->done || r->frame_at <= 0 || l.end.crashed)) {
        say_ended(o, &l);
        ok = false;
    } else if (ok && count) {
        s->window[s->n] = (r->window_at - l.end.started_at) * 1000;
        s->frame[s->n] = (r->frame_at - l.end.started_at) * 1000;
        s->faults[s->n++] = (double)r->disk_reads;
    }
    s->debug = r->debug, s->first_cpu = r->first_cpu;
    bare_launch_end(&l);
    return ok;
}

/* False: it stops everything, and that has been said. */
static bool measure(const Options *o, const char *exe, bool gpu, int runs, Series *s) {
    Options with = *o;
    with.gpu = gpu;
    s->window = calloc((size_t)runs, sizeof *s->window);
    s->frame = calloc((size_t)runs, sizeof *s->frame);
    s->faults = calloc((size_t)runs, sizeof *s->faults);
    if (!s->window || !s->frame || !s->faults) { refuse("out of memory", ""); return false; }
    /* The first start doesn't count: it brings the files into the system's cache, and the graphics driver writes its shader cache into
     * the new home. Without that every start would be the first one on this computer. */
    for (int i = 0; i <= runs && !*s->why; i++)
        if (!run_once(&with, exe, i, runs, s)) return false;
    return true;
}

/* Even with everything in memory a start on the GPU can wait for the disk: on Windows Direct3D makes small files of its shader cache
 * (D3DSCache, *.dxcache-shm) again each time, which is 2 reads. A few are therefore still a warm start, but the number is always told. */
#define WARM_READS 4

void bare_time_state(bool cold, double reads, char *out, size_t cap) {
    const char *is = cold ? "cold" : reads <= WARM_READS ? "warm" : "partly cached";
    if (reads < 0) snprintf(out, cap, "%s", cold ? "cold (disk reads unknown)" : "cache state unknown");
    else if (reads == 0 && !cold) snprintf(out, cap, "%s", is);
    else snprintf(out, cap, "%s (%g disk read%s)", is, reads, reads == 1 ? "" : "s");
}

static void print_row(const char *name, const double *ms, int n) {   /* without the end of the line */
    double median = 0, low = 0, high = 0;
    bare_time_summary(ms, n, &median, &low, &high);
    printf("  %-26s%6.0f ms   (%.0f-%.0f)", name, median, low, high);
}

static void print_frame(const Options *o, const char *name, const Series *s, const char *mark) {
    char state[64];
    double reads = median_of(s->faults, s->n);
    for (int i = 0; i < s->n; i++) if (s->faults[i] < 0) reads = -1;
    bare_time_state(o->cold, reads, state, sizeof state);
    print_row(name, s->frame, s->n);
    printf("   %s%s\n", state, mark);
}

static void print_head(const Options *o, const Series *cpu, const Series *gpu, int runs) {
    const char *name = o->app;
    for (const char *c = name; *c; c++) if ((*c == '/' || *c == '\\') && c[1]) name = c + 1;
    int length = (int)strlen(name);
    if (length > 4 && !strcmp(name + length - 4, ".exe")) length -= 4;
    printf("startup  %.*s  %s  " SYSTEM "  %d run%s\n", length, name, cpu->debug || gpu->debug ? "debug" : "release", runs, runs == 1 ? "" : "s");
}

/* --max is about what users get, or about the one that was asked for. */
static int check_max(const Options *o, const Series *real, const char *row) {
    if (o->max <= 0) return PASSED;
    if (!real->n) {
        printf("not measured  --max %g ms is about the %s\n", o->max, row);
        return COULD_NOT_RUN;
    }
    double ms = median_of(real->frame, real->n);
    bool over = ms > o->max;
    printf("%s  %s: %.*f ms, --max %g ms\n", over ? "failed" : "passed", row, over && ms - o->max < 1 ? 3 : 0, ms, o->max);
    return over ? FAILED : PASSED;
}

static int report(const Options *o, const Series *cpu, const Series *gpu, int runs) {
    if (!cpu->n && !gpu->n) {
        if (cpu->frame) printf("  %-26s  not measured: %s\n", CPU_ROW, cpu->why);
        if (gpu->frame) printf("  %-26s  not measured: %s\n", GPU_ROW, gpu->why);
        return COULD_NOT_RUN;
    }
    bool first_cpu = (cpu->n && cpu->first_cpu) || (!cpu->frame && gpu->first_cpu);   /* what users get. One with a canvas has no CPU frame */
    bool real_cpu = o->cpu || (!o->gpu && first_cpu);
    print_head(o, cpu, gpu, runs);
    const Series *start = cpu->n ? cpu : gpu;
    print_row("bare_window called", start->window, start->n);
    printf("\n");
    if (cpu->n) print_frame(o, CPU_ROW, cpu, gpu->refused && !real_cpu ? "   not what users get here" : "");
    else if (cpu->frame) printf("  %-26s  not measured: %s\n", CPU_ROW, cpu->why);
    if (gpu->n) print_frame(o, GPU_ROW, gpu, "");
    else if (gpu->frame) printf("  %-26s  not measured: %s\n", GPU_ROW, gpu->why);
    if (cpu->n && gpu->n) printf("the CPU and GPU times are from separate runs. In a normal start both work at once\n");
    if (cpu->n && gpu->n && !first_cpu) printf("the first frame of this app is the GPU's\n");
    if (o->cpu && !BOTH) printf("users of this system get the GPU's frame, and this is only what the CPU takes\n");
    if (cpu->debug || gpu->debug) printf("Debug build: slower than what users get\n");
    printf("not measured: starting the system's window support, creating a window, the compositor, the monitor, "
           "and the last run's picture that a window can show until then\n");
    if (o->cold) printf("cold start: the system's file cache was emptied before each run, the graphics driver's shader cache was not\n");
    else printf("cold start: not measured (needs --cold with " RIGHTS ")\n");
    return check_max(o, real_cpu ? cpu : gpu, real_cpu ? CPU_ROW : GPU_ROW);
}

int bare_measure(const Options *o) {
    char *exe = bare_find_app(o->app);
    if (!exe) return COULD_NOT_RUN;
    if (o->cold && !bare_may_empty_cache()) {
        printf("cold start: not measured (needs " RIGHTS ")\n");
        free(exe);
        return COULD_NOT_RUN;
    }
    int runs = o->runs ? o->runs : o->cold ? COLD_RUNS : RUNS;
    Options with = *o;
    Series cpu = { 0 }, gpu = { 0 };
    bare_hold_stop();   /* around all of them: Ctrl+C ends the whole thing */
    char folder[4096] = "", *home = NULL;
    bool ok = true;
    if (!o->keep_profile) {
        if (!bare_make_folder(folder, (int)sizeof folder)) *folder = 0;
        with.home = home = join(folder, "/home");
        ok = *folder && bare_new_home(home);
        if (!ok) refuse("can't make a temporary folder", "");
    }
    if (ok && (o->cpu || (BOTH && !o->gpu))) ok = measure(&with, exe, false, runs, &cpu);
    if (ok && !o->cpu) ok = measure(&with, exe, true, runs, &gpu);
    if (ok && !o->gpu && gpu.refused && !cpu.frame) ok = measure(&with, exe, false, runs, &cpu);
    if (*folder && !bare_delete_folder(folder)) fprintf(stderr, "bare: couldn't delete the test's folder %s\n", folder);
    bare_release_stop();
    free(home);
    int verdict = ok ? report(o, &cpu, &gpu, runs) : COULD_NOT_RUN;
    bare_say_left_out();
    free_series(&cpu), free_series(&gpu);
    free(exe);
    return verdict;
}
