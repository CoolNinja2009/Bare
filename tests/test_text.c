/* Text (M5): UTF-8, line breaking, measuring, the glyph atlas and its uploads.
 *
 * Most tests use a fake monospace font backend so the numbers are exact; a few
 * use the embedded default font (Inter) through stb_truetype. */
#include "bare_test.h"
#include "bare.h"
#include "bare/bare_core.h"
#include "internal.h"
#include <stdlib.h>
#include <string.h>

/* ---- a fake font: every character is 0.5 em wide; glyphs are solid boxes ---- */

static int fake_rasters;
static unsigned char fake_pixels[256 * 256];
static char latin_only[1];                  /* the handle of a font without anything above U+00FF ("LATN") */
static float fake_glyph_scale = 1.0f;   /* bigger glyph boxes to fill the atlas */

static void *fake_load(const BareAllocator *a, const void *data, int size) {
    (void)a;
    if (size >= 4 && memcmp(data, "LATN", 4) == 0) return latin_only;
    return size >= 4 && memcmp(data, "FAKE", 4) == 0 ? (void *)fake_pixels : NULL;
}
static void fake_metrics(void *f, float px, float *ascent, float *descent, float *gap) {
    (void)f;
    *ascent = 0.8f * px;
    *descent = 0.2f * px;
    *gap = 0;
}
static int fake_shape(void *f, float px, const char *s, int len, BareShapedGlyph *out, int cap) {
    int n = 0, i = 0;
    while (i < len && n < cap) {
        int at = i;
        uint32_t cp = bare__utf8_decode(s, len, &i);
        out[n] = (BareShapedGlyph){ f == latin_only && cp > 0xFF ? 0 : cp, cp == '\n' ? 0 : (cp > 0x2E80 && f != latin_only ? 1 : 0.5f) * px, 0, 0, (uint32_t)at };
        n++;
    }
    return n;
}
static bool fake_rasterize(void *f, uint32_t glyph, float px, float shift, BareGlyphBitmap *out) {
    (void)f; (void)glyph; (void)shift;
    fake_rasters++;
    int w = (int)(0.5f * px * fake_glyph_scale + 0.999f), h = (int)(0.7f * px * fake_glyph_scale + 0.999f);
    if (w > 256) w = 256;
    if (h > 256) h = 256;
    memset(fake_pixels, 255, sizeof fake_pixels);
    *out = (BareGlyphBitmap){ w, h, 0, -h, fake_pixels, 256 };
    return true;
}
static void fake_unload(void *f) { (void)f; }

static const BareFontBackend fake_backend = { fake_load, fake_metrics, fake_shape, fake_rasterize, fake_unload };

static BareContext *ctx;
static BareFont fake;
static int log_count;
static char last_log[512];

static void capture_log(void *user, const char *msg) {
    (void)user;
    snprintf(last_log, sizeof last_log, "%s", msg);
    log_count++;
}

/* A fresh context each time (the atlas starts empty). */
static void fresh(bool real_font) {
    if (ctx) bare_ctx_destroy(ctx);
    BareConfig cfg;
    memset(&cfg, 0, sizeof cfg);
    if (!real_font) cfg.fonts = &fake_backend;
    ctx = bare_ctx_create(&cfg);
    bare_ctx_set_log(ctx, capture_log, NULL);
    bare_ctx_make_current(ctx);
    fake = real_font ? 0 : bare_font_from_memory("FAKE", 4);
    fake_rasters = 0;
    fake_glyph_scale = 1.0f;
    log_count = 0;
}

static void begin(float scale) { bare_ctx_begin(ctx, 800, 600, scale, 0.0); }

/* Shapes and wraps `s` at `width` inside a frame (size 10: 5 px per character). */
static BareText *wrap(const char *s, float width, bool nowrap) {
    BareTextStyle st = { .font = fake, .size = 10, .nowrap = nowrap };
    BareText *t = bare__text_new(ctx, s, (int)strlen(s), &st);
    bare__text_wrap(ctx, t, width);
    return t;
}

static bool line_is(const BareText *t, int l, const char *expect) {
    if (l >= t->line_count) return false;
    const BareTextLine *line = &t->lines[l];
    int n = (int)strlen(expect);
    if (line->count == 0) return n == 0;
    int from = (int)t->glyphs[line->first].cluster;
    int last = line->first + line->count - 1;
    int to = (int)t->glyphs[last].cluster + 1;
    /* trailing spaces hang off the line; compare without them */
    while (to > from && t->str[to - 1] == ' ') to--;
    return to - from == n && memcmp(t->str + from, expect, (size_t)n) == 0;
}

/* ---- UTF-8 ------------------------------------------------------------------ */

static uint32_t decode_all(const char *s, uint32_t *out, int cap) {
    int len = (int)strlen(s), i = 0, n = 0;
    while (i < len && n < cap) out[n++] = bare__utf8_decode(s, len, &i);
    return (uint32_t)n;
}

TEST(utf8_valid_sequences) {
    uint32_t cp[8];
    CHECK(decode_all("A\xC3\xA9\xE2\x82\xAC\xF0\x9F\x98\x80", cp, 8) == 4);   /* A é € 😀 */
    CHECK(cp[0] == 'A' && cp[1] == 0xE9 && cp[2] == 0x20AC && cp[3] == 0x1F600);
}

TEST(utf8_invalid_bytes_become_replacement_characters) {
    uint32_t cp[8];
    CHECK(decode_all("a\xFF" "b", cp, 8) == 3);                 /* invalid byte */
    CHECK(cp[0] == 'a' && cp[1] == 0xFFFD && cp[2] == 'b');
    CHECK(decode_all("\x80z", cp, 8) == 2);                      /* stray continuation */
    CHECK(cp[0] == 0xFFFD && cp[1] == 'z');
    CHECK(decode_all("\xC0\xAF", cp, 8) == 2);                   /* overlong '/' */
    CHECK(cp[0] == 0xFFFD && cp[1] == 0xFFFD);
    CHECK(decode_all("\xED\xA0\x80", cp, 8) == 3);               /* a surrogate */
    CHECK(cp[0] == 0xFFFD);
    CHECK(decode_all("\xE2\x82", cp, 8) == 2);                   /* cut off at the end */
    CHECK(cp[0] == 0xFFFD && cp[1] == 0xFFFD);
    CHECK(decode_all("\xE2(x", cp, 8) == 3);                     /* cut off by an ASCII byte */
    CHECK(cp[0] == 0xFFFD && cp[1] == '(' && cp[2] == 'x');
    CHECK(decode_all("\xF4\x90\x80\x80", cp, 8) >= 1);           /* above U+10FFFF */
    CHECK(cp[0] == 0xFFFD);
}

/* ---- line breaking ------------------------------------------------------------ */

TEST(wrap_at_spaces) {
    fresh(false);
    begin(1);
    BareText *t = wrap("aaa bbb ccc", 40, false);   /* "aaa bbb" is 35 px */
    CHECK(t->line_count == 2);
    CHECK(line_is(t, 0, "aaa bbb"));
    CHECK(line_is(t, 1, "ccc"));
    CHECK_NEAR(t->lines[0].width, 35, 1e-4);
    CHECK_NEAR(t->lines[1].width, 15, 1e-4);
    CHECK_NEAR(t->max_line, 55, 1e-4);
    CHECK_NEAR(t->min_word, 15, 1e-4);
    bare_ctx_end(ctx, NULL);
}

