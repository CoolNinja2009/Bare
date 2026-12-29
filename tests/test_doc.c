/* Documents and the editor (M7.5), headless.
 *
 * The document tests drive BareDoc directly (no context); the editor tests
 * use a fake monospace font: at size 10 every character is 5 px wide and a
 * line (line height 1.5) is 15 px tall. */
#define _CRT_SECURE_NO_WARNINGS   /* MSVC: plain fopen / sprintf are fine in a test */
#include "bare_test.h"
#include "bare.h"
#include "bare/bare_core.h"
#include "doc.h"
#include "edit.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool text_is(BareDoc *d, const char *want) {
    int n;
    const char *s = bare_doc_text(d, &n);
    if ((int)strlen(want) == n && !memcmp(s, want, (size_t)n)) return true;
    printf("       got: \"%.*s\"\n", n, s);
    return false;
}

static BareDoc *doc_of(const char *s) {
    BareDoc *d = bare_doc_create();
    bare_doc_set_text(d, s, -1);
    return d;
}

static BareDocCmd cmd(BareDoc *d) {
    BareDocCmd c;
    memset(&c, 0, sizeof c);
    c.ctx = bare_ctx_current();
    c.doc = d;
    c.tab_size = 4;
    c.auto_close = "()[]{}\"\"";
    return c;
}

static void typ(BareDoc *d, const char *s) {
    BareDocCmd c = cmd(d);
    bare__doc_type(&c, s, (int)strlen(s));
}

static void run(BareDoc *d, BareEditAction a) {
    BareDocCmd c = cmd(d);
    c.comment = "// ";
    bare__doc_run(&c, a, false);
}

static BareTextPos P(int line, int col) { return (BareTextPos){ line, col }; }

/* ---- documents ---------------------------------------------------------------------- */

TEST(lines_load_and_save_with_their_endings) {
    const char *path = "test_doc_crlf.txt";
    FILE *f = fopen(path, "wb");
    CHECK(f);
    fwrite("\xEF\xBB\xBF" "one\r\ntwo\r\n", 1, 13, f);
    fclose(f);
    BareDoc *d = bare_doc_load(path);
    CHECK(d);
    CHECK(bare_doc_lines(d) == 3);
    CHECK(bare_doc_crlf(d));
    CHECK(text_is(d, "one\ntwo\n"));
    CHECK(!bare_doc_modified(d));
    bare_doc_select(d, P(1, 3), P(1, 3));
    bare_doc_insert(d, "!");
    CHECK(bare_doc_modified(d));
    CHECK(bare_doc_save(d, path));
    CHECK(!bare_doc_modified(d));
    f = fopen(path, "rb");
    char buf[64];
    size_t n = fread(buf, 1, sizeof buf, f);
    fclose(f);
    CHECK(n == 14 && !memcmp(buf, "\xEF\xBB\xBF" "one\r\ntwo!\r\n", 14));
    bare_doc_free(d);
    remove(path);
    CHECK(bare_doc_load("no such file.txt") == NULL);
}

TEST(changes_move_every_selection_and_undo_restores_them) {
    BareDoc *d = doc_of("alpha\nbeta\ngamma");
    bare_doc_select(d, P(2, 2), P(2, 2));
    bare__doc_insert(d, P(0, 5), "X\nY", 3);
    CHECK(text_is(d, "alphaX\nY\nbeta\ngamma"));
    CHECK(bare_doc_caret(d).line == 3 && bare_doc_caret(d).col == 2);
    bare__doc_delete(d, P(0, 3), P(2, 1));
    CHECK(text_is(d, "alpeta\ngamma"));
    CHECK(bare_doc_caret(d).line == 1 && bare_doc_caret(d).col == 2);
    CHECK(bare_doc_undo(d));
    CHECK(text_is(d, "alphaX\nY\nbeta\ngamma"));
    CHECK(bare_doc_undo(d));
    CHECK(text_is(d, "alpha\nbeta\ngamma"));
    CHECK(!bare_doc_modified(d));
    CHECK(!bare_doc_undo(d));
    CHECK(bare_doc_redo(d) && bare_doc_redo(d));
    CHECK(text_is(d, "alpeta\ngamma"));
    CHECK(!bare_doc_redo(d));
    bare_doc_free(d);
}

TEST(typing_runs_undo_a_word_at_a_time) {
    BareDoc *d = doc_of("");
    typ(d, "h"); typ(d, "i"); typ(d, " "); typ(d, "y"); typ(d, "o");
    CHECK(text_is(d, "hi yo"));
    bare_doc_undo(d);
    CHECK(text_is(d, "hi "));
    bare_doc_undo(d);
    CHECK(text_is(d, ""));
    bare_doc_free(d);
}

TEST(pairs_close_wrap_and_are_typed_over) {
    BareDoc *d = doc_of("x");
    bare_doc_select(d, P(0, 1), P(0, 1));
    typ(d, "(");
    CHECK(text_is(d, "x()"));
    typ(d, "a"); typ(d, ")");
    CHECK(text_is(d, "x(a)"));
    CHECK(bare_doc_caret(d).col == 4);
    bare_doc_select(d, P(0, 0), P(0, 1));
    typ(d, "[");
    CHECK(text_is(d, "[x](a)"));
    int n;
    CHECK(!strcmp(bare_doc_selected(d, &n), "x"));
    bare_doc_select(d, P(0, 3), P(0, 3));
    typ(d, "{");
    run(d, BARE_EDIT_BACKSPACE);   /* {|} goes as a pair */
    CHECK(text_is(d, "[x](a)"));
    bare_doc_free(d);
}

TEST(enter_keeps_the_indentation_and_opens_braces) {
    BareDoc *d = doc_of("    if (x) {}");
    bare_doc_select(d, P(0, 12), P(0, 12));
    run(d, BARE_EDIT_ENTER);
    CHECK(text_is(d, "    if (x) {\n    \t\n    }"));
    CHECK(bare_doc_caret(d).line == 1 && bare_doc_caret(d).col == 5);
    bare_doc_free(d);
}

TEST(carets_type_together_and_select_next_matches) {
    BareDoc *d = doc_of("foo bar foo\nfoo");
    bare_doc_select(d, P(0, 1), P(0, 1));
    run(d, BARE_EDIT_SELECT_NEXT_MATCH);   /* the word under the caret */
    CHECK(bare_doc_selections(d) == 1);
    run(d, BARE_EDIT_SELECT_NEXT_MATCH);
    run(d, BARE_EDIT_SELECT_NEXT_MATCH);
    CHECK(bare_doc_selections(d) == 3);
    typ(d, "q");
    CHECK(text_is(d, "q bar q\nq"));
    run(d, BARE_EDIT_BLUR);   /* back to one caret */
    CHECK(bare_doc_selections(d) == 1);
    bare_doc_undo(d);
    CHECK(text_is(d, "foo bar foo\nfoo"));
    CHECK(bare_doc_selections(d) == 3);
    run(d, BARE_EDIT_SELECT_ALL_MATCHES);
    CHECK(bare_doc_selections(d) == 3);
    bare_doc_free(d);
}

