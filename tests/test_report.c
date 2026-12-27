/* How the bare tool reads a report (tools/bare/report.c). */
#include "bare_test.h"
#include "../tools/bare/report.h"
#include "../tools/bare/spawn.h"
#include <stdlib.h>
#include <string.h>

FILE *bare_open(const char *path, const char *mode) { return fopen(path, mode); }   /* spawn_*.c has the real one */

static bool reads(const char *text, bool begun, bool done, int running, int failed) {
    char *copy = malloc(strlen(text) + 1);
    if (!copy) return false;
    BareReport r = bare_report_parse(strcpy(copy, text));
    bool same = r.begun == begun && r.done == done && r.running == running && r.failed == failed;
    bare_report_free(&r);
    return same;
}

TEST(reads_a_report) {
    CHECK(reads("", false, false, 0, 0));
    CHECK(reads("begin\ndone\n", true, true, 0, 0));
    CHECK(reads("begin\nstart 1 1 click #a\nok 1\nstart 2 4 click #b\nfail 2\n  found    done\ndone\n", true, true, 0, 1));
    CHECK(reads("begin\nstart 1 1 close\nover\n", true, false, 1, 0));
    CHECK(reads("mark window 1.5\nbegin\nstart 12\nnote done\n", true, false, 12, 0));
}

/* What a crash cut off, or the app is still writing. */
TEST(half_a_line_does_not_count) {
    CHECK(reads("begin\ndone", true, false, 0, 0));
    CHECK(reads("begin\nstart 1\nok", true, false, 1, 0));
    CHECK(reads("begin\ndone \n done\nundone\n", true, false, 0, 0));
}

TEST(no_file_is_an_empty_report) {
    BareReport r = bare_report_load("no_such_report.txt");
    CHECK(!r.text && !r.begun && !r.done);
    bare_report_print(&r, "-c", false);
    bare_report_print(&r, "-c", true);
    bare_report_running(&r, "-c");
    CHECK(!bare_report_done("no_such_report.txt"));
}

int main(void) {
    RUN(reads_a_report);
    RUN(half_a_line_does_not_count);
    RUN(no_file_is_an_empty_report);
    return test_report();
}
