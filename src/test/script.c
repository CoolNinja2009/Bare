/* script.c: see script.h. It cuts a script into commands, which command.c reads. */
#include "script.h"
#include "read.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void bare__script_free(BareScript *s) {
    for (int i = 0; i < s->count; i++) bare__free_command(&s->at[i]);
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

static bool add_command(BareScript *out, int *room, const char *s, const char *end, const char *comment, const char *whole, const char *whole_end,
                        int line) {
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
    if (!bare__read_command(&r, c, s, end, comment)) {
        char error[sizeof out->error];
        bare__suggest(&r, whole, whole_end, error, sizeof error);
        return fail(out, line, error);
    }
    size_t n = (size_t)(end - s);
    char *source = malloc(n + 1);
    if (!source) {
        bare__free_command(c);
        return fail(out, line, "out of memory");
    }
    memcpy(source, s, n);
    source[n] = 0;
    c->source = source;
    c->line = line;
    out->count++;
    return true;
}

bool bare__script_parse(const char *text, size_t size, bool one_line, BareScript *out) {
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
        const char *start = s;
        while (s < end) {
            const char *next, *stop = bare__command_end(s, end, &next), *comment = stop < end && *stop == '#' ? end : NULL;
            if (comment && one_line && memchr(stop, ';', (size_t)(end - stop)))
                return fail(out, line, "a comment runs to the end of the line, also over a ; and the commands after it: leave it out");
            while (s < stop && (*s == ' ' || *s == '\t')) s++;
            while (stop > s && (stop[-1] == ' ' || stop[-1] == '\t')) stop--;
            if (s < stop && !add_command(out, &room, s, stop, comment, start, end, line)) return false;
            s = next;
        }
        s = next_line;
    }
    return true;
}