TEST(line_commands) {
    BareDoc *d = doc_of("a\nb\nc");
    bare_doc_select(d, P(1, 0), P(1, 0));
    run(d, BARE_EDIT_MOVE_LINE_UP);
    CHECK(text_is(d, "b\na\nc"));
    CHECK(bare_doc_caret(d).line == 0);
    run(d, BARE_EDIT_MOVE_LINE_DOWN);
    run(d, BARE_EDIT_MOVE_LINE_DOWN);
    CHECK(text_is(d, "a\nc\nb"));
    CHECK(bare_doc_caret(d).line == 2);
    run(d, BARE_EDIT_COPY_LINE_DOWN);
    CHECK(text_is(d, "a\nc\nb\nb"));
    CHECK(bare_doc_caret(d).line == 3);
    run(d, BARE_EDIT_DELETE_LINE);
    CHECK(text_is(d, "a\nc\nb"));
    bare_doc_select(d, P(0, 0), P(1, 1));
    run(d, BARE_EDIT_COMMENT);
    CHECK(text_is(d, "// a\n// c\nb"));
    run(d, BARE_EDIT_COMMENT);
    CHECK(text_is(d, "a\nc\nb"));
    run(d, BARE_EDIT_TAB);   /* a selection over lines indents them */
    CHECK(text_is(d, "\ta\n\tc\nb"));
    run(d, BARE_EDIT_OUTDENT);
    CHECK(text_is(d, "a\nc\nb"));
    bare_doc_select(d, P(2, 0), P(2, 0));
    run(d, BARE_EDIT_SELECT_LINE);
    int n;
    CHECK(!strcmp(bare_doc_selected(d, &n), "b"));
    bare_doc_free(d);
}

TEST(paste_gives_each_caret_a_line) {
    BareDoc *d = doc_of("x\ny");
    bare__doc_command(d, BARE_EDIT_NONE, false);
    BareDocCmd c = cmd(d);
    bare_doc_select(d, P(0, 1), P(0, 1));
    bare__grow(&d->alloc, (void **)&d->sels, &d->sel_cap, 2, sizeof *d->sels);
    memset(&d->sels[1], 0, sizeof d->sels[1]);
    d->sels[1].anchor = d->sels[1].caret = P(1, 1);
    d->sel_count = 2;
    bare__doc_paste(&c, "1\r\n2", false);
    CHECK(text_is(d, "x1\ny2"));
    bare__doc_paste(&c, "-", false);
    CHECK(text_is(d, "x1-\ny2-"));
    bare_doc_free(d);
}

TEST(find_matches_case_and_whole_words) {
    BareDoc *d = doc_of("Cat cat\ncatalog cat");
    BareTextPos a, b;
    CHECK(bare_doc_find(d, "cat", 0, P(0, 0), &a, &b) && a.line == 0 && a.col == 0);
    CHECK(bare_doc_find(d, "cat", BARE_FIND_CASE, P(0, 0), &a, &b) && a.col == 4);
    CHECK(bare_doc_find(d, "cat", BARE_FIND_WORD | BARE_FIND_CASE, P(0, 5), &a, &b) && a.line == 1 && a.col == 8);
    CHECK(!bare_doc_find(d, "dog", 0, P(0, 0), &a, &b));
    bare_doc_free(d);
}

TEST(a_million_lines_load_as_one_block) {
    int lines = 1000000;
    char *s = malloc((size_t)lines * 8);
    CHECK(s);
    int k = 0;
    for (int i = 0; i < lines; i++) k += sprintf(s + k, "%06d\n", i % 1000000);
    BareDoc *d = bare_doc_create();
    bare_doc_set_text(d, s, k);
    free(s);
    CHECK(bare_doc_lines(d) == lines + 1);
    int n;
    const char *l = bare_doc_line(d, 777777, &n);
    CHECK(n == 6 && !memcmp(l, "777777", 6));
    CHECK(d->lines[777777].cap == 0);   /* still in the loaded block */
    bare_doc_select(d, P(777777, 6), P(777777, 6));
    bare_doc_insert(d, "!");
    l = bare_doc_line(d, 777777, &n);
    CHECK(n == 7 && l[6] == '!' && d->lines[777777].cap > 0);
    bare_doc_free(d);
}

/* ---- hooks for apps: watcher, saved state, BOM, finder ----------------------------------- */

typedef struct Seen { BareDocChange c[16]; int n; } Seen;
static void watcher(void *user, const BareDocChange *c) {
    Seen *s = user;
    if (s->n < 16) s->c[s->n++] = *c;
}
static bool change_is(const Seen *s, int i, BareTextPos start, BareTextPos old_end, BareTextPos new_end,
                      size_t old_bytes, size_t new_bytes, bool reset) {
    if (i >= s->n) { printf("       no change %d (%d seen)\n", i, s->n); return false; }
    const BareDocChange *c = &s->c[i];
    bool ok = !bare__pos_cmp(c->start, start) && !bare__pos_cmp(c->old_end, old_end) &&
              !bare__pos_cmp(c->new_end, new_end) && c->old_bytes == old_bytes && c->new_bytes == new_bytes &&
              c->reset == reset;
    if (!ok)
        printf("       change %d: %d:%d %d:%d %d:%d %d %d %d\n", i, c->start.line, c->start.col, c->old_end.line,
               c->old_end.col, c->new_end.line, c->new_end.col, (int)c->old_bytes, (int)c->new_bytes, c->reset);
    return ok;
}

