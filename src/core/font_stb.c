/* font_stb.c: the default font backend, stb_truetype (ARCHITECTURE §13).
 *
 * "Shaping" here is a code point -> glyph map plus pair kerning (GPOS or
 * kern table), and for Arabic and Hebrew the joined letters, lam-alef and the
 * place of marks. Scripts that reorder letters (Devanagari, Thai...) aren't
 * shaped; HarfBuzz can do that behind the same interface. */
#include "internal.h"
#include <string.h>

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#define STBTT_malloc(x, u) bare__heap_alloc((const BareAllocator *)(u), (x))
#define STBTT_free(x, u)   bare__heap_free((const BareAllocator *)(u), (x))
#if defined(_MSC_VER)
#  pragma warning(push, 0)
#  pragma warning(disable : 4244 4245 4701 4702 4706)
#elif defined(__GNUC__)
#  pragma GCC diagnostic push
#  pragma GCC diagnostic ignored "-Wpedantic"
#  pragma GCC diagnostic ignored "-Wunused-function"
#  pragma GCC diagnostic ignored "-Wsign-compare"
#  pragma GCC diagnostic ignored "-Wunused-parameter"
#endif
#include "stb_truetype.h"
#if defined(_MSC_VER)
#  pragma warning(pop)
#elif defined(__GNUC__)
#  pragma GCC diagnostic pop
#endif

/* What a right-to-left script needs from GSUB and GPOS: lookup tables, as offsets into the font (0: none). */
enum { ISOL, FINA, INIT, MEDI, LIGA, FORMS };
#define FORM_LOOKUPS 4
#define MARK_LOOKUPS 48
typedef struct StbScript {
    bool     ready;
    uint32_t form[FORMS][FORM_LOOKUPS];
    uint32_t mark[MARK_LOOKUPS]; int marks;
} StbScript;

typedef struct StbFont {
    stbtt_fontinfo info;
    uint32_t       size;                /* of the file: no read goes past it */
    StbScript      script[2];           /* Arabic, Hebrew */
    BareAllocator  alloc;
    int            ascii[128];          /* glyph per ASCII code point, -1 = not looked up */
    unsigned char *bitmap;  int bitmap_cap;
} StbFont;

static void *stb_load(const BareAllocator *alloc, const void *data, int size) {
    const unsigned char *bytes = data;
    int offset = stbtt_GetFontOffsetForIndex(bytes, 0);
    if (size < 12 || offset < 0) return NULL;
    StbFont *f = bare__alloc(alloc, sizeof *f);
    if (!f) return NULL;
    memset(f, 0, sizeof *f);
    f->alloc = *alloc;
    f->size = (uint32_t)size;
    if (!stbtt_InitFont(&f->info, bytes, offset)) {
        bare__free(alloc, f, sizeof *f);
        return NULL;
    }
    f->info.userdata = &f->alloc;
    for (int i = 0; i < 128; i++) f->ascii[i] = -1;
    return f;
}

static void stb_metrics(void *font, float px, float *ascent, float *descent, float *line_gap) {
    StbFont *f = font;
    int a, d, g;
    stbtt_GetFontVMetrics(&f->info, &a, &d, &g);
    float s = stbtt_ScaleForMappingEmToPixels(&f->info, px);   /* px is the em size, as in CSS */
    *ascent = (float)a * s;
    *descent = (float)-d * s;
    *line_gap = (float)g * s;
}

static int glyph_of(StbFont *f, uint32_t cp) {
    if (cp < 128) {
        if (f->ascii[cp] < 0) f->ascii[cp] = stbtt_FindGlyphIndex(&f->info, (int)cp);
        return f->ascii[cp];
    }
    return stbtt_FindGlyphIndex(&f->info, (int)cp);
}

/* ---- OpenType tables for right-to-left scripts --------------------------------------
 *
 * Only what these scripts can't do without: the joined forms of a letter (init, medi, fina, isol: single
 * substitutions), lam-alef, and marks on letters (GPOS mark and mkmk). Contextual lookups are left out. */