TEST(wrap_exact_width_fits) {
    fresh(false);
    begin(1);
    BareText *t = wrap("aaa bbb", 35, false);
    CHECK(t->line_count == 1);
    bare_ctx_end(ctx, NULL);
}

TEST(wrap_long_word_breaks_inside) {
    fresh(false);
    begin(1);
    BareText *t = wrap("abcdefghij", 22, false);   /* 4 characters a line */
    CHECK(t->line_count == 3);
    CHECK(line_is(t, 0, "abcd"));
    CHECK(line_is(t, 1, "efgh"));
    CHECK(line_is(t, 2, "ij"));
    bare_ctx_end(ctx, NULL);
}

TEST(wrap_after_hyphens) {
    fresh(false);
    begin(1);
    BareText *t = wrap("well-known", 30, false);
    CHECK(t->line_count == 2);
    CHECK(line_is(t, 0, "well-"));
    CHECK(line_is(t, 1, "known"));
    CHECK_NEAR(t->min_word, 25, 1e-4);   /* "well-" and "known" */
    bare_ctx_end(ctx, NULL);
}

TEST(wrap_spaces_hang_and_vanish_at_line_starts) {
    fresh(false);
    begin(1);
    BareText *t = wrap("aaa    bbb", 20, false);
    CHECK(t->line_count == 2);
    CHECK(line_is(t, 0, "aaa"));
    CHECK(line_is(t, 1, "bbb"));
    CHECK_NEAR(t->lines[0].width, 15, 1e-4);
    bare_ctx_end(ctx, NULL);
}

TEST(wrap_newlines_and_empty_lines) {
    fresh(false);
    begin(1);
    BareText *t = wrap("a\n\nbb\n", 1000, false);
    CHECK(t->line_count == 4);
    CHECK(line_is(t, 0, "a"));
    CHECK(t->lines[1].count == 0);
    CHECK(line_is(t, 2, "bb"));
    CHECK(t->lines[3].count == 0);
    CHECK_NEAR(t->max_line, 10, 1e-4);
    bare_ctx_end(ctx, NULL);
}

TEST(wrap_nowrap_keeps_one_line) {
    fresh(false);
    begin(1);
    BareText *t = wrap("aaa bbb ccc", 20, true);
    CHECK(t->line_count == 1);
    CHECK_NEAR(t->min_word, t->max_line, 0);
    bare_ctx_end(ctx, NULL);
}

/* bare_text_width: one line, as drawn, at any scale; no wrap and no ellipsis (5 px per character at size 10). */
TEST(text_width_is_one_line) {
    fresh(false);
    begin(2);
    BareTextStyle st = { .font = fake, .size = 10, .ellipsis = true };
    CHECK_NEAR(bare_text_width("abcd", &st), 20, 0.01f);
    CHECK_NEAR(bare_text_width("aaa bbb ccc", &st), 55, 0.01f);
    CHECK_NEAR(bare_text_width("", &st), 0, 0);
    CHECK_NEAR(bare_text_width(NULL, &st), 0, 0);
    bare_ctx_end(ctx, NULL);
}

TEST(wrap_empty_text_is_one_line) {
    fresh(false);
    begin(1);
    BareText *t = wrap("", 100, false);
    CHECK(t->line_count == 1);
    CHECK_NEAR(bare__text_height(t), 13, 1e-4);   /* 10 px x the default line height 1.3 */
    bare_ctx_end(ctx, NULL);
}

/* ---- layout ----------------------------------------------------------------- */

static const BareElem *find_text(int nth) {
    for (int i = 0; i < ctx->elem_count; i++)
        if (ctx->elems[i].text && nth-- == 0) return &ctx->elems[i];
    return NULL;
}

TEST(layout_text_size_from_content) {
    fresh(false);
    begin(1);
    bare_text("hello", .font = fake, .size = 20);
    bare_ctx_end(ctx, NULL);
    const BareElem *e = find_text(0);
    CHECK(e != NULL);
    CHECK_NEAR(e->rect.w, 50, 1e-4);    /* 5 x 10 px */
    CHECK_NEAR(e->rect.h, 26, 1e-4);    /* 20 x 1.3 */
}

TEST(layout_text_wraps_in_a_narrow_column) {
    fresh(false);
    begin(1);
    bare_column(.width = 60) {
        bare_text("aaa bbb ccc ddd", .font = fake, .size = 10, .line_height = 2);
    }
    bare_ctx_end(ctx, NULL);
    const BareElem *e = find_text(0);
    CHECK_NEAR(e->rect.w, 60, 1e-4);   /* fit-content: no wider than the column */
    CHECK(e->text->line_count == 2);   /* "aaa bbb ccc" is 55 and fits; "ddd" goes below */
    CHECK_NEAR(e->rect.h, 40, 1e-4);
    const BareElem *col = &ctx->elems[e->parent];
    CHECK_NEAR(col->rect.h, 40, 1e-4); /* the column grows to the wrapped height */
}

TEST(layout_text_shrinks_in_a_row_to_its_longest_word) {
    fresh(false);
    begin(1);
    bare_row(.width = 100) {
        bare_box(.width = 70, .height = 10);
        bare_text("aa bbbb cc", .font = fake, .size = 10);   /* 50 wide; longest word 20 */
    }
    bare_ctx_end(ctx, NULL);
    const BareElem *e = find_text(0);
    CHECK_NEAR(e->rect.w, 30, 1e-4);
    CHECK(e->text->line_count == 3);   /* "aa bbbb" is 35 > 30, "bbbb cc" too */
}

TEST(layout_text_alignment_in_emit) {
    fresh(false);
    begin(1);
    bare_column(.width = 100, .align = BARE_STRETCH) {
        bare_text("ab", .font = fake, .size = 10, .align = BARE_END);
    }
    const BareDrawList *l = bare_ctx_end(ctx, NULL);
    CHECK(l->cmd_count == 1 && l->cmds[0].kind == BARE_CMD_TEXT);
    const BareTextCmd *t = &l->cmds[0].as.text;
    CHECK(t->count == 2);
    CHECK_NEAR(t->glyphs[0].dst.x, 90, 1e-4);   /* 100 - 10 */
    CHECK_NEAR(t->glyphs[1].dst.x, 95, 1e-4);
}

/* ---- emit and the atlas ------------------------------------------------------- */

TEST(emit_glyph_quads_and_baseline) {
    fresh(false);
    begin(1);
    bare_text("a b", .font = fake, .size = 10, .line_height = 2);
    const BareDrawList *l = bare_ctx_end(ctx, NULL);
    CHECK(l->cmd_count == 1);
    const BareTextCmd *t = &l->cmds[0].as.text;
    CHECK(t->count == 2);   /* the space draws nothing */
    CHECK(t->atlas != 0);
    /* line 20 tall, font box 8 + 2: half-leading 5, baseline at 5 + 8 = 13; glyph 5x7 sits on it */
    CHECK_NEAR(t->glyphs[0].dst.x, 0, 1e-4);
    CHECK_NEAR(t->glyphs[0].dst.y, 6, 1e-4);
    CHECK_NEAR(t->glyphs[0].dst.w, 5, 1e-4);
    CHECK_NEAR(t->glyphs[0].dst.h, 7, 1e-4);
    CHECK_NEAR(t->glyphs[1].dst.x, 10, 1e-4);
    CHECK(t->glyphs[0].uv.w > 0 && t->glyphs[0].uv.w <= 1 && t->glyphs[0].uv.x + t->glyphs[0].uv.w <= 1);
}