TEST(the_watcher_sees_every_change) {
    BareDoc *d = doc_of("alpha\nbeta\ngamma");
    Seen s;
    memset(&s, 0, sizeof s);
    bare_doc_watch(d, watcher, &s);
    bare__doc_insert(d, P(0, 2), "XY", 2);                       /* in a line */
    CHECK(change_is(&s, 0, P(0, 2), P(0, 2), P(0, 4), 0, 2, false));
    bare__doc_insert(d, P(1, 1), "1\n22\n3", 6);                 /* with line breaks */
    CHECK(change_is(&s, 1, P(1, 1), P(1, 1), P(3, 1), 0, 6, false));
    CHECK(text_is(d, "alXYpha\nb1\n22\n3eta\ngamma"));
    bare__doc_delete(d, P(0, 5), P(2, 1));                       /* "ha\nb1\n2" */
    CHECK(change_is(&s, 2, P(0, 5), P(2, 1), P(0, 5), 7, 0, false));
    CHECK(text_is(d, "alXYp2\n3eta\ngamma"));
    CHECK(bare_doc_undo(d));
    CHECK(change_is(&s, 3, P(0, 5), P(0, 5), P(2, 1), 0, 7, false));
    CHECK(bare_doc_redo(d));
    CHECK(change_is(&s, 4, P(0, 5), P(2, 1), P(0, 5), 7, 0, false));
    bare_doc_set_text(d, "x\ny", -1);                            /* 17 bytes became 3 */
    CHECK(change_is(&s, 5, P(0, 0), P(2, 5), P(1, 1), 17, 3, true));
    CHECK(s.n == 6);
    bare_doc_watch(d, NULL, NULL);
    bare__doc_insert(d, P(0, 0), "-", 1);
    CHECK(s.n == 6);
    bare_doc_free(d);
}

TEST(mark_saved_and_the_byte_order_mark) {
    BareDoc *d = doc_of("abc");
    CHECK(!bare_doc_bom(d));
    bare_doc_set_text(d, "\xEF\xBB\xBF" "hi", -1);
    CHECK(bare_doc_bom(d) && text_is(d, "hi") && !bare_doc_modified(d));
    bare_doc_set_bom(d, false);                                  /* saving would change the file */
    CHECK(!bare_doc_bom(d) && bare_doc_modified(d));
    bare_doc_mark_saved(d);
    CHECK(!bare_doc_modified(d));
    typ(d, "x");
    CHECK(bare_doc_modified(d));
    bare_doc_mark_saved(d);
    CHECK(!bare_doc_modified(d));
    typ(d, "y");                                                 /* a new undo step, not a part of "x" */
    CHECK(text_is(d, "xyhi") && bare_doc_modified(d));
    CHECK(bare_doc_undo(d));
    CHECK(text_is(d, "xhi") && !bare_doc_modified(d));
    CHECK(bare_doc_undo(d));
    CHECK(text_is(d, "hi") && bare_doc_modified(d));
    CHECK(bare_doc_redo(d));
    CHECK(!bare_doc_modified(d));
    bare_doc_set_bom(d, true);
    CHECK(bare_doc_bom(d) && bare_doc_modified(d));
    bare_doc_free(d);
}

/* A stub finder: the query "[0-9]+" finds runs of digits, a query with "(" is not valid, "$0" in the
 * replacement puts the match in. */
static bool digit(char c) { return c >= '0' && c <= '9'; }
static const char *stub_prepare(void *user, const char *query, int flags) {
    (void)user; (void)flags;
    return strchr(query, '(') ? "Missing ) at 1" : NULL;
}
static bool stub_match(void *user, const char *s, int len, int from, int *start, int *end) {
    (void)user;
    for (int i = from; i < len; i++) {
        if (!digit(s[i])) continue;
        int j = i;
        while (j < len && digit(s[j])) j++;
        *start = i;
        *end = j;
        return true;
    }
    return false;
}
static int stub_replace(void *user, const char *s, int len, int start, int end, const char *with, char *out,
                        int cap) {
    (void)user; (void)len;
    int k = 0;
    for (const char *p = with; *p; p++) {
        if (p[0] == '$' && p[1] == '0') {
            for (int i = start; i < end; i++, k++) if (k < cap) out[k] = s[i];
            p++;
        } else {
            if (k < cap) out[k] = *p;
            k++;
        }
    }
    return k;
}
static const BareFinder stub = { NULL, stub_prepare, stub_match, stub_replace };

TEST(a_finder_finds_and_replaces_without_a_frame) {
    BareDoc *d = doc_of("a1 b22 c333\nno digits\n4444x");
    BareDocView *v = &d->view;
    strcpy(v->query, "[0-9]+");
    v->find_flags = BARE_FIND_REGEX;
    bare__doc_find_all(d, &stub);
    CHECK(v->match_count == 4 && !v->find_error[0]);
    CHECK(v->match_count == 4 && v->matches[0].len == 1 && v->matches[1].len == 2 && v->matches[2].len == 3 &&
          v->matches[3].len == 4 && v->matches[3].line == 2 && v->matches[3].col == 0);
    strcpy(v->query, "(");                                       /* not valid: the finder's reason */
    bare__doc_find_all(d, &stub);
    CHECK(v->match_count == 0 && !strcmp(v->find_error, "Missing ) at 1"));
    strcpy(v->query, "[0-9]+");
    strcpy(v->replace, "<$0>");
    bare_doc_select(d, P(0, 4), P(0, 6));                        /* "22" */
    CHECK(bare__doc_replace_one(d, &stub));
    CHECK(text_is(d, "a1 b<22> c333\nno digits\n4444x"));
    CHECK(bare__doc_replace_all(d, &stub) == 4);                 /* the group put in each one */
    CHECK(text_is(d, "a<1> b<<22>> c<333>\nno digits\n<4444>x"));
    CHECK(bare_doc_undo(d));                                     /* one step */
    CHECK(text_is(d, "a1 b<22> c333\nno digits\n4444x"));
    v->find_flags = 0;                                           /* the toggle off: plain text, as before */
    strcpy(v->query, "<22>");
    bare__doc_find_all(d, &stub);
    CHECK(v->match_count == 1 && v->matches[0].col == 4 && v->matches[0].len == 4);
    bare_doc_free(d);
}

/* A finder that records the flags of each prepare, refuses "$" with a digit other than 0 (a group that the
 * pattern does not have), and reports a search that "stopped" when slow is set. */
static int seen_flags;
static bool slow, bad_group;
static const char *rec_prepare(void *user, const char *query, int flags) {
    seen_flags = flags;
    if (flags & BARE_FIND_REPLACING) bad_group = false;
    return stub_prepare(user, query, flags);
}
static int rec_replace(void *user, const char *s, int len, int start, int end, const char *with, char *out, int cap) {
    for (const char *p = with; *p; p++)
        if (p[0] == '$' && p[1] >= '1' && p[1] <= '9') { bad_group = true; return -1; }
    return stub_replace(user, s, len, start, end, with, out, cap);
}
static const char *rec_failed(void *user) {
    (void)user;
    if (slow) return "The pattern is too slow. Nothing was replaced.";
    if (bad_group) return "The replacement is not valid: unknown substring. Nothing was replaced.";
    return NULL;
}
static const BareFinder rec = { NULL, rec_prepare, stub_match, rec_replace, rec_failed };