static uint32_t u16(const StbFont *f, uint32_t at) {
    const unsigned char *d = f->info.data;
    return at < f->size && f->size - at >= 2 ? (uint32_t)(d[at] << 8 | d[at + 1]) : 0;
}
static uint32_t u32(const StbFont *f, uint32_t at) { return u16(f, at) << 16 | u16(f, at + 2); }
static int s16(const StbFont *f, uint32_t at) { return (int16_t)u16(f, at); }

static uint32_t find_table(const StbFont *f, const char *tag) {
    uint32_t at = (uint32_t)f->info.fontstart, n = u16(f, at + 4);
    for (uint32_t i = 0; i < n; i++) {
        uint32_t r = at + 12 + 16 * i;
        if (r + 16 <= f->size && !memcmp(f->info.data + r, tag, 4)) return u32(f, r + 8);
    }
    return 0;
}

static bool tag_is(const StbFont *f, uint32_t at, const char *tag) {
    return at < f->size && f->size - at >= 4 && !memcmp(f->info.data + at, tag, 4);
}

/* The lookups of one feature of a script into out[]. Returns how many. */
static int feature_lookups(const StbFont *f, uint32_t table, const char *script, const char *feature, uint32_t *out, int cap) {
    if (!table) return 0;
    uint32_t scripts = table + u16(f, table + 4), features = table + u16(f, table + 6), lookups = table + u16(f, table + 8), sys = 0;
    for (uint32_t i = 0, n = u16(f, scripts); i < n; i++) {
        uint32_t r = scripts + 2 + 6 * i, s = scripts + u16(f, r + 4);
        if ((tag_is(f, r, script) || (!sys && tag_is(f, r, "DFLT"))) && u16(f, s)) sys = s + u16(f, s);
    }
    if (!sys) return 0;
    int k = 0;
    for (uint32_t i = 0, n = u16(f, sys + 4); i < n; i++) {
        uint32_t r = features + 2 + 6 * u16(f, sys + 6 + 2 * i), t = features + u16(f, r + 4);
        if (!tag_is(f, r, feature)) continue;
        for (uint32_t j = 0, m = u16(f, t + 2); j < m && k < cap; j++) out[k++] = lookups + u16(f, lookups + 2 + 2 * u16(f, t + 4 + 2 * j));
    }
    return k;
}

static StbScript *script_of(StbFont *f, bool hebrew) {
    StbScript *s = &f->script[hebrew];
    if (s->ready) return s;
    s->ready = true;
    const char *tag = hebrew ? "hebr" : "arab";
    uint32_t gsub = find_table(f, "GSUB"), gpos = find_table(f, "GPOS");
    static const char *const names[] = { "isol", "fina", "init", "medi", "rlig" };
    for (int i = 0; i < FORMS; i++) feature_lookups(f, gsub, tag, names[i], s->form[i], FORM_LOOKUPS);
    s->marks = feature_lookups(f, gpos, tag, "mark", s->mark, MARK_LOOKUPS);
    s->marks += feature_lookups(f, gpos, tag, "mkmk", s->mark + s->marks, MARK_LOOKUPS - s->marks);
    return s;
}

/* The index of a glyph in a coverage table; -1: not in it. */
static int covered(const StbFont *f, uint32_t at, uint32_t glyph) {
    uint32_t format = u16(f, at), size = format == 1 ? 2 : 6;
    int lo = 0, hi = (int)u16(f, at + 2) - 1;
    if (format != 1 && format != 2) return -1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        uint32_t r = at + 4 + size * (uint32_t)mid, a = u16(f, r), b = format == 1 ? a : u16(f, r + 2);
        if (glyph < a) hi = mid - 1;
        else if (glyph > b) lo = mid + 1;
        else return format == 1 ? mid : (int)(u16(f, r + 4) + glyph - a);
    }
    return -1;
}