TEST(emit_text_colour_is_inherited) {
    fresh(false);
    begin(1);
    bare_column(.text_color = BARE_RGB(255, 0, 0)) {
        bare_row() { bare_text("x", .font = fake); }
        bare_text("y", .font = fake, .color = BARE_RGB(0, 0, 255));
    }
    bare_text("z", .font = fake);
    const BareDrawList *l = bare_ctx_end(ctx, NULL);
    CHECK(l->cmd_count == 3);
    CHECK_NEAR(l->cmds[0].as.text.color.r, 1, 1e-6);
    CHECK_NEAR(l->cmds[0].as.text.color.b, 0, 1e-6);
    CHECK_NEAR(l->cmds[1].as.text.color.b, 1, 1e-6);
    CHECK_NEAR(l->cmds[1].as.text.color.r, 0, 1e-6);
    CHECK_NEAR(l->cmds[2].as.text.color.g, 1, 1e-6);   /* default: white */
}

TEST(emit_physical_size_at_2x) {
    fresh(false);
    begin(2);
    bare_text("a", .font = fake, .size = 10);
    const BareDrawList *l = bare_ctx_end(ctx, NULL);
    const BareTextCmd *t = &l->cmds[0].as.text;
    CHECK_NEAR(t->glyphs[0].dst.w, 10, 1e-4);   /* rasterized at 20 px, not stretched */
    CHECK_NEAR(t->glyphs[0].dst.h, 14, 1e-4);
}

TEST(atlas_rasterizes_each_glyph_once) {
    fresh(false);
    begin(1);
    bare_text("abcabc", .font = fake);
    const BareDrawList *l = bare_ctx_end(ctx, NULL);
    CHECK(fake_rasters == 3);
    CHECK(l->upload_count == 1);
    const BareTextureUpload *u = &l->uploads[0];
    CHECK(u->format == BARE_TEX_R8 && u->width == 1024 && u->height == 1024);
    CHECK(u->texture == l->cmds[0].as.text.atlas);
    CHECK(u->w == 1024 && u->h == 1024);   /* a new texture: all of it */

    begin(1);
    bare_text("cab", .font = fake);
    l = bare_ctx_end(ctx, NULL);
    CHECK(fake_rasters == 3);             /* cached */
    CHECK(l->upload_count == 0);          /* nothing new */

    begin(1);
    bare_text("abd", .font = fake);
    l = bare_ctx_end(ctx, NULL);
    CHECK(fake_rasters == 4);
    CHECK(l->upload_count == 1);
    CHECK(l->uploads[0].w == 8 && l->uploads[0].h == 12);   /* just the new glyph (8x12 at 16 px) */
    CHECK(l->uploads[0].stride == 1024);
}

TEST(atlas_sizes_are_cached_separately) {
    fresh(false);
    begin(1);
    bare_text("a", .font = fake, .size = 10);
    bare_text("a", .font = fake, .size = 12);
    bare_ctx_end(ctx, NULL);
    CHECK(fake_rasters == 2);
    begin(2);   /* the same text on a 2x display is new physical sizes */
    bare_text("a", .font = fake, .size = 10);
    bare_ctx_end(ctx, NULL);
    CHECK(fake_rasters == 3);
}

static bool overlaps(const BareGlyphSlot *a, const BareGlyphSlot *b) {
    return a->x < b->x + b->w && b->x < a->x + a->w && a->y < b->y + b->h && b->y < a->y + a->h;
}

static bool atlas_is_tidy(void) {
    int n = 0;
    const BareGlyphSlot *s[4096];
    for (int i = 0; i < ctx->shared->glyph_cap && n < 4096; i++)
        if (ctx->shared->glyphs[i].key && ctx->shared->glyphs[i].w > 0) s[n++] = &ctx->shared->glyphs[i];
    for (int i = 0; i < n; i++) {
        if (s[i]->x < 0 || s[i]->y < 0 || s[i]->x + s[i]->w > ctx->shared->atlas_w || s[i]->y + s[i]->h > ctx->shared->atlas_h)
            return false;
        for (int j = i + 1; j < n; j++)
            if (overlaps(s[i], s[j])) return false;
    }
    return n > 0;
}

TEST(atlas_packing_never_overlaps) {
    fresh(false);
    char line[64];
    for (int frame = 0; frame < 4; frame++) {
        begin(1);
        for (int size = 8; size <= 60; size += 4) {
            int n = 0;
            for (int c = 0; c < 30; c++) line[n++] = (char)('A' + (c + frame * 7) % 58);
            line[n] = 0;
            bare_text(line, .font = fake, .size = (float)size);
        }
        bare_ctx_end(ctx, NULL);
    }
    CHECK(atlas_is_tidy());
    CHECK(ctx->shared->atlas_w == 1024);
}

TEST(atlas_grows_when_full_and_resends_everything) {
    fresh(false);
    fake_glyph_scale = 3;   /* big boxes: 1024x1024 fills quickly */
    char line[2];
    line[1] = 0;
    begin(1);
    for (int c = 0; c < 90; c++) {
        line[0] = (char)(33 + c);
        bare_text(line, .font = fake, .size = 60);   /* 90x126 glyphs */
    }
    const BareDrawList *l = bare_ctx_end(ctx, NULL);
    CHECK(ctx->shared->atlas_w == 2048 && ctx->shared->atlas_h == 2048);
    CHECK(l->upload_count == 1);
    CHECK(l->uploads[0].width == 2048 && l->uploads[0].w == 2048 && l->uploads[0].h == 2048);
    CHECK(atlas_is_tidy());
    /* uvs are normalised by the final size, even for glyphs placed before it grew */
    for (int i = 0; i < l->cmd_count; i++) {
        const BareGlyph *g = &l->cmds[i].as.text.glyphs[0];
        CHECK(g->uv.x + g->uv.w <= 1.0f && g->uv.y + g->uv.h <= 1.0f);
        CHECK_NEAR(g->uv.w * 2048, 90, 1e-3);
    }
    CHECK(log_count == 0);
}

TEST(atlas_full_starts_over_next_frame) {
    fresh(false);
    fake_glyph_scale = 3;
    char line[2];
    line[1] = 0;
    bool more = false;
    begin(1);
    for (int c = 0; c < 400; c++) {   /* more 90x126 boxes than 2048x2048 holds (~ 352) */
        line[0] = (char)(c % 94 + 33);
        bare_text(line, .font = fake, .size = 60.0f + (float)(c / 94) * 0.5f);
    }
    bare_ctx_end(ctx, &more);
    CHECK(log_count == 1);
    CHECK(strstr(last_log, "atlas is full") != NULL);
    CHECK(more);   /* skipped glyphs: another frame is needed */
    begin(1);
    bare_text("A", .font = fake, .size = 60);
    const BareDrawList *l = bare_ctx_end(ctx, &more);
    CHECK(!more);
    CHECK(l->cmd_count == 1 && l->cmds[0].as.text.count == 1);
    CHECK(atlas_is_tidy());
}

/* ---- the real default font ---------------------------------------------------- */