TEST(replace_all_is_all_or_nothing) {
    BareDoc *d = doc_of("a1 b22 c333");
    BareDocView *v = &d->view;
    strcpy(v->query, "[0-9]+");
    v->find_flags = BARE_FIND_REGEX;
    bare__doc_find_all(d, &rec);
    CHECK(v->match_count == 3 && !(seen_flags & BARE_FIND_REPLACING));
    /* a group that the pattern does not have: nothing changes, no undo step, the reason stays */
    strcpy(v->replace, "<$5>");
    CHECK(bare__doc_replace_all(d, &rec) == 0);
    CHECK(seen_flags & BARE_FIND_REPLACING);
    CHECK(text_is(d, "a1 b22 c333") && !bare_doc_modified(d) && !bare_doc_undo(d));
    CHECK(!strcmp(v->find_error, "The replacement is not valid: unknown substring. Nothing was replaced."));
    bare__doc_find_all(d, &rec);                                 /* the next frames keep the reason */
    CHECK(v->find_error[0] && v->match_count == 3);
    bare_doc_select(d, P(0, 1), P(0, 2));                        /* one match, the same rule */
    CHECK(!bare__doc_replace_one(d, &rec) && text_is(d, "a1 b22 c333") && v->find_error[0]);
    strcpy(v->replace, "<$0>");                                  /* a change of the replacement clears it */
    bare__doc_find_all(d, &rec);
    CHECK(!v->find_error[0]);
    /* the finder's search stopped at its time limit: nothing changes */
    slow = true;
    CHECK(bare__doc_replace_all(d, &rec) == 0 && text_is(d, "a1 b22 c333"));
    CHECK(!strcmp(v->find_error, "The pattern is too slow. Nothing was replaced."));
    slow = false;
    CHECK(bare__doc_replace_all(d, &rec) == 3 && text_is(d, "a<1> b<22> c<333>") && !v->find_error[0]);
    CHECK(bare_doc_undo(d) && text_is(d, "a1 b22 c333"));
    /* without .failed, Bare's own reason */
    strcpy(v->replace, "<$7>");
    const BareFinder plain = { NULL, rec_prepare, stub_match, rec_replace };
    CHECK(bare__doc_replace_all(d, &plain) == 0 && text_is(d, "a1 b22 c333"));
    CHECK(!strcmp(v->find_error, "The replacement is not valid. Nothing was replaced."));
    bare_doc_free(d);

    /* more matches than the find bar keeps: nothing changes */
    int n = 100001;
    char *big = malloc((size_t)n + 1);
    memset(big, 'a', (size_t)n);
    big[n] = 0;
    d = doc_of(big);
    free(big);
    v = &d->view;
    strcpy(v->query, "a");
    strcpy(v->replace, "b");
    v->find_flags = BARE_FIND_CASE;
    CHECK(bare__doc_replace_all(d, NULL) == 0 && v->matches_capped && !bare_doc_modified(d) && !bare_doc_undo(d));
    CHECK(!strcmp(v->find_error, "There are more than 100,000 matches. Nothing was replaced."));
    int len;
    const char *t = bare_doc_text(d, &len);
    CHECK(len == n && t[0] == 'a' && t[n - 1] == 'a');
    bare_doc_free(d);
}

/* ---- the editor ------------------------------------------------------------------------ */

static void *fake_load(const BareAllocator *a, const void *data, int size) {
    (void)a;
    static int handle;
    return size >= 4 && memcmp(data, "FAKE", 4) == 0 ? (void *)&handle : NULL;
}
static void fake_metrics(void *f, float px, float *ascent, float *descent, float *gap) {
    (void)f;
    *ascent = 0.8f * px;
    *descent = 0.2f * px;
    *gap = 0;
}
static int fake_shape(void *f, float px, const char *s, int len, BareShapedGlyph *out, int cap) {
    (void)f;
    int n = 0, i = 0;
    while (i < len && n < cap) {
        int at = i;
        uint32_t cp = bare__utf8_decode(s, len, &i);
        out[n++] = (BareShapedGlyph){ cp, cp == '\n' ? 0 : 0.5f * px, 0, 0, (uint32_t)at };
    }
    return n;
}
static unsigned char pixels[64 * 64];
static bool fake_rasterize(void *f, uint32_t glyph, float px, float shift, BareGlyphBitmap *out) {
    (void)f; (void)glyph; (void)shift;
    int w = (int)(0.5f * px), h = (int)(0.7f * px);
    memset(pixels, 255, sizeof pixels);
    *out = (BareGlyphBitmap){ w, h, 0, -h, pixels, 64 };
    return true;
}
static void fake_unload(void *f) { (void)f; }
static const BareFontBackend fake_backend = { fake_load, fake_metrics, fake_shape, fake_rasterize, fake_unload };

static BareContext *ctx;
static BareFont font;
static double now;
static bool again;
static const BareBox flat = { .padding = BARE_ZERO };

static void fresh(void) {
    if (ctx) bare_ctx_destroy(ctx);
    BareConfig cfg;
    memset(&cfg, 0, sizeof cfg);
    cfg.fonts = &fake_backend;
    ctx = bare_ctx_create(&cfg);
    bare_ctx_make_current(ctx);
    bare_ctx_set_mac_keys(ctx, false);
    font = bare_font_from_memory("FAKE", 4);
    now = 0;
}

static void key(BareKey k, int mods) {
    BareEvent e = { .kind = BARE_EVENT_KEY };
    e.as.key.key = k; e.as.key.down = true; e.as.key.mods = mods;
    bare_ctx_event(ctx, &e);
    e.as.key.down = false;
    bare_ctx_event(ctx, &e);
}
static void type(const char *s) {
    BareEvent e = { .kind = BARE_EVENT_TEXT };
    e.as.text.utf8 = s;
    e.as.text.len = (int)strlen(s);
    bare_ctx_event(ctx, &e);
}
static void button(bool down, float x, float y) {
    BareEvent e = { .kind = BARE_EVENT_MOUSE_BUTTON, .time = now };
    e.as.button.button = BARE_MOUSE_LEFT; e.as.button.down = down; e.as.button.x = x; e.as.button.y = y;
    bare_ctx_event(ctx, &e);
}
static void click(float x, float y) {
    BareEvent e = { .kind = BARE_EVENT_MOUSE_MOVE };
    e.as.mouse.x = x; e.as.mouse.y = y;
    bare_ctx_event(ctx, &e);
    button(true, x, y);
    button(false, x, y);
}

static const BareDrawList *last;

static BareState frame(BareDoc *d, bool wrap) {
    now += 0.02;
    bare_ctx_begin(ctx, 400, 300, 1.0f, now);
    BareState s = bare_editor(d, .style = &flat, .font = font, .size = 10, .wrap = wrap, .tab_size = 4,
                              .auto_close = "()");
    last = bare_ctx_end(ctx, &again);
    return s;
}