/* Subtable i of a lookup, and its type; extensions (`ext`: their type) are followed. */
static uint32_t subtable(const StbFont *f, uint32_t lookup, uint32_t i, uint32_t ext, uint32_t *type) {
    uint32_t s = lookup + u16(f, lookup + 6 + 2 * i);
    *type = u16(f, lookup);
    if (*type != ext) return s;
    *type = u16(f, s + 2);
    return s + u32(f, s + 4);
}

static uint32_t joined_form(const StbFont *f, const StbScript *sc, int form, uint32_t glyph) {
    for (int l = 0; l < FORM_LOOKUPS && sc->form[form][l]; l++)
        for (uint32_t i = 0, n = u16(f, sc->form[form][l] + 4); i < n; i++) {
            uint32_t type, s = subtable(f, sc->form[form][l], i, 7, &type);
            int c = type == 1 ? covered(f, s + u16(f, s + 2), glyph) : -1;
            if (c < 0) continue;
            return u16(f, s) == 1 ? (glyph + u16(f, s + 4)) & 0xFFFF : u16(f, s + 6 + 2 * (uint32_t)c);
        }
    return glyph;
}

/* The glyph for two others together, 0: none. */
static uint32_t ligature(const StbFont *f, const StbScript *sc, uint32_t a, uint32_t b) {
    for (int l = 0; l < FORM_LOOKUPS && sc->form[LIGA][l]; l++)
        for (uint32_t i = 0, n = u16(f, sc->form[LIGA][l] + 4); i < n; i++) {
            uint32_t type, s = subtable(f, sc->form[LIGA][l], i, 7, &type);
            int c = type == 4 ? covered(f, s + u16(f, s + 2), a) : -1;
            if (c < 0) continue;
            uint32_t set = s + u16(f, s + 6 + 2 * (uint32_t)c);
            for (uint32_t k = 0, m = u16(f, set); k < m; k++) {
                uint32_t lig = set + u16(f, set + 2 + 2 * k);
                if (u16(f, lig + 2) == 2 && u16(f, lig + 4) == b) return u16(f, lig);
            }
        }
    return 0;
}

/* Where a mark goes on a glyph (font units, from that glyph's origin). part: which letter of a ligature. */
static bool mark_place(const StbFont *f, const StbScript *sc, uint32_t on, uint32_t mark, bool on_mark, uint32_t part, int *x, int *y) {
    for (int l = 0; l < sc->marks; l++)
        for (uint32_t i = 0, n = u16(f, sc->mark[l] + 4); i < n; i++) {
            uint32_t type, s = subtable(f, sc->mark[l], i, 9, &type);
            if (on_mark ? type != 6 : type != 4 && type != 5) continue;
            int m = covered(f, s + u16(f, s + 2), mark), b = m < 0 ? -1 : covered(f, s + u16(f, s + 4), on);
            if (b < 0) continue;
            uint32_t classes = u16(f, s + 6), marks = s + u16(f, s + 8), bases = s + u16(f, s + 10);
            uint32_t r = marks + 2 + 4 * (uint32_t)m, cls = u16(f, r), ma = marks + u16(f, r + 2), row = (uint32_t)b;
            if (type == 5) {
                bases += u16(f, bases + 2 + 2 * row);
                uint32_t parts = u16(f, bases);
                if (!parts) continue;
                row = part < parts ? part : parts - 1;
            }
            uint32_t anchor = u16(f, bases + 2 + 2 * (row * classes + cls));
            if (!anchor || cls >= classes) continue;
            *x = s16(f, bases + anchor + 2) - s16(f, ma + 2);
            *y = s16(f, bases + anchor + 4) - s16(f, ma + 4);
            return true;
        }
    return false;
}

static uint32_t code_at(const char *utf8, int len, const BareShapedGlyph *g) {
    int at = (int)g->cluster;
    return bare__utf8_decode(utf8, len, &at);
}