TEST(default_font_widths_match_advances) {
    fresh(true);
    const BareFontBackend *fb = bare_font_backend_stb();
    begin(1);
    bare_text("Hello, world", .size = 16);
    bare_ctx_end(ctx, NULL);
    const BareElem *e = find_text(0);
    CHECK(e && e->text->glyph_count == 12);
    float sum = 0;
    for (int i = 0; i < e->text->glyph_count; i++) sum += e->text->glyphs[i].advance;
    CHECK_NEAR(e->rect.w, sum, 1e-3);
    CHECK(sum > 70 && sum < 110);   /* Inter at 16 px: about 88 */
    CHECK_NEAR(e->rect.h, 16 * 1.3f, 1e-4);
    (void)fb;
    CHECK(log_count == 0);
}

TEST(default_font_kerns) {
    fresh(true);
    begin(1);
    BareTextStyle st = { .size = 100 };
    BareText *av = bare__text_new(ctx, "AV", 2, &st);
    BareText *a = bare__text_new(ctx, "A", 1, &st);
    CHECK(av && a && av->glyph_count == 2);
    CHECK(av->glyphs[0].advance < a->glyphs[0].advance - 1.0f);   /* GPOS pair kerning pulls V in */
    CHECK(av->ascent > 80 && av->ascent < 110 && av->descent > 15 && av->descent < 35);
    bare_ctx_end(ctx, NULL);
}

TEST(default_font_draws_crisp_glyphs) {
    fresh(true);
    begin(1);
    bare_text("Bare", .size = 24);
    const BareDrawList *l = bare_ctx_end(ctx, NULL);
    CHECK(l->cmd_count == 1 && l->cmds[0].as.text.count == 4);
    const BareGlyph *g = l->cmds[0].as.text.glyphs;
    for (int i = 0; i < 4; i++) {
        CHECK(g[i].dst.x == (float)(int)g[i].dst.x);   /* whole pixels when still */
        CHECK(g[i].dst.y == (float)(int)g[i].dst.y);
        CHECK(g[i].dst.w > 5 && g[i].dst.h > 10);
    }
    CHECK(l->upload_count == 1);
    /* the atlas holds real coverage */
    int ink = 0;
    for (int i = 0; i < ctx->shared->atlas_w * 64; i++) ink += ctx->shared->atlas[i] > 128;
    CHECK(ink > 50);
}

TEST(textf_formats) {
    fresh(false);
    begin(1);
    bare_textf("%d-%s", 42, "ok");
    bare_ctx_end(ctx, NULL);
    const BareElem *e = find_text(0);
    CHECK(e && e->text->len == 5 && memcmp(e->text->str, "42-ok", 5) == 0);
}

TEST(bad_font_data_falls_back) {
    fresh(false);
    BareFont f = bare_font_from_memory("nope", 4);
    CHECK(f == 0);
    CHECK(log_count == 1);
    CHECK(bare_font_load("does/not/exist.ttf") == 0);
    CHECK(log_count == 2);
}

TEST(text_state_and_hits) {
    fresh(false);
    begin(1);
    bare_text("click", .id = BARE_ID("t"), .font = fake, .size = 10);
    bare_ctx_end(ctx, NULL);
    begin(1);
    BareState s = bare_text("click", .id = BARE_ID("t"), .font = fake, .size = 10);
    bare_ctx_end(ctx, NULL);
    CHECK_NEAR(s.rect.w, 25, 1e-4);
    CHECK_NEAR(s.rect.h, 13, 1e-4);
}

/* ---- images -------------------------------------------------------------------- */

TEST(image_load_decodes_png) {
    fresh(false);
    BareImage im = bare_image_load(BARE_TEST_ASSETS "avatar.png");
    CHECK(im != 0);
    BareVec2 size = bare_image_size(im);
    CHECK(size.x == 192 && size.y == 192);
    begin(1);
    const BareDrawList *l = bare_ctx_end(ctx, NULL);
    CHECK(l->op_count == 2);
    CHECK(l->ops[0].kind == BARE_GPU_IMAGE_CREATE && l->ops[1].kind == BARE_GPU_IMAGE_UPLOAD);
    const unsigned char *px = l->ops[1].as.image.pixels;
    CHECK(px && px[3] == 255);   /* opaque RGBA8 */
    CHECK(bare_image_load("missing.png") == 0);
    CHECK(log_count == 1 && strstr(last_log, "missing.png"));
}

/* ---- formatting options --------------------------------------------------------- */

static BareText *wrap_style(const char *s, float width, BareTextStyle st) {
    st.font = fake;
    st.size = 10;
    BareText *t = bare__text_new(ctx, s, (int)strlen(s), &st);
    bare__text_wrap(ctx, t, width);
    return t;
}

TEST(transform_changes_case_keeping_byte_offsets) {
    fresh(false);
    begin(1);
    /* sharp s (c3 9f) has no one-letter capital; the division sign (c3 b7) isn't a letter */
    BareText *t = wrap_style("Stra\xc3\x9f" "e \xc3\xa9t\xc3\xa9 \xc3\xb7", 400,
                             (BareTextStyle){ .transform = BARE_UPPERCASE });
    CHECK(strcmp(t->str, "STRA\xc3\x9f" "E \xc3\x89T\xc3\x89 \xc3\xb7") == 0);
    t = wrap_style("\xc3\x89T\xc3\x89 OK \xc3\x97", 400, (BareTextStyle){ .transform = BARE_LOWERCASE });
    CHECK(strcmp(t->str, "\xc3\xa9t\xc3\xa9 ok \xc3\x97") == 0);
    bare_ctx_end(ctx, NULL);
}

TEST(letter_spacing_widens_every_character) {
    fresh(false);
    begin(1);
    BareText *t = wrap_style("abc", 400, (BareTextStyle){ .letter_spacing = 2 });
    CHECK_NEAR(t->max_line, 21, 1e-4);   /* (5 + 2) x 3, after the last one too, as in CSS */
    CHECK_NEAR(t->lines[0].width, 21, 1e-4);
    t = wrap_style("abcd", 400, (BareTextStyle){ .letter_spacing = -1 });
    CHECK_NEAR(t->max_line, 16, 1e-4);
    bare_ctx_end(ctx, NULL);
}

TEST(max_lines_cuts_and_ellipsis_ends_the_last_line) {
    fresh(false);
    begin(1);
    BareText *t = wrap_style("aaa bbb ccc ddd", 35, (BareTextStyle){ .max_lines = 1 });
    CHECK(t->line_count == 1 && line_is(t, 0, "aaa bbb") && !t->lines[0].cut);
    t = wrap_style("aaa bbb ccc ddd", 35, (BareTextStyle){ .max_lines = 1, .ellipsis = true });
    CHECK(t->line_count == 1 && line_is(t, 0, "aaa bb") && t->lines[0].cut);
    CHECK_NEAR(t->lines[0].width, 35, 1e-4);   /* 30 + the ellipsis */
    CHECK_NEAR(bare__text_height(t), 13, 1e-4);
    t = wrap_style("aaa bbb", 35, (BareTextStyle){ .max_lines = 2, .ellipsis = true });
    CHECK(t->line_count == 1 && !t->lines[0].cut);   /* nothing was cut: no ellipsis */
    t = wrap_style("aaa bbb ccc", 37, (BareTextStyle){ .max_lines = 1, .ellipsis = true });
    CHECK(line_is(t, 0, "aaa bbb") || line_is(t, 0, "aaa bb"));
    CHECK(t->lines[0].width <= 37 + 1e-4);
    bare_ctx_end(ctx, NULL);
}