TEST(the_editor_types_where_it_is_clicked) {
    fresh();
    BareDoc *d = doc_of("hello\nworld");
    frame(d, false);
    frame(d, false);
    click(10 + 2.4f * 5, 6 + 15 + 7);   /* line 2, between "wo" and "rld" (text starts at x 10, y 6) */
    frame(d, false);
    CHECK(bare_focused() != 0);
    CHECK(bare_doc_caret(d).line == 1 && bare_doc_caret(d).col == 2);
    type("-");
    key(BARE_KEY_TAB, 0);   /* the editor keeps Tab */
    BareState s = frame(d, false);
    CHECK(s.changed);
    CHECK(text_is(d, "hello\nwo-\trld"));
    key(BARE_KEY_Z, BARE_MOD_CTRL);
    frame(d, false);
    CHECK(text_is(d, "hello\nworld"));
    bare_doc_free(d);
}

static BareState frame_off(BareDoc *d, bool off) {
    now += 0.02;
    bare_ctx_begin(ctx, 400, 300, 1.0f, now);
    BareState s = { 0 };
    bare_column(.width = BARE_GROW, .height = BARE_GROW, .disabled = off)
        s = bare_editor(d, .id = BARE_ID("editor"), .style = &flat, .font = font, .size = 10);
    last = bare_ctx_end(ctx, &again);
    return s;
}

/* A shortcut that turns the editor off, and a field after it on. */
TEST(a_focus_asked_for_survives_an_editor_that_is_disabled) {
    fresh();
    BareDoc *d = doc_of("hello");
    static char buf[16];
    buf[0] = 0;
    for (int f = 0; f < 4; f++) {
        bool swapped = f >= 2;
        if (f == 1) bare_focus(bare_id("editor"));
        if (f == 3) type("x");
        now += 0.02;
        bare_ctx_begin(ctx, 400, 300, 1.0f, now);
        if (f == 2) {
            CHECK(bare_editor_focused(d));
            bare_focus(bare_id("field"));
        }
        bare_column(.width = BARE_GROW, .height = 100, .disabled = swapped)
            bare_editor(d, .id = BARE_ID("editor"), .style = &flat, .font = font, .size = 10);
        bool on = bare_input(buf, sizeof buf, .id = BARE_ID("field"), .font = font, .disabled = !swapped).focused;
        CHECK(on == swapped);
        last = bare_ctx_end(ctx, &again);
    }
    CHECK(bare_focused() == bare_id("field"));
    CHECK(!strcmp(buf, "x") && text_is(d, "hello"));
    bare_doc_free(d);
}

TEST(a_disabled_editor_takes_no_mouse_keys_or_focus) {
    fresh();
    BareDoc *d = doc_of("hello");
    frame_off(d, false);
    frame_off(d, false);
    click(10, 10);
    CHECK(frame_off(d, false).focused);
    type("-");                      /* typed before the frame that disables it */
    BareState s = frame_off(d, true);
    CHECK(!s.focused && !s.changed && text_is(d, "hello"));
    click(10, 10);
    type("-");
    key(BARE_KEY_DELETE, 0);
    s = frame_off(d, true);
    CHECK(!s.focused && !s.hovered && text_is(d, "hello") && bare_focused() == 0);
    bare_focus(bare_id("editor"));  /* by the app: refused when it is declared */
    type("-");
    frame_off(d, true);
    CHECK(bare_focused() == 0 && text_is(d, "hello"));

    /* F3 with the find bar open: it needs no focus, only an editor that isn't disabled. */
    bare_editor_open(d, BARE_EDITOR_BAR_FIND);
    frame_off(d, false);
    type("l");
    frame_off(d, false);
    CHECK(d->view.find_open && d->view.match_count == 2);
    int at = bare_doc_caret(d).col;
    key(BARE_KEY_F3, 0);
    frame_off(d, false);
    CHECK(bare_doc_caret(d).col != at);
    at = bare_doc_caret(d).col;
    key(BARE_KEY_F3, 0);
    frame_off(d, true);
    CHECK(d->view.find_open && bare_doc_caret(d).col == at);
    frame_off(d, false);
    CHECK(bare_doc_caret(d).col == at);   /* nor later */
    bare_doc_free(d);
}

TEST(only_the_lines_on_screen_are_declared) {
    fresh();
    char *s = malloc(200000 * 4);
    CHECK(s);
    int k = 0;
    for (int i = 0; i < 200000; i++) k += sprintf(s + k, "%c\n", 'a' + i % 26);
    BareDoc *d = bare_doc_create();
    bare_doc_set_text(d, s, k);
    free(s);
    frame(d, false);
    frame(d, false);
    CHECK(last && last->cmd_count < 400);
    CHECK(ctx->elem_count < 100);
    bare_doc_free(d);
}

TEST(wrapped_lines_take_rows_and_down_walks_them) {
    fresh();
    /* 400 px wide, text from x 10 with 10 px on the right: 76 characters a row, so 140 wrap once */
    char line[200];
    for (int i = 0; i < 140; i++) line[i] = (char)('a' + (i / 10) % 26);
    for (int i = 0; i < 140; i += 10) line[i] = ' ';
    line[140] = 0;
    BareDoc *d = bare_doc_create();
    bare_doc_set_text(d, line, -1);
    bare_doc_insert(d, "");
    frame(d, true);
    frame(d, true);
    frame(d, true);
    CHECK(d->lines[0].rows == 2);
    bare_doc_select(d, P(0, 0), P(0, 0));
    bare_focus(d->view.area);
    frame(d, true);
    key(BARE_KEY_DOWN, 0);
    frame(d, true);
    CHECK(bare_doc_caret(d).line == 0 && bare_doc_caret(d).col > 60);
    bare_doc_free(d);
}

/* A frame with options of the test's own (one call site, so the ids stay the same). */
static BareState frame_ed(BareDoc *d, BareEditor opt) {
    opt.style = &flat;
    opt.font = font;
    opt.size = 10;
    now += 0.02;
    bare_ctx_begin(ctx, 400, 300, 1.0f, now);
    BareState s = bare_editor_(d, &opt, __FILE__, __LINE__);
    last = bare_ctx_end(ctx, &again);
    return s;
}

static bool shows_text(const char *want) {
    for (int i = 0; i < ctx->elem_count; i++) {
        const BareText *t = ctx->elems[i].text;
        if (t && t->len == (int)strlen(want) && !memcmp(t->str, want, (size_t)t->len)) return true;
    }
    return false;
}

static const BareNode *node_of(BareId id) {
    int n = bare__store_find(ctx, id);
    return n >= 0 ? &ctx->store.nodes[n] : NULL;
}

