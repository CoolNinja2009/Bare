/* script.c: see script.h. It cuts a script into commands, which command.c reads, and says what to write instead of a wrong one. */
#include "script.h"
#include "read.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- what to write instead ------------------------------------------------------ */

static void free_target(BareTarget *t) {
    for (BareTarget *in = t->in, *next; in; in = next) { next = in->in; free(in); }
    t->in = NULL;
}
static void free_command(BareCommand *c) {
    free((void *)c->source);
    free((void *)c->text);
    free_target(&c->target);
    free_target(&c->to);
}

static bool read_one(BareRead *r, BareCommand *c, const char *s, const char *end) {
    memset(r, 0, sizeof *r);
    memset(c, 0, sizeof *c);
    r->begin = r->at = s;
    r->end = end;
    if (bare__read_command(r, c)) return true;
    free_command(c);
    return false;
}

#define SUGGESTED 160       /* a longer line isn't shown */

/* The command with this repair, and with those that it needs after it: only what is a correct command is suggested. */
static bool mend(const BareRead *r, int which, int depth, char *out) {
    const BareRepair *f = &r->repair[which];
    size_t before = (size_t)(f->from - r->begin), n = strlen(f->text), after = (size_t)(r->end - f->to);
    if (before + n + after >= SUGGESTED) return false;
    char text[SUGGESTED];
    memcpy(text, r->begin, before);
    memcpy(text + before, f->text, n);
    memcpy(text + before + n, f->to, after);
    n += before + after;
    const char *next, *end = bare__command_end(text, text + n, &next);
    if (next != text + n) return false;
    while (n && (text[n - 1] == ' ' || text[n - 1] == '\t')) n--;
    if (end > text + n) end = text + n;
    BareRead again;
    BareCommand c;
    if (read_one(&again, &c, text, end)) {
        free_command(&c);
        memcpy(out, text, n);
        out[n] = 0;
        return true;
    }
    for (int i = 0; depth < 5 && i < again.repairs; i++) if (mend(&again, i, depth + 1, out)) return true;
    return false;
}

static void explain(const BareRead *r, char *out, size_t size) {
    char mended[2][SUGGESTED];
    const char *write[2];
    int n = 0;
    for (int i = 0; i < r->repairs; i++) {
        if (r->also && i == 1) {   /* press: the key if it is one, else an example of one */
            if (n) break;
            write[n++] = r->also;
        }
        if (n < 2 && mend(r, i, 0, mended[i])) write[n++] = mended[i];
    }
    if (n == 2 && !strcmp(write[0], write[1])) n = 1;
    size_t room = size - strlen(r->message) - 24;
    if (n == 2 && strlen(write[0]) + strlen(write[1]) > room) n = 1;
    if (n && strlen(write[0]) > room) n = 0;
    if (n && r->lead) snprintf(out, size, "%s. %s: %s", r->message, r->lead, write[0]);
    else if (n == 2) snprintf(out, size, "%s. Did you mean: %s, or %s?", r->message, write[0], write[1]);
    else if (n) snprintf(out, size, "%s. Did you mean: %s?", r->message, write[0]);
    else snprintf(out, size, "%s%s%s", r->message, r->example ? ". For example: " : "", r->example ? r->example : "");
}

/* ---- the script ------------------------------------------------------------------- */

void bare__script_free(BareScript *s) {
    for (int i = 0; i < s->count; i++) free_command(&s->at[i]);
    free(s->at);
    s->at = NULL;
    s->count = 0;
}

static bool fail(BareScript *s, int line, const char *message) {
    bare__script_free(s);
    snprintf(s->error, sizeof s->error, "%s", message);
    s->error_line = line;
    return false;
}

/* NULL: the bytes of this line can be read. */
static const char *bad_line(const char *s, const char *end, char *buf, size_t size) {
    if (end - s > BARE_SCRIPT_LINE) {
        snprintf(buf, size, "this line has more than %d bytes: put its commands on several lines", BARE_SCRIPT_LINE);
        return buf;
    }
    for (uint32_t c = 0; s < end;) {
        int n = bare__utf8_read(s, end, &c);
        if (!n) return "this line isn't UTF-8: save the script as UTF-8";
        if (!c) return "there is a NUL byte in this line: save the script as UTF-8 text";
        if ((c < 0x20 && c != '\t') || (c >= 0x7F && c < 0xA0)) {
            snprintf(buf, size, "there is a control character in this line. In quotes it's written as %s%02x",
                     c < 0x80 ? "\\x" : "\\xc2\\x", (unsigned)c);
            return buf;
        }
        s += n;
    }
    return NULL;
}

static bool add_command(BareScript *out, int *room, const char *s, const char *end, int line) {
    char message[96];
    if (out->count && out->at[out->count - 1].kind == BARE_CMD_EXPECT_EXIT)
        return fail(out, out->at[out->count - 1].line, "expect exit must be the last command: after it the app isn't there any "
                                                       "more");
    if (out->count == BARE_SCRIPT_COMMANDS) {
        snprintf(message, sizeof message, "a script can have %d commands: split it into several scripts", BARE_SCRIPT_COMMANDS);
        return fail(out, line, message);
    }
    if (out->count == *room) {
        int more = *room ? *room * 2 : 16;
        BareCommand *at = realloc(out->at, (size_t)more * sizeof *at);
        if (!at) return fail(out, line, "out of memory");
        out->at = at;
        *room = more;
    }
    BareRead r;
    BareCommand *c = &out->at[out->count];
    if (!read_one(&r, c, s, end)) {
        char error[sizeof out->error];
        explain(&r, error, sizeof error);
        return fail(out, line, error);
    }
    size_t n = (size_t)(end - s);
    char *source = malloc(n + 1);
    if (!source) {
        free_command(c);
        return fail(out, line, "out of memory");
    }
    memcpy(source, s, n);
    source[n] = 0;
    c->source = source;
    c->line = line;
    out->count++;
    return true;
}

bool bare__script_parse(const char *text, size_t size, BareScript *out) {
    memset(out, 0, sizeof *out);
    char buf[128];
    if (!text) size = 0;
    if (size > BARE_SCRIPT_BYTES) {
        snprintf(buf, sizeof buf, "a script can have %d bytes: split it into several scripts", BARE_SCRIPT_BYTES);
        return fail(out, 1, buf);
    }
    if (size >= 2 && (!memcmp(text, "\xFF\xFE", 2) || !memcmp(text, "\xFE\xFF", 2)))
        return fail(out, 1, "this script is UTF-16: save it as UTF-8");
    if (size >= 3 && !memcmp(text, "\xEF\xBB\xBF", 3)) text += 3, size -= 3;
    int room = 0, line = 1;
    for (const char *s = text, *all = size ? text + size : text; s && s < all; line++) {
        const char *newline = memchr(s, '\n', (size_t)(all - s)), *end = newline ? newline : all;
        const char *next_line = newline ? newline + 1 : all;
        if (end > s && end[-1] == '\r') end--;
        const char *bad = bad_line(s, end, buf, sizeof buf);
        if (bad) return fail(out, line, bad);
        while (s < end) {
            const char *next, *stop = bare__command_end(s, end, &next);
            while (s < stop && (*s == ' ' || *s == '\t')) s++;
            while (stop > s && (stop[-1] == ' ' || stop[-1] == '\t')) stop--;
            if (s < stop && !add_command(out, &room, s, stop, line)) return false;
            s = next;
        }
        s = next_line;
    }
    return true;
}