TEST(nowrap_ellipsis_cuts_at_the_width_and_can_be_squeezed) {
    fresh(false);
    begin(1);
    BareText *t = wrap_style("hello world", 30, (BareTextStyle){ .nowrap = true, .ellipsis = true });
    CHECK(t->line_count == 1 && line_is(t, 0, "hello") && t->lines[0].cut);   /* no space before the dots */
    t = wrap_style("hello", 30, (BareTextStyle){ .nowrap = true, .ellipsis = true });
    CHECK(!t->lines[0].cut);
    bare_ctx_end(ctx, NULL);

    begin(1);
    bare_row(.width = 40) {
        bare_text("hello world", .font = fake, .size = 10, .nowrap = true, .ellipsis = true);
    }
    bare_ctx_end(ctx, NULL);
    const BareElem *e = find_text(0);
    CHECK_NEAR(e->rect.w, 40, 1e-4);   /* shrank to the row instead of overflowing it */
    CHECK(line_is(e->text, 0, "hello w") && e->text->lines[0].cut);
}

TEST(word_ellipsis_keeps_whole_words_when_cutting) {
    fresh(false);
    begin(1);
    BareTextStyle st = { .max_lines = 1, .ellipsis = true, .word_ellipsis = true };
    BareText *t = wrap_style("aaa bbb ccc", 35, st);
    CHECK(t->line_count == 1 && line_is(t, 0, "aaa") && t->lines[0].cut);
    CHECK(t->lines[0].width <= 35);
    st.max_lines = 2;
    t = wrap_style("aaaa bbbb cccc dddd eeee", 45, st);
    CHECK(t->line_count == 2 && line_is(t, 0, "aaaa bbbb"));
    CHECK(line_is(t, 1, "cccc") && t->lines[1].cut);
    bare_ctx_end(ctx, NULL);
}

TEST(word_ellipsis_marks_an_oversized_word) {
    fresh(false);
    begin(1);
    BareTextStyle st = { .max_lines = 2, .ellipsis = true, .word_ellipsis = true };
    BareText *t = wrap_style("abcdefghij", 22, st);
    CHECK(t->line_count == 1 && line_is(t, 0, "abc") && t->lines[0].cut);
    CHECK(t->min_word <= 22);
    t = wrap_style("abcdefghij", 22, (BareTextStyle){ .word_ellipsis = true });
    CHECK(t->line_count == 1 && t->lines[0].cut);
    t = wrap_style("verylongword next", 22, st);
    CHECK(t->line_count == 2 && t->lines[0].cut && line_is(t, 1, "next"));
    st.max_lines = 4;
    t = wrap_style("cord-2026-03-28", 30, st);
    CHECK(t->line_count == 3 && line_is(t, 0, "cord-") && line_is(t, 1, "2026-") &&
          line_is(t, 2, "03-28"));
    bare_ctx_end(ctx, NULL);
}

TEST(emit_draws_the_ellipsis_and_lines) {
    fresh(false);
    begin(1);
    bare_column(.width = 30) {
        bare_text("hello world", .font = fake, .size = 10, .nowrap = true, .ellipsis = true);
    }
    const BareDrawList *l = bare_ctx_end(ctx, NULL);
    CHECK(l->cmd_count == 1 && l->cmds[0].as.text.count == 6);   /* hello + the ellipsis glyph */
    CHECK_NEAR(l->cmds[0].as.text.glyphs[5].dst.x, 25, 1e-4);

    begin(1);
    bare_text("ab", .font = fake, .size = 10, .underline = true, .strike = true);
    l = bare_ctx_end(ctx, NULL);
    CHECK(l->cmd_count == 3 && l->cmds[1].kind == BARE_CMD_RECT && l->cmds[2].kind == BARE_CMD_RECT);
    /* line 13 tall: half-leading 1.5, baseline 9.5; bars a pixel thick, on whole pixels */
    const BareRect u = l->cmds[1].as.rect.rect, k = l->cmds[2].as.rect.rect;
    CHECK_NEAR(u.x, 0, 1e-4); CHECK_NEAR(u.w, 10, 1e-4); CHECK_NEAR(u.y, 10, 1e-4); CHECK_NEAR(u.h, 1, 1e-4);
    CHECK_NEAR(k.y, 6, 1e-4); CHECK_NEAR(k.h, 1, 1e-4);
}

TEST(text_opacity_and_absolute_position) {
    fresh(false);
    begin(1);
    bare_row(.width = 200, .height = 100) {
        bare_text("ab", .font = fake, .size = 10, .opacity = 0.5f, .position = BARE_ABSOLUTE,
                  .anchor = BARE_BOTTOM_RIGHT, .x = -4, .y = -2);
    }
    bare_ctx_end(ctx, NULL);
    const BareElem *e = find_text(0);
    CHECK_NEAR(e->rect.x, 200 - 10 - 4, 1e-4);
    CHECK_NEAR(e->rect.y, 100 - 13 - 2, 1e-4);
    CHECK_NEAR(e->opacity, 0.5f, 1e-4);
}

TEST(weight_and_italic_pick_the_family_face) {
    fresh(false);
    BareFont semi = bare_font_from_memory("FAKE", 4), bold = bare_font_from_memory("FAKE", 4);
    BareFont italic = bare_font_from_memory("FAKE", 4);
    bare_font_add_face(fake, bold, BARE_BOLD, false);
    bare_font_add_face(fake, semi, BARE_SEMIBOLD, false);
    bare_font_add_face(fake, italic, BARE_REGULAR, true);
    begin(1);
    bare_text("a", .font = fake, .size = 10);
    bare_text("b", .font = fake, .size = 10, .weight = BARE_BOLD);
    bare_text("c", .font = fake, .size = 10, .weight = 800);          /* nearest heavier: bold */
    bare_text("d", .font = fake, .size = 10, .weight = BARE_MEDIUM);  /* CSS: 500 takes 400 before 600 */
    bare_text("e", .font = fake, .size = 10, .italic = true);
    bare_ctx_end(ctx, NULL);
    CHECK(find_text(0)->text->runs[0].font == fake);
    CHECK(find_text(1)->text->runs[0].font == bold);
    CHECK(find_text(2)->text->runs[0].font == bold);
    CHECK(find_text(3)->text->runs[0].font == fake);
    CHECK(find_text(4)->text->runs[0].font == italic);
}

TEST(spans_make_runs_in_one_flow) {
    fresh(false);
    BareFont bold = bare_font_from_memory("FAKE", 4);
    bare_font_add_face(fake, bold, BARE_BOLD, false);
    begin(1);
    bare_column(.width = 400) {
        bare_paragraph(.font = fake, .size = 10) {
            bare_span("ab ");
            bare_span("cd", .weight = BARE_BOLD, .color = BARE_RGB(255, 0, 0));
            bare_span(" ef", .size = 20);
        }
    }
    bare_ctx_end(ctx, NULL);
    const BareText *t = find_text(0)->text;
    CHECK(t->run_count == 3 && t->line_count == 1);
    CHECK(t->runs[1].start == 3 && t->runs[1].font == bold && t->runs[1].color.r == 255);
    CHECK(t->runs[2].start == 5 && t->runs[2].size == 20);
    CHECK_NEAR(find_text(0)->rect.w, 5 * 5 + 3 * 10, 1e-4);   /* "ab cd" at 5 px, " ef" at 10 px */
}