static float advance_of(StbFont *f, uint32_t glyph, float s) {
    int adv, lsb;
    stbtt_GetGlyphHMetrics(&f->info, (int)glyph, &adv, &lsb);
    return (float)adv * s;
}

/* Joins the letters of right-to-left text and puts its marks in place. Each character keeps its own glyph, so carets and
 * clicks still work by character: lam-alef is drawn by the lam, over the half that the alef leaves blank. */
static void shape_rtl(StbFont *f, float s, const char *utf8, int len, BareShapedGlyph *out, int n) {
    BareJoin before = BARE__JOIN_NONE;
    for (int i = 0; i < n; i++) {
        uint32_t cp = code_at(utf8, len, &out[i]);
        BareJoin me = bare__joining(cp);
        if (me == BARE__JOIN_SKIP) continue;
        if (me != BARE__JOIN_NONE && out[i].glyph) {
            int k = i + 1;
            while (k < n && bare__joining(code_at(utf8, len, &out[k])) == BARE__JOIN_SKIP) k++;
            uint32_t next = k < n ? code_at(utf8, len, &out[k]) : 0;
            bool to_prev = before == BARE__JOIN_BOTH, to_next = me == BARE__JOIN_BOTH && bare__joining(next) != BARE__JOIN_NONE;
            const StbScript *sc = script_of(f, false);
            uint32_t bare_glyph = out[i].glyph;
            out[i].glyph = joined_form(f, sc, to_prev ? (to_next ? MEDI : FINA) : (to_next ? INIT : ISOL), bare_glyph);
            int alef = cp != 0x0644 ? -1 : next == 0x0622 ? 0 : next == 0x0623 ? 2 : next == 0x0625 ? 4 : next == 0x0627 ? 6 : -1;
            if (alef >= 0 && out[k].glyph) {
                uint32_t lig = (uint32_t)glyph_of(f, 0xFEF5 + (uint32_t)alef + (to_prev ? 1 : 0));
                if (!lig) lig = ligature(f, sc, out[i].glyph, joined_form(f, sc, FINA, out[k].glyph));
                if (lig) {
                    out[i].glyph = lig;
                    out[i].advance = out[k].advance = advance_of(f, lig, s) * 0.5f;
                    out[i].x_offset = -out[i].advance;
                    out[k].glyph = (uint32_t)glyph_of(f, ' ');
                    before = BARE__JOIN_RIGHT;
                    i = k;                     /* the alef is done; marks are placed below */
                    continue;
                }
            }
            if (out[i].glyph != bare_glyph) out[i].advance = advance_of(f, out[i].glyph, s);
        }
        before = me;
    }

    int base = -1, last = -1, lx = 0, ly = 0;      /* the letter, the mark before this one and where that went */
    for (int i = 0; i < n; i++) {
        uint32_t cp = code_at(utf8, len, &out[i]);
        if (!bare__rtl_mark(cp)) { base = i; last = -1; continue; }
        if (base < 0 || !out[i].glyph) continue;
        /* In visual order a mark comes just before its letter, at the letter's own origin. */
        const StbScript *sc = script_of(f, cp < 0x0600 || cp == 0xFB1E);
        uint32_t on = out[base].glyph, part = 0;
        float shift = out[base].x_offset;
        if (base > 0 && out[base].advance > 0 && on == (uint32_t)glyph_of(f, ' ') && code_at(utf8, len, &out[base]) != ' ') {
            int lam = base - 1;                    /* on the alef of lam-alef */
            while (lam > 0 && bare__rtl_mark(code_at(utf8, len, &out[lam]))) lam--;
            on = out[lam].glyph;
            part = 1;
        }
        int x = 0, y = 0, dx, dy;
        if (last >= 0 && mark_place(f, sc, out[last].glyph, out[i].glyph, true, 0, &dx, &dy)) { x = lx + dx; y = ly + dy; }
        else if (!mark_place(f, sc, on, out[i].glyph, false, part, &x, &y)) {
            int x0, y0, x1, y1;                    /* no anchor: over the middle of the letter */
            x = y = 0;
            if (stbtt_GetGlyphBox(&f->info, (int)out[i].glyph, &x0, &y0, &x1, &y1))
                x = (int)(out[base].advance / s * 0.5f) - (x0 + x1) / 2 - (int)(shift / s);
        }
        out[i].advance = 0;
        out[i].x_offset = shift + (float)x * s;
        out[i].y_offset = -(float)y * s;
        last = i;
        lx = x;
        ly = y;
    }
}