static int span_lines[64], span_count, span_wrong, highlights;
static int line_spans_fn(void *user, const BareDoc *doc, int line, BareHighlight *out, int cap) {
    (void)user;
    if (span_count < 64) span_lines[span_count++] = line;
    int n;
    const char *s = bare_doc_line(doc, line, &n);
    char want[16];
    snprintf(want, sizeof want, "line%d", line);
    if (n != (int)strlen(want) || memcmp(s, want, (size_t)n)) span_wrong++;
    if (cap < 1) return 0;
    memset(out, 0, sizeof *out);
    out[0].start = 0;
    out[0].end = 4;
    out[0].color = (BareColor){ 200, 40, 40, 255 };
    return 1;
}
static int state_highlighter(void *user, const char *line, int len, int *state, BareHighlight *out, int cap) {
    (void)user; (void)line; (void)len; (void)state; (void)out; (void)cap;
    highlights++;
    return 0;
}

TEST(spans_get_the_line_number_and_win_over_highlight) {
    fresh();
    BareDoc *d = doc_of("line0\nline1\nline2\nline3\nline4");
    BareEditor opt;
    memset(&opt, 0, sizeof opt);
    opt.spans = line_spans_fn;
    opt.highlight = state_highlighter;
    span_count = span_wrong = highlights = 0;
    frame_ed(d, opt);
    frame_ed(d, opt);
    bool seen[5] = { false };
    for (int i = 0; i < span_count; i++)
        if (span_lines[i] >= 0 && span_lines[i] < 5) seen[span_lines[i]] = true;
    CHECK(seen[0] && seen[1] && seen[2] && seen[3] && seen[4]);
    CHECK(span_wrong == 0);
    CHECK(highlights == 0);
    int runs = 0;   /* the span coloured "line" apart from the digit */
    for (int i = 0; i < ctx->elem_count; i++)
        if (ctx->elems[i].text && ctx->elems[i].text->run_count >= 2) runs++;
    CHECK(runs >= 5);
    bare_doc_free(d);
}

TEST(the_find_bar_toggles_a_finder_and_shows_its_error) {
    fresh();
    BareDoc *d = doc_of("a1 b22\nc333");
    BareEditor opt;
    memset(&opt, 0, sizeof opt);
    opt.finder = &stub;
    bare_editor_open(d, BARE_EDITOR_BAR_FIND);
    frame_ed(d, opt);
    frame_ed(d, opt);
    CHECK(d->view.find_open && shows_text(".*"));
    strcpy(d->view.query, "[0-9]+");
    d->view.find_flags = BARE_FIND_REGEX;
    frame_ed(d, opt);
    CHECK(d->view.match_count == 3 && shows_text("0 of 3"));
    strcpy(d->view.query, "((");
    frame_ed(d, opt);
    CHECK(shows_text("Missing ) at 1") && d->view.match_count == 0);
    opt.finder = NULL;   /* no finder: no toggle */
    frame_ed(d, opt);
    CHECK(!shows_text(".*"));
    bare_doc_free(d);
}

TEST(bare_editor_open_opens_each_bar) {
    fresh();
    BareDoc *d = doc_of("one two\nthree");
    BareEditor opt;
    memset(&opt, 0, sizeof opt);
    frame_ed(d, opt);
    CHECK(!d->view.find_open && !bare_editor_focused(d));
    bare_editor_open(d, BARE_EDITOR_BAR_FIND);
    frame_ed(d, opt);
    frame_ed(d, opt);
    CHECK(d->view.find_open && !d->view.replace_open && !d->view.goto_open);
    CHECK(bare_focused() == d->view.find_field && bare_editor_focused(d));
    bare_editor_open(d, BARE_EDITOR_BAR_REPLACE);
    frame_ed(d, opt);
    CHECK(d->view.find_open && d->view.replace_open && !d->view.goto_open);
    bare_editor_open(d, BARE_EDITOR_BAR_GOTO);
    frame_ed(d, opt);
    frame_ed(d, opt);
    CHECK(!d->view.find_open && d->view.goto_open && bare_focused() == d->view.goto_field);
    bare_editor_open(d, BARE_EDITOR_BAR_NONE);
    frame_ed(d, opt);
    frame_ed(d, opt);
    CHECK(!d->view.find_open && !d->view.replace_open && !d->view.goto_open);
    CHECK(bare_focused() == d->view.area && bare_editor_focused(d));
    bare_doc_free(d);
}

TEST(the_minimap_takes_only_its_width_and_scrolls) {
    fresh();
    char *s = malloc(1000 * 90);
    CHECK(s);
    int k = 0;
    for (int i = 0; i < 1000; i++) k += sprintf(s + k, "%d word word word word word word word word word word word\n", i);
    BareDoc *d = bare_doc_create();
    bare_doc_set_text(d, s, k);
    free(s);
    BareEditor opt;
    memset(&opt, 0, sizeof opt);
    opt.wrap = true;
    frame_ed(d, opt);
    frame_ed(d, opt);
    const BareNode *n = node_of(d->view.area);
    CHECK(n);
    float without = n ? n->view.x : 0;
    opt.minimap = true;
    frame_ed(d, opt);
    frame_ed(d, opt);
    frame_ed(d, opt);
    n = node_of(d->view.area);
    float with = n ? n->view.x : 0;
    CHECK(with < without && without - with <= 80.5f);
    CHECK(d->view.mm_image != 0 && d->view.mm_w == 80 && d->view.mm_h == 300);
    int even_rows = 0;   /* each line is a row of colour and a row of gap, the same from the top to the bottom */
    for (int y = 0; y < 300; y += 30) {
        int best = 0;
        for (int x = 0; x < 80; x++) {
            const uint8_t *p = d->view.mm_px + ((size_t)y * 80 + (size_t)x) * 4;
            if (p[3] > best) best = p[3];
        }
        if (best == 170) even_rows++;
    }
    CHECK(even_rows == 10);
    CHECK(n && n->scroll.y == 0);
    click(360, 290);   /* near the minimap's bottom: far down the document */
    frame_ed(d, opt);
    frame_ed(d, opt);
    n = node_of(d->view.area);
    CHECK(n && n->scroll.y > 1000);
    bare_doc_free(d);
}