TEST(text_shadow_draws_first_moved_and_blurred) {
    fresh(false);
    begin(1);
    bare_text("ab", .font = fake, .size = 10, .shadow = { 2, 3, 4, 0, { 0, 0, 0, 128 } });
    const BareDrawList *l = bare_ctx_end(ctx, NULL);
    CHECK(l->cmd_count == 2);
    const BareTextCmd *sh = &l->cmds[0].as.text, *tx = &l->cmds[1].as.text;
    CHECK(sh->count == 2 && tx->count == 2);
    CHECK_NEAR(sh->blur, 4, 1e-4);
    CHECK_NEAR(tx->blur, 0, 1e-4);
    CHECK_NEAR(sh->glyphs[0].dst.x - tx->glyphs[0].dst.x, 2, 1e-4);
    CHECK_NEAR(sh->glyphs[0].dst.y - tx->glyphs[0].dst.y, 3, 1e-4);
    CHECK_NEAR(sh->color.a, 128 / 255.0f, 1e-3);
}

/* ---- fallback fonts ------------------------------------------------------------ */

static int mapped, unmapped;
static const void *fake_map(const char *path, size_t *size) {
    if (strcmp(path, "cjk") != 0) return NULL;
    mapped++;
    *size = 4;
    return "FAKE";
}
static void fake_unmap(const void *data, size_t size) { (void)data; (void)size; unmapped++; }

/* A context whose `fake` font has Latin only. */
static void fresh_latin(void) {
    if (ctx) bare_ctx_destroy(ctx);
    BareConfig cfg;
    memset(&cfg, 0, sizeof cfg);
    cfg.fonts = &fake_backend;
    cfg.map_file = fake_map;
    cfg.unmap_file = fake_unmap;
    ctx = bare_ctx_create(&cfg);
    bare_ctx_set_log(ctx, capture_log, NULL);
    bare_ctx_make_current(ctx);
    fake = bare_font_from_memory("LATN", 4);
    mapped = unmapped = log_count = 0;
}

TEST(fallback_font_loads_on_the_first_missing_character) {
    fresh_latin();
    BareFont gone = bare_font_later("nothing"), cjk = bare_font_later("cjk");
    CHECK(cjk != 0);
    bare_font_add_fallback(gone);
    bare_font_add_fallback(cjk);
    begin(1);
    BareText *t = wrap("abc", 100, false);
    CHECK(t->gface == NULL && mapped == 0);
    t = wrap("a\xE4\xB8\xAD" "b\n", 100, false);   /* a 中 b */
    CHECK(mapped == 1 && log_count == 1);               /* the missing file is told once */
    CHECK(t->glyph_count == 4);
    CHECK(t->gface && t->gface[0] == 0 && t->gface[1] == cjk + 1 && t->gface[2] == 0 && t->gface[3] == 0);
    CHECK(t->glyphs[1].glyph == 0x4E2D && t->glyphs[1].cluster == 1);
    CHECK_NEAR(t->lines[0].width, 20, 0.01f);            /* the fallback's own width */
    CHECK_NEAR(t->lines[0].h, 13, 0.01f);                /* and the line's height as it was */
    t = wrap("\xE4\xB8\xAD", 100, false);
    CHECK(mapped == 1 && log_count == 1);
    bare_ctx_end(ctx, NULL);
    int n = 0;
    unsigned char *px = bare_text_pixels("\xE4\xB8\xAD", fake, 10, &n, NULL, NULL, NULL, NULL);
    CHECK(px != NULL && n > 0);
    bare_free(px);
    bare_free(NULL);
    bare_ctx_destroy(ctx);
    ctx = NULL;
    CHECK(unmapped == 1);
}

TEST(fallback_draws_with_its_own_face_and_weight) {
    fresh_latin();
    BareFont cjk = bare_font_later("cjk"), bold = bare_font_later("cjk");
    bare_font_add_face(cjk, bold, BARE_BOLD, false);
    bare_font_add_fallback(cjk);
    begin(1);
    BareTextStyle st = { .font = fake, .size = 10, .weight = BARE_BOLD };
    BareText *t = bare__text_new(ctx, "\xE4\xB8\xAD", 3, &st);
    CHECK(t->gface && t->gface[0] == cjk + 1);           /* `fake` has no bold, so nothing says bold here */
    bare_font_add_face(fake, bare_font_from_memory("LATN", 4), BARE_BOLD, false);
    t = bare__text_new(ctx, "\xE4\xB8\xAD", 3, &st);
    CHECK(t->gface && t->gface[0] == bold + 1);
    bare_text("\xE4\xB8\xAD", .font = fake, .size = 10);
    const BareDrawList *l = bare_ctx_end(ctx, NULL);
    int glyphs = 0;
    for (int i = 0; i < l->cmd_count; i++)
        if (l->cmds[i].kind == BARE_CMD_TEXT) glyphs += l->cmds[i].as.text.count;
    CHECK(glyphs == 1);
}

TEST(chinese_wraps_between_characters) {
    fresh_latin();
    bare_font_add_fallback(bare_font_later("cjk"));
    begin(1);
    /* 中中中。中 at three characters a line: the full stop doesn't start a line */
    const char *z = "\xE4\xB8\xAD";
    char s[64];
    snprintf(s, sizeof s, "%s%s%s\xE3\x80\x82%s", z, z, z, z);
    BareText *t = wrap(s, 30, false);
    CHECK(t->line_count == 2);
    CHECK(t->lines[0].count == 2);
    CHECK(t->lines[1].count == 3);
    CHECK_NEAR(t->min_word, 20, 0.01f);
    snprintf(s, sizeof s, "ab cd%s%s", z, z);            /* the line fills up before the Chinese part breaks */
    t = wrap(s, 36, false);
    CHECK(t->line_count == 2);
    CHECK(t->lines[0].count == 6);
    bare_ctx_end(ctx, NULL);
}

/* ---- right-to-left text -------------------------------------------------------------- */

#define ALEF "\xD7\x90"       /* Hebrew, two bytes each */
#define BET  "\xD7\x91"
#define GIMEL "\xD7\x92"

TEST(rtl_runs_are_reversed_and_the_extension_stays_right) {
    fresh(false);
    begin(1);
    BareText *t = wrap("abc", 1000, false);
    CHECK(t->level == NULL && t->vx == NULL);
    t = wrap(ALEF BET ".txt", 1000, false);
    CHECK(t->vx != NULL && t->glyph_count == 6);
    CHECK_NEAR(t->vx[0], 5, 0.01f);
    CHECK_NEAR(t->vx[1], 0, 0.01f);
    for (int g = 2; g < 6; g++) CHECK_NEAR(t->vx[g], 5.0f * (float)g, 0.01f);
    t = wrap(ALEF " 12 " BET, 1000, false);              /* the number keeps its order inside the run */
    CHECK_NEAR(t->vx[0], 25, 0.01f);
    CHECK_NEAR(t->vx[2], 10, 0.01f);
    CHECK_NEAR(t->vx[3], 15, 0.01f);
    CHECK_NEAR(t->vx[5], 0, 0.01f);
    t = wrap("a\xE2\x80\xAE" "bc", 1000, false);         /* an override can't disguise a name */
    CHECK(t->vx == NULL);
    bare_ctx_end(ctx, NULL);
}

