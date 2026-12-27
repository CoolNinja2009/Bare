/* bare time (tools/bare/time.c): its arithmetic, and what it reads of a report. No clock is asked here: a speed is no test. */
#include "bare_test.h"
#include "../tools/bare/report.h"
#include "../tools/bare/timing.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

static bool sums(const double *ms, int n, double median, double low, double high) {
    double m = -1, l = -1, h = -1;
    return bare_time_summary(ms, n, &m, &l, &h) && fabs(m - median) < 1e-9 && fabs(l - low) < 1e-9 && fabs(h - high) < 1e-9;
}

TEST(median_and_range) {
    CHECK(sums((double[]){ 5 }, 1, 5, 5, 5));
    CHECK(sums((double[]){ 30, 10, 20 }, 3, 20, 10, 30));
    CHECK(sums((double[]){ 40, 10, 20, 31 }, 4, 25.5, 10, 40));
    CHECK(sums((double[]){ 2, 2, 1, 2 }, 4, 2, 1, 2));
}

TEST(the_runs_stay_in_order) {
    double ms[] = { 3, 1, 2 };
    CHECK(sums(ms, 3, 2, 1, 3));
    CHECK(ms[0] == 3 && ms[1] == 1 && ms[2] == 2);
}

TEST(no_runs_no_median) {
    double m = 7, l = 7, h = 7;
    CHECK(!bare_time_summary(NULL, 0, &m, &l, &h));
    CHECK(m == 7 && l == 7 && h == 7);
}

static bool states(bool cold, double reads, const char *want) {
    char text[64];
    bare_time_state(cold, reads, text, sizeof text);
    if (strcmp(text, want)) printf("       %g: %s\n", reads, text);
    return !strcmp(text, want);
}

TEST(what_the_disk_reads_mean) {
    CHECK(states(false, 0, "warm"));
    CHECK(states(false, 1, "warm (1 disk read)"));
    CHECK(states(false, 2, "warm (2 disk reads)"));
    CHECK(states(false, 4, "warm (4 disk reads)"));
    CHECK(states(false, 4.5, "partly cached (4.5 disk reads)"));
    CHECK(states(false, 300, "partly cached (300 disk reads)"));
    CHECK(states(false, -1, "cache state unknown"));
    CHECK(states(true, 300, "cold (300 disk reads)"));
    CHECK(states(true, 0, "cold (0 disk reads)"));
    CHECK(states(true, -1, "cold (disk reads unknown)"));
}

static BareReport read_text(const char *text) {
    char *copy = malloc(strlen(text) + 1);
    return bare_report_parse(copy ? strcpy(copy, text) : NULL);
}

TEST(marks_of_a_report) {
    BareReport r = read_text("build debug\nfirst cpu\nmark window 12.250000\nmark frame 1234567.500001\ndisk-reads 4\ndone\n");
    CHECK(r.window_at == 12.25 && fabs(r.frame_at - 1234567.500001) < 1e-6);
    CHECK(r.disk_reads == 4);
    CHECK(r.debug && r.first_cpu && r.done && !r.unfinished);
    bare_report_free(&r);
    r = read_text("build release\nfirst gpu\nmark window 1.0\nunfinished it has a canvas\ndone\n");
    CHECK(r.window_at == 1 && r.frame_at == 0 && !r.debug && !r.first_cpu);
    CHECK(r.unfinished && !strncmp(r.unfinished, "it has a canvas\n", 16));
    bare_report_free(&r);
    r = read_text("mark window 1.0\nmark frame 1.");   /* a crash cut it */
    CHECK(r.frame_at == 0 && r.disk_reads == -1);
    bare_report_free(&r);
}

int main(void) {
    RUN(median_and_range);
    RUN(the_runs_stay_in_order);
    RUN(no_runs_no_median);
    RUN(what_the_disk_reads_mean);
    RUN(marks_of_a_report);
    return test_report();
}