TEST(marks_tint_the_minimap_and_the_overview_scrolls) {
    fresh();
    char *s = malloc(1000 * 20);
    CHECK(s);
    int k = 0;
    for (int i = 0; i < 1000; i++) k += sprintf(s + k, "%d word\n", i);
    BareDoc *d = bare_doc_create();
    bare_doc_set_text(d, s, k);
    free(s);
    BareLineMark marks[3] = { { 10, 5, { 0, 200, 0, 255 } }, { 40, 0, { 200, 0, 0, 255 } }, { 998, 2, { 0, 0, 200, 255 } } };
    BareEditor opt;
    memset(&opt, 0, sizeof opt);
    opt.minimap = true;
    opt.mark_lane = true;
    for (int i = 0; i < 3; i++) frame_ed(d, opt);
    const BareNode *n = node_of(d->view.area);
    CHECK(n);
    float text_w = n ? n->view.x : 0;
    const uint8_t *px = d->view.mm_px + (size_t)22 * 80 * 4;   /* line 11, 2 pixels a line */
    CHECK(px[79 * 4 + 3] == 0);
    opt.marks = marks;
    opt.mark_count = 3;
    for (int i = 0; i < 3; i++) frame_ed(d, opt);
    px = d->view.mm_px + (size_t)22 * 80 * 4;
    CHECK(px[79 * 4 + 3] == 64 && px[79 * 4 + 1] == 200);   /* the tint goes across the whole line */
    CHECK(px[0 * 4 + 3] > 200);                             /* a solid edge at the left */
    px = d->view.mm_px + (size_t)80 * 80 * 4;
    CHECK(px[79 * 4 + 3] == 150 && px[79 * 4] == 200);      /* gone lines: a thin line on the boundary */
    px = d->view.mm_px + (size_t)30 * 80 * 4;
    CHECK(px[79 * 4 + 3] == 0);                             /* line 15 has no mark */
    n = node_of(d->view.area);
    CHECK(n && n->view.x == text_w);                        /* marks never move the text */
    opt.overview = true;
    for (int i = 0; i < 3; i++) frame_ed(d, opt);
    n = node_of(d->view.area);
    CHECK(n && text_w - n->view.x == 10);
    CHECK(n && n->scroll.y == 0);
    click(396, 280);                                        /* near the foot of the strip */
    frame_ed(d, opt);
    frame_ed(d, opt);
    n = node_of(d->view.area);
    CHECK(n && n->scroll.y > 5000);
    marks[2].line = 5000;                                   /* a stale mark past the end is left out, not a crash */
    marks[1].line = 1000;
    for (int i = 0; i < 2; i++) frame_ed(d, opt);
    bare_doc_set_text(d, "", 0);
    for (int i = 0; i < 2; i++) frame_ed(d, opt);
    bare_doc_free(d);
}

TEST(null_text_with_explicit_length) {
    BareDoc *d = doc_of("previous text");
    CHECK(d != NULL);
    bare_doc_set_text(d, NULL, 100);
    CHECK(text_is(d, ""));
    bare_doc_free(d);
}

static void doc_lines(BareDoc *d, int n) {
    char *s = malloc((size_t)n * 12);
    int k = 0;
    for (int i = 0; i < n; i++) k += sprintf(s + k, i ? "\nl%d" : "l%d", i);
    bare_doc_set_text(d, s, k);
    free(s);
}

TEST(folds_hide_lines_and_open_for_edits_and_carets) {
    fresh();
    BareDoc *d = bare_doc_create();
    doc_lines(d, 20);
    bare_doc_select(d, P(4, 1), P(4, 1));
    bare_doc_fold(d, 2, 5);
    CHECK(bare_doc_folded(d, 2) == 5 && bare_doc_line_hidden(d, 3) && bare_doc_line_hidden(d, 7) && !bare_doc_line_hidden(d, 8));
    CHECK(bare_doc_caret(d).line == 2 && bare_doc_caret(d).col == 2);   /* the caret left the hidden lines */
    bare__doc_command(d, BARE_EDIT_DOWN, false);
    CHECK(bare_doc_caret(d).line == 8);
    bare__doc_command(d, BARE_EDIT_UP, false);
    CHECK(bare_doc_caret(d).line == 2);
    bare__doc_command(d, BARE_EDIT_LINE_END, false);
    bare__doc_command(d, BARE_EDIT_RIGHT, false);
    CHECK(bare_doc_caret(d).line == 8 && bare_doc_caret(d).col == 0);
    bare__doc_command(d, BARE_EDIT_LEFT, false);
    CHECK(bare_doc_caret(d).line == 2 && bare_doc_caret(d).col == 2);
    bare_doc_insert(d, "x");                           /* in the head: still folded */
    CHECK(bare_doc_folded(d, 2) == 5);
    bare_doc_select(d, P(0, 0), P(0, 0));
    bare_doc_insert(d, "new\n");                       /* above: the fold moves with its line */
    CHECK(bare_doc_folded(d, 3) == 5 && bare_doc_line_hidden(d, 8) && !bare_doc_line_hidden(d, 9));
    bare_doc_undo(d);
    CHECK(bare_doc_folded(d, 2) == 5);
    bare_doc_select(d, P(8, 0), P(8, 0));
    bare__doc_command(d, BARE_EDIT_BACKSPACE, false);  /* joins with the last hidden line: it must be seen */
    CHECK(bare_doc_folded(d, 2) == 0 && !bare_doc_line_hidden(d, 5) && bare_doc_lines(d) == 19);
    bare_doc_undo(d);
    CHECK(bare_doc_lines(d) == 20);
    bare_doc_fold(d, 1, 10);                           /* one in another */
    bare_doc_fold(d, 14, 100);                         /* cut at the end */
    CHECK(bare_doc_folded(d, 14) == 5);
    bare_doc_fold(d, 3, 2);
    bare_doc_select(d, P(5, 0), P(5, 0));
    CHECK(!bare_doc_line_hidden(d, 5) && bare_doc_folded(d, 1) == 0 && bare_doc_folded(d, 3) == 0 && bare_doc_folded(d, 14) == 5);
    bare__doc_command(d, BARE_EDIT_TEXT_END, false);
    CHECK(bare_doc_caret(d).line == 14);
    bare_doc_unfold_all(d);
    CHECK(!d->fold_count && !bare_doc_line_hidden(d, 19));
    bare_doc_select(d, P(7, 1), P(7, 1));
    BareFold many[] = { { 2, 8 }, { 5, 3 }, { 14, 100 }, { -1, 2 }, { 99, 1 } };
    bare_doc_fold_many(d, many, 5);
    CHECK(d->fold_count == 3 && bare_doc_folded(d, 14) == 5 && bare_doc_folded(d, 5) == 3 && bare_doc_caret(d).line == 2);
    bare_doc_unfold_all(d);
    bare_doc_fold(d, 1, 3);
    bare_doc_select(d, P(1, 0), P(1, 2));
    bare_doc_insert(d, "a\nb");                        /* a new line between the head and its lines */
    CHECK(!d->fold_count);
    bare_doc_fold(d, 1, 3);
    bare_doc_set_text(d, "one", -1);
    CHECK(!d->fold_count && !bare_doc_line_hidden(d, 0));
    bare_doc_free(d);
}