TEST(rtl_brackets_are_turned_round) {
    fresh(false);
    begin(1);
    BareText *t = wrap(ALEF " (2).b", 1000, false);
    CHECK(t->glyphs[2].glyph == ')' && t->glyphs[4].glyph == '(');
    CHECK(t->vx[4] < t->vx[3] && t->vx[3] < t->vx[2] && t->vx[2] < t->vx[0] && t->vx[0] < t->vx[5]);
    CHECK(t->str[3] == '(');                             /* the text itself stays */
    t = wrap("a (" ALEF ")", 1000, false);
    CHECK(t->glyphs[2].glyph == '(' && t->glyphs[4].glyph == ')');
    bare_ctx_end(ctx, NULL);
}

TEST(rtl_carets_clicks_and_selections_follow_the_screen) {
    fresh(false);
    begin(1);
    BareText *t = wrap("ab" ALEF BET GIMEL "cd", 1000, false);   /* a b g b a c d; bytes 0 1 2 4 6 8 9 */
    bool up;
    CHECK_NEAR(bare__text_caret(t, 2, false, 1000).x, 10, 0.01f);
    CHECK_NEAR(bare__text_caret(t, 4, false, 1000).x, 20, 0.01f);
    CHECK_NEAR(bare__text_caret(t, 8, false, 1000).x, 10, 0.01f);
    CHECK_NEAR(bare__text_caret(t, 9, false, 1000).x, 30, 0.01f);
    CHECK(bare__text_hit(t, 11, 1, 1000, &up) == 8);     /* the left half of gimel: after it */
    CHECK(bare__text_hit(t, 14, 1, 1000, &up) == 6);
    CHECK(bare__text_hit(t, 24, 1, 1000, &up) == 2);
    CHECK(bare__text_hit(t, 500, 1, 1000, &up) == 10);
    BareRect r[8];
    CHECK(bare__text_range_rects(t, 0, 10, 1000, r, 8) == 1);
    CHECK_NEAR(r[0].w, 35, 0.01f);
    CHECK(bare__text_range_rects(t, 1, 4, 1000, r, 8) == 2);     /* b and alef are apart */
    CHECK_NEAR(r[0].x, 5, 0.01f);
    CHECK_NEAR(r[1].x, 20, 0.01f);
    int at = 10, steps = 0;                              /* Left always goes left, and gets to the start */
    float x = bare__text_caret(t, at, false, 1000).x;
    while (at != 0 && steps++ < 20) {
        at = bare__text_step(t, at, false, -1, &up);
        float to = bare__text_caret(t, at, up, 1000).x;
        CHECK(to < x);
        x = to;
    }
    CHECK(at == 0 && steps == 6);                        /* one less than the characters: the run has one place at its ends */
    for (steps = 0; at != 10 && steps < 20; steps++) at = bare__text_step(t, at, false, 1, &up);
    CHECK(at == 10 && steps == 6);
    CHECK(bare__text_step(wrap("ab", 1000, false), 1, false, 1, &up) == -1);
    bare_ctx_end(ctx, NULL);
}

TEST(rtl_text_wraps_and_cuts) {
    fresh(false);
    begin(1);
    BareText *t = wrap(ALEF BET " " GIMEL ALEF, 12, false);
    CHECK(t->line_count == 2);
    CHECK_NEAR(t->vx[1], 0, 0.01f);
    CHECK_NEAR(t->vx[0], 5, 0.01f);
    CHECK_NEAR(t->vx[4], 0, 0.01f);
    BareTextStyle st = { .size = 10, .font = fake, .nowrap = true, .ellipsis = true };
    t = bare__text_new(ctx, ALEF BET GIMEL ALEF BET, 10, &st);
    bare__text_wrap(ctx, t, 20);
    CHECK(t->lines[0].cut);
    CHECK_NEAR(t->lines[0].ell_x, 0, 0.01f);             /* where the reader comes to the cut */
    CHECK_NEAR(t->vx[0] + 5, t->lines[0].width, 0.01f);
    bare_ctx_end(ctx, NULL);
}

/* With a real font, where this computer has one. */
static uint32_t one_glyph(BareFont f, const char *s) {
    BareTextStyle st = { .size = 20, .font = f };
    BareText *t = bare__text_new(ctx, s, (int)strlen(s), &st);
    return t->glyphs[0].glyph;
}

TEST(arabic_letters_join) {
    fresh(true);
    BareFont f = bare_font_load("C:/Windows/Fonts/segoeui.ttf");
    if (!f) { printf("    (no Arabic font here)\n"); return; }
    begin(1);
    BareTextStyle st = { .size = 20, .font = f, .nowrap = true };
#define BEH "\xD8\xA8"
    BareText *t = bare__text_new(ctx, BEH BEH BEH, 6, &st);
    CHECK(t->glyph_count == 3);
    CHECK(t->glyphs[0].glyph == one_glyph(f, "\xEF\xBA\x91"));       /* initial U+FE91 */
    CHECK(t->glyphs[1].glyph == one_glyph(f, "\xEF\xBA\x92"));       /* medial U+FE92 */
    CHECK(t->glyphs[2].glyph == one_glyph(f, "\xEF\xBA\x90"));       /* final U+FE90 */
    t = bare__text_new(ctx, BEH "\xD9\x8E" BEH, 6, &st);             /* a mark between them doesn't part them */
    CHECK(t->glyphs[0].glyph == one_glyph(f, "\xEF\xBA\x91") && t->glyphs[2].glyph == one_glyph(f, "\xEF\xBA\x90"));
    CHECK_NEAR(t->glyphs[1].advance, 0, 1e-6);
    CHECK(t->glyphs[1].x_offset != 0 || t->glyphs[1].y_offset != 0);
    t = bare__text_new(ctx, "\xD8\xAF" BEH, 4, &st);                 /* dal joins only to the letter before it */
    CHECK(t->glyphs[1].glyph == one_glyph(f, "\xEF\xBA\x8F"));
    t = bare__text_new(ctx, "\xD9\x84\xD8\xA7", 4, &st);             /* lam-alef: one glyph, two characters */
    CHECK(t->glyph_count == 2 && t->glyphs[0].glyph == one_glyph(f, "\xEF\xBB\xBB"));
    CHECK_NEAR(t->glyphs[0].advance, t->glyphs[1].advance, 1e-4);

    BareSpanIn spans[2] = { { 0, { .size = 20, .font = f } }, { 2, { .size = 20, .font = f, .color = BARE_RGB(255, 0, 0) } } };
    t = bare__text_runs(ctx, BEH BEH, 4, &st, spans, 2);             /* a colour doesn't part them either */
    CHECK(t->glyphs[0].glyph == one_glyph(f, "\xEF\xBA\x91") && t->glyphs[1].glyph == one_glyph(f, "\xEF\xBA\x90"));
    CHECK(t->grun[0] == 0 && t->grun[1] == 1);

    bare_font_add_fallback(f);                                       /* from a font without Arabic: the same */
    st.font = 0;
    t = bare__text_new(ctx, "a" BEH BEH, 5, &st);
    CHECK(t->gface && t->gface[0] == 0 && t->gface[1] == f + 1 && t->gface[2] == f + 1);
    CHECK(t->glyphs[1].glyph == one_glyph(f, "\xEF\xBA\x91") && t->glyphs[2].glyph == one_glyph(f, "\xEF\xBA\x90"));
    bare_ctx_end(ctx, NULL);
}

