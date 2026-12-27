/* report.c: the report and the app's own output (report.h). They are different files: whatever an app prints, it can't change the
 * verdict. */
#include "report.h"
#include "spawn.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TAIL_BYTES 16384
#define TAIL_LINES 20

/* The next whole line of *at, with its length; NULL at the end. A line without its \n is still being written, or a crash cut it. */
static const char *next_line(const char **at, int *length) {
    const char *start = *at, *end = strchr(start, '\n');
    if (!end) return NULL;
    *at = end + 1;
    *length = (int)(end - start);
    return start;
}

static bool is(const char *s, int length, const char *word) {
    return length == (int)strlen(word) && !memcmp(s, word, (size_t)length);
}

BareReport bare_report_parse(char *text) {
    BareReport r = { .text = text, .disk_reads = -1 };
    const char *at = text, *s;
    int n;
    while (at && !r.done && (s = next_line(&at, &n))) {
        if (is(s, n, "begin")) r.begun = true;
        else if (is(s, n, "done")) r.done = true;
        else if (is(s, n, "over")) r.over = true;
        else if (!strncmp(s, "refused ", 8)) r.refused = s + 8;
        else if (!strncmp(s, "unfinished ", 11)) r.unfinished = s + 11;
        else if (!strncmp(s, "mark window ", 12)) r.window_at = strtod(s + 12, NULL);
        else if (!strncmp(s, "mark frame ", 11)) r.frame_at = strtod(s + 11, NULL);
        else if (!strncmp(s, "disk-reads ", 11)) r.disk_reads = atol(s + 11);
        else if (is(s, n, "build debug")) r.debug = true;
        else if (is(s, n, "first cpu")) r.first_cpu = true;
        else if (!strncmp(s, "start ", 6)) r.running = atoi(s + 6);
        else if (!strncmp(s, "ok ", 3)) r.running = 0;
        else if (!strncmp(s, "fail ", 5)) r.running = 0, r.failed++;
    }
    return r;
}

BareReport bare_report_load(const char *path) {
    FILE *f = bare_open(path, "rb");
    char *text = NULL;
    size_t length = 0, room = 0;
    while (f) {
        if (length + 1 >= room) {
            char *more = realloc(text, room = room ? room * 2 : 4096);
            if (!more) break;
            text = more;
        }
        size_t got = fread(text + length, 1, room - length - 1, f);
        length += got;
        if (!got) break;
    }
    if (f) fclose(f);
    if (text) text[length] = 0;
    return bare_report_parse(text);
}

void bare_report_free(BareReport *r) {
    free(r->text);
    *r = (BareReport){ 0 };
}

bool bare_report_done(void *path) {
    BareReport r = bare_report_load(path);
    bool done = r.done;
    bare_report_free(&r);
    return done;
}

/* settings.test:3  click #save, from the line `start 1 3 click #save` */
static void print_command(const char *start, int n, const char *script) {
    int number, line, used = 0;
    if (!start || sscanf(start, "start %d %d%n", &number, &line, &used) != 2) { printf("a command\n"); return; }
    if (strcmp(script, "-c")) printf("%s:%d", script, line);
    else printf("-c");
    if (used < n) used++;
    printf("  %.*s\n", n - used, start + used);
}

void bare_report_print(const BareReport *r, const char *script, bool only_tree) {
    const char *at = r->text, *s, *start = NULL;
    int n, start_n = 0, trees = 0;
    bool failure = false, tree = false;   /* whose the indented lines are */
    while (at && (s = next_line(&at, &n))) {
        if (*s != ' ') failure = !strncmp(s, "fail ", 5), tree = is(s, n, "tree");
        if (!strncmp(s, "start ", 6)) start = s, start_n = n;
        else if (failure && !strncmp(s, "fail 0", 6)) printf("FAIL the app\n");
        else if (failure && *s != ' ') printf("FAIL "), print_command(start, start_n, script);
        else if (tree && *s != ' ' && only_tree) printf("%s", trees++ ? "\n" : "");   /* -c can have one of its own */
        else if (tree && *s != ' ') printf("TREE "), print_command(start, start_n, script);
        else if (tree && only_tree) printf("%.*s\n", n - 2, s + 2);
        else if (failure || tree) printf("%.*s\n", n, s);
        else if (!strncmp(s, "note ", 5)) printf("  %.*s\n", n, s);
    }
}

void bare_report_running(const BareReport *r, const char *script) {
    const char *at = r->text, *s, *start = NULL;
    int n, start_n = 0;
    while (r->running && at && (s = next_line(&at, &n))) if (!strncmp(s, "start ", 6)) start = s, start_n = n;
    if (start) printf("  during "), print_command(start, start_n, script);
}

void bare_print_tail(const char *path) {
    static char text[TAIL_BYTES + 1];
    FILE *f = bare_open(path, "rb");
    size_t n = 0;
    bool cut = false;   /* the first line isn't whole */
    if (f) {
        cut = !fseek(f, -TAIL_BYTES, SEEK_END);
        if (!cut) rewind(f);
        n = fread(text, 1, TAIL_BYTES, f);
        fclose(f);
    }
    while (n && (text[n - 1] == '\n' || text[n - 1] == '\r')) n--;
    if (!n) { printf("  the app printed nothing\n"); return; }
    size_t start = n;
    for (int lines = 0; start > 0; start--)
        if (text[start - 1] == '\n' && ++lines == TAIL_LINES) break;
    if (!start && cut) {   /* long lines: begin after the first \n, if there is one */
        const char *first = memchr(text, '\n', n);
        if (first) start = (size_t)(first - text) + 1;
    }
    printf("  the end of what the app printed:\n    ");
    for (size_t i = start; i < n; i++) {
        unsigned char c = (unsigned char)text[i];
        if (c == '\n') printf("\n    ");
        else if (c == '\t' || (c >= 32 && c != 127)) putchar(c);
        else if (c != '\r') putchar('?');   /* no colours or bells in the terminal */
    }
    putchar('\n');
}