TEST(apply_changes_all_or_nothing_in_one_step) {
    fresh();
    BareDoc *d = doc_of("int a;\nint b;\nend");
    bare_doc_select(d, P(1, 5), P(1, 5));
    BareTextEdit e[] = { { P(0, 4), P(0, 5), "alpha", -1 }, { P(1, 0), P(1, 0), "x\n", -1 }, { P(1, 6), P(2, 3), NULL, 0 } };
    CHECK(bare_doc_apply(d, e, 3));
    int n;
    CHECK(!strcmp(bare_doc_text(d, &n), "int alpha;\nx\nint b;"));
    CHECK(bare_doc_caret(d).line == 2 && bare_doc_caret(d).col == 5);
    CHECK(bare_doc_undo(d) && !strcmp(bare_doc_text(d, &n), "int a;\nint b;\nend"));
    BareTextEdit bad[] = { { P(0, 2), P(0, 5), "", 0 }, { P(0, 4), P(0, 6), "", 0 } };
    CHECK(!bare_doc_apply(d, bad, 2));
    BareTextEdit past[] = { { P(0, 2), P(9, 5), "", 0 } };
    CHECK(!bare_doc_apply(d, past, 1) && !strcmp(bare_doc_text(d, &n), "int a;\nint b;\nend"));
    bare_doc_free(d);
}

static int keys_seen;
static bool take_down(void *user, int k, int mods) {
    (void)mods;
    keys_seen++;
    if (k == BARE_KEY_TAB) { bare_doc_insert(user, "done"); return true; }
    return k == BARE_KEY_DOWN;
}
static int one_head(void *user, const BareDoc *doc, int line, int *out, int cap) {
    (void)user; (void)doc;
    if (line <= 3 || line > 150 || cap < 1) return 0;
    out[0] = 3;
    return 1;
}

TEST(folded_lines_take_no_rows_and_the_parts_for_code_draw) {
    for (int wrap = 0; wrap < 2; wrap++) {
        fresh();
        BareDoc *d = bare_doc_create();
        doc_lines(d, 200);
        BareFold folds[2] = { { 1, 3 }, { 10, 150 } };
        BareLineNote notes[2] = { { 0, 0, 2, { 220, 40, 40, 255 }, "wrong" }, { 5, 0, 0, { 90, 90, 90, 255 }, "who" } };
        int pins[1] = { 6 };
        BareEditor opt;
        memset(&opt, 0, sizeof opt);
        opt.wrap = wrap;
        opt.line_numbers = opt.folding = opt.overview = true;
        opt.folds = folds; opt.fold_count = 2;
        opt.notes = notes; opt.note_count = 2;
        opt.pins = pins; opt.pin_count = 1;
        opt.key = take_down; opt.key_user = d;
        opt.sticky = one_head;
        for (int i = 0; i < 3; i++) frame_ed(d, opt);
        const BareNode *n = node_of(d->view.area);
        CHECK(n);
        float tall = n ? n->content.y : 0;
        CHECK(shows_text("wrong") && shows_text("who") && shows_text("l3"));
        /* the arrow of line 2, in the right part of the gutter */
        click(d->view.caret_rect.x - 20, 6 + 15 * 1.5f);
        frame_ed(d, opt);
        frame_ed(d, opt);
        CHECK(bare_doc_folded(d, 1) == 3 && !shows_text("l3") && shows_text("l5"));
        bare_doc_fold(d, 10, 150);
        for (int i = 0; i < 3; i++) frame_ed(d, opt);
        n = node_of(d->view.area);
        CHECK(n && tall - n->content.y > 152 * 15 && tall - n->content.y < 154 * 15);
        CHECK(shows_text("l161") && !shows_text("l20"));
        bare_doc_unfold_all(d);
        bare_doc_select(d, P(100, 0), P(100, 0));
        bare_editor_center(d);
        bare_focus(d->view.area);
        for (int i = 0; i < 3; i++) frame_ed(d, opt);
        CHECK(shows_text("l3") && d->view.sticky_count == 1 && d->view.sticky_lines[0] == 3);   /* the head stays at the top */
        BareRect r;
        CHECK(bare_editor_caret(d, &r) && r.y > 100 && r.y < 140);
        keys_seen = 0;
        key(BARE_KEY_DOWN, 0);                              /* the app takes it: the caret stays */
        frame_ed(d, opt);
        CHECK(keys_seen == 1 && bare_doc_caret(d).line == 100);
        key(BARE_KEY_TAB, 0);
        BareState s = frame_ed(d, opt);
        int len;
        CHECK(s.changed && !memcmp(bare_doc_line(d, 100, &len), "donel100", 8));
        key(BARE_KEY_UP, 0);
        frame_ed(d, opt);
        CHECK(bare_doc_caret(d).line == 99);
        click(150, 5);                                      /* the head at the top: goes there */
        frame_ed(d, opt);
        frame_ed(d, opt);
        CHECK(bare_doc_caret(d).line == 3);
        bare_doc_free(d);
    }
}

int main(void) {
    RUN(null_text_with_explicit_length);
    RUN(lines_load_and_save_with_their_endings);
    RUN(changes_move_every_selection_and_undo_restores_them);
    RUN(typing_runs_undo_a_word_at_a_time);
    RUN(pairs_close_wrap_and_are_typed_over);
    RUN(enter_keeps_the_indentation_and_opens_braces);
    RUN(carets_type_together_and_select_next_matches);
    RUN(line_commands);
    RUN(paste_gives_each_caret_a_line);
    RUN(find_matches_case_and_whole_words);
    RUN(a_million_lines_load_as_one_block);
    RUN(the_watcher_sees_every_change);
    RUN(mark_saved_and_the_byte_order_mark);
    RUN(a_finder_finds_and_replaces_without_a_frame);
    RUN(replace_all_is_all_or_nothing);
    RUN(the_editor_types_where_it_is_clicked);
    RUN(a_focus_asked_for_survives_an_editor_that_is_disabled);
    RUN(a_disabled_editor_takes_no_mouse_keys_or_focus);
    RUN(only_the_lines_on_screen_are_declared);
    RUN(wrapped_lines_take_rows_and_down_walks_them);
    RUN(spans_get_the_line_number_and_win_over_highlight);
    RUN(folds_hide_lines_and_open_for_edits_and_carets);
    RUN(apply_changes_all_or_nothing_in_one_step);
    RUN(folded_lines_take_no_rows_and_the_parts_for_code_draw);
    RUN(the_find_bar_toggles_a_finder_and_shows_its_error);
    RUN(bare_editor_open_opens_each_bar);
    RUN(the_minimap_takes_only_its_width_and_scrolls);
    RUN(marks_tint_the_minimap_and_the_overview_scrolls);
    if (ctx) bare_ctx_destroy(ctx);
    return test_report();
}