static int stb_shape(void *font, float px, const char *utf8, int len, BareShapedGlyph *out, int cap) {
    StbFont *f = font;
    float s = stbtt_ScaleForMappingEmToPixels(&f->info, px);
    bool kerns = f->info.gpos || f->info.kern;
    int n = 0, i = 0;
    bool rtl = false, was_rtl = false;
    while (i < len && n < cap) {
        int at = i;
        uint32_t cp = bare__utf8_decode(utf8, len, &i);
        int g = glyph_of(f, cp == '\t' ? ' ' : cp);
        int adv, lsb;
        stbtt_GetGlyphHMetrics(&f->info, g, &adv, &lsb);
        if (cp == '\n' || cp == '\r') adv = 0;
        bool is_rtl = cp >= 0x0590 && bare__rtl_letter(cp);
        rtl = rtl || is_rtl;
        if (n > 0 && kerns && !is_rtl && !was_rtl && out[n - 1].advance > 0)
            out[n - 1].advance += (float)stbtt_GetGlyphKernAdvance(&f->info, (int)out[n - 1].glyph, g) * s;
        out[n].glyph = (uint32_t)g;
        out[n].advance = (float)adv * s;
        out[n].x_offset = out[n].y_offset = 0;
        out[n].cluster = (uint32_t)at;
        was_rtl = is_rtl;
        n++;
    }
    if (rtl) shape_rtl(f, s, utf8, len, out, n);
    return n;
}

static bool stb_rasterize(void *font, uint32_t glyph, float px, float shift_x, BareGlyphBitmap *out) {
    StbFont *f = font;
    float s = stbtt_ScaleForMappingEmToPixels(&f->info, px);
    int x0, y0, x1, y1;
    stbtt_GetGlyphBitmapBoxSubpixel(&f->info, (int)glyph, s, s, shift_x, 0, &x0, &y0, &x1, &y1);
    memset(out, 0, sizeof *out);
    int w = x1 - x0, h = y1 - y0;
    if (w <= 0 || h <= 0 || stbtt_IsGlyphEmpty(&f->info, (int)glyph)) return true;   /* blank */
    if (w * h > f->bitmap_cap) {
        unsigned char *b = bare__realloc(&f->alloc, f->bitmap, (size_t)f->bitmap_cap, (size_t)(w * h));
        if (!b) return false;
        f->bitmap = b;
        f->bitmap_cap = w * h;
    }
    stbtt_MakeGlyphBitmapSubpixel(&f->info, f->bitmap, w, h, w, s, s, shift_x, 0, (int)glyph);
    out->width = w;
    out->height = h;
    out->left = x0;
    out->top = y0;
    out->pixels = f->bitmap;
    out->stride = w;
    return true;
}

static void stb_unload(void *font) {
    StbFont *f = font;
    if (!f) return;
    BareAllocator a = f->alloc;
    bare__free(&a, f->bitmap, (size_t)f->bitmap_cap);
    bare__free(&a, f, sizeof *f);
}

const BareFontBackend *bare_font_backend_stb(void) {
    static const BareFontBackend backend = { stb_load, stb_metrics, stb_shape, stb_rasterize, stb_unload };
    return &backend;
}