TEST(indian_syllables) {
    fresh(true);
    BareFont f = bare_font_load("C:/Windows/Fonts/Nirmala.ttc");
    if (!f) f = bare_font_load("C:/Windows/Fonts/Nirmala.ttf");
    if (!f) { printf("    (no Indian font here)\n"); return; }
    begin(1);
    BareTextStyle st = { .size = 20, .font = f, .nowrap = true };
    BareText *t = bare__text_new(ctx, "\xE0\xA4\xB9\xE0\xA4\xBF", 6, &st);        /* hi: the vowel is written before the letter */
    CHECK(t->glyph_count == 2);
    CHECK_NEAR(t->glyphs[0].x_offset, t->glyphs[1].advance, 1e-3);
    CHECK_NEAR(t->glyphs[1].x_offset, -t->glyphs[0].advance, 1e-3);
    t = bare__text_new(ctx, "\xE0\xA4\xA8\xE0\xA5\x8D\xE0\xA4\xA6\xE0\xA4\xBF\xE0\xA4\x95", 15, &st);   /* ndi: half na, i before both */
    CHECK(t->glyph_count == 5 && t->glyphs[0].glyph != one_glyph(f, "\xE0\xA4\xA8") && t->glyphs[1].advance == 0);
    CHECK(t->glyphs[0].x_offset > 0 && t->glyphs[2].x_offset > 0 && t->glyphs[3].x_offset < 0);
    CHECK_NEAR(t->glyphs[4].x_offset, 0, 1e-3);
    t = bare__text_new(ctx, "\xE0\xA4\x95\xE0\xA4\xA8\xE0\xA5\x8D", 9, &st);                /* na and a virama at the end: it stays */
    CHECK(t->glyphs[2].glyph == one_glyph(f, "\xE0\xA5\x8D"));
    float wide = bare__text_new(ctx, "\xE0\xA4\x95\xE0\xA4\xB0\xE0\xA5\x8D\xE0\xA4\xAE", 12, &st)->max_line;   /* rma: the reph is over the letter, not next to it */
    CHECK_NEAR(wide, bare__text_new(ctx, "\xE0\xA4\x95\xE0\xA4\xAE", 6, &st)->max_line, 1.5);

    bare_font_add_fallback(f);                       /* from a fallback: the same */
    float x = bare__text_new(ctx, "\xE0\xA4\xA8\xE0\xA5\x8D\xE0\xA4\xA6\xE0\xA4\xBF\xE0\xA4\x95", 15, &st)->max_line;
    st.font = 0;
    t = bare__text_new(ctx, "\xE0\xA4\xA8\xE0\xA5\x8D\xE0\xA4\xA6\xE0\xA4\xBF\xE0\xA4\x95", 15, &st);
    CHECK(t->gface && t->gface[0] == f + 1 && t->gface[3] == f + 1 && t->glyphs[3].x_offset < 0);
    CHECK_NEAR(t->max_line, x, 1e-3);
    bare_ctx_end(ctx, NULL);
}

TEST(invisible_characters_take_no_room) {
    fresh(true);
    begin(1);
    BareTextStyle st = { .size = 20, .nowrap = true };
    BareText *t = bare__text_new(ctx, "a\xEF\xB8\x8F" "b\xE2\x80\x8E", 8, &st);   /* VS16 and a left-to-right mark */
    CHECK(t->glyph_count == 4 && t->glyphs[1].advance == 0 && t->glyphs[3].advance == 0);
    bare_ctx_end(ctx, NULL);
}

TEST(text_pixels_as_a_window_shows_it) {
    fresh(true);
    BareFont f = bare_font_load("C:/Windows/Fonts/segoeui.ttf");
    if (!f) { printf("    (no Arabic font here)\n"); return; }
    bare_font_add_fallback(f);
    begin(1);
    int w1, w2, h;
    float a1, a2;
    unsigned char *joined = bare_text_pixels(BEH BEH BEH, 0, 40, &w1, &h, NULL, NULL, &a1);
    unsigned char *apart = bare_text_pixels(BEH, 0, 40, &w2, &h, NULL, NULL, &a2);
    CHECK(joined && apart && a1 < a2 * 2.5f);
    bare_free(joined);
    bare_free(apart);
    /* alef stands up; beh lies down. Alef comes first, so it is at the right */
    unsigned char *p = bare_text_pixels("\xD8\xA7" BEH, 0, 40, &w1, &h, NULL, NULL, NULL);
    CHECK(p != NULL);
    int left = 0, right = 0;
    for (int y = 0; p && y < h / 3; y++) for (int i = 0; i < w1; i++) *(i < w1 / 2 ? &left : &right) += p[y * w1 + i];
    CHECK(right > left * 4 && right > 0);
    bare_free(p);
    bare_ctx_end(ctx, NULL);
}

int main(void) {
    RUN(utf8_valid_sequences);
    RUN(indian_syllables);
    RUN(invisible_characters_take_no_room);
    RUN(text_pixels_as_a_window_shows_it);
    RUN(utf8_invalid_bytes_become_replacement_characters);
    RUN(wrap_at_spaces);
    RUN(wrap_exact_width_fits);
    RUN(wrap_long_word_breaks_inside);
    RUN(wrap_after_hyphens);
    RUN(wrap_spaces_hang_and_vanish_at_line_starts);
    RUN(wrap_newlines_and_empty_lines);
    RUN(wrap_nowrap_keeps_one_line);
    RUN(wrap_empty_text_is_one_line);
    RUN(text_width_is_one_line);
    RUN(layout_text_size_from_content);
    RUN(layout_text_wraps_in_a_narrow_column);
    RUN(layout_text_shrinks_in_a_row_to_its_longest_word);
    RUN(layout_text_alignment_in_emit);
    RUN(emit_glyph_quads_and_baseline);
    RUN(emit_text_colour_is_inherited);
    RUN(emit_physical_size_at_2x);
    RUN(atlas_rasterizes_each_glyph_once);
    RUN(atlas_sizes_are_cached_separately);
    RUN(atlas_packing_never_overlaps);
    RUN(atlas_grows_when_full_and_resends_everything);
    RUN(atlas_full_starts_over_next_frame);
    RUN(default_font_widths_match_advances);
    RUN(default_font_kerns);
    RUN(default_font_draws_crisp_glyphs);
    RUN(textf_formats);
    RUN(bad_font_data_falls_back);
    RUN(text_state_and_hits);
    RUN(image_load_decodes_png);
    RUN(transform_changes_case_keeping_byte_offsets);
    RUN(letter_spacing_widens_every_character);
    RUN(max_lines_cuts_and_ellipsis_ends_the_last_line);
    RUN(nowrap_ellipsis_cuts_at_the_width_and_can_be_squeezed);
    RUN(word_ellipsis_keeps_whole_words_when_cutting);
    RUN(word_ellipsis_marks_an_oversized_word);
    RUN(emit_draws_the_ellipsis_and_lines);
    RUN(text_opacity_and_absolute_position);
    RUN(weight_and_italic_pick_the_family_face);
    RUN(spans_make_runs_in_one_flow);
    RUN(text_shadow_draws_first_moved_and_blurred);
    RUN(fallback_font_loads_on_the_first_missing_character);
    RUN(fallback_draws_with_its_own_face_and_weight);
    RUN(chinese_wraps_between_characters);
    RUN(rtl_runs_are_reversed_and_the_extension_stays_right);
    RUN(rtl_brackets_are_turned_round);
    RUN(rtl_carets_clicks_and_selections_follow_the_screen);
    RUN(rtl_text_wraps_and_cuts);
    RUN(arabic_letters_join);
    if (ctx) bare_ctx_destroy(ctx);
    return test_report();
}
