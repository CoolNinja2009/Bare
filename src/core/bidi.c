/* bidi.c: the order of right-to-left text (ARCHITECTURE §13).
 *
 * The Unicode Bidirectional Algorithm (UAX #9) for paragraphs that start at
 * the left, as Windows draws file names and labels in a left-to-right UI:
 * Arabic and Hebrew runs are reversed, numbers inside them are not, and
 * ".pdf" stays at the right of an Arabic name. The invisible embedding,
 * override and isolate characters have no effect on purpose: a name can't use
 * them to look like another one. Glyphs keep their logical order everywhere;
 * only their x positions follow the visual order (BareText.vx). */
#include "internal.h"
#include <string.h>

typedef struct Range { uint16_t a, b; } Range;

static bool in(const Range *r, int n, uint32_t c) {
    int lo = 0, hi = n - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (c < r[mid].a) hi = mid - 1;
        else if (c > r[mid].b) lo = mid + 1;
        else return true;
    }
    return false;
}
#define IN(table, c) in(table, (int)(sizeof(table) / sizeof((table)[0])), c)

/* Marks that sit on the letter before them, in the right-to-left scripts. */
static const Range marks[] = {
    { 0x0591, 0x05BD }, { 0x05BF, 0x05BF }, { 0x05C1, 0x05C2 }, { 0x05C4, 0x05C5 }, { 0x05C7, 0x05C7 }, { 0x0610, 0x061A },
    { 0x064B, 0x065F }, { 0x0670, 0x0670 }, { 0x06D6, 0x06DC }, { 0x06DF, 0x06E4 }, { 0x06E7, 0x06E8 }, { 0x06EA, 0x06ED },
    { 0x0711, 0x0711 }, { 0x0730, 0x074A }, { 0x07A6, 0x07B0 }, { 0x07EB, 0x07F3 }, { 0x07FD, 0x07FD }, { 0x0816, 0x0819 },
    { 0x081B, 0x0823 }, { 0x0825, 0x0827 }, { 0x0829, 0x082D }, { 0x0859, 0x085B }, { 0x0897, 0x089F }, { 0x08CA, 0x08E1 },
    { 0x08E3, 0x08FF }, { 0xFB1E, 0xFB1E },
};

bool bare__rtl_mark(uint32_t c) { return c >= 0x591 && c <= 0xFB1E && IN(marks, c); }

/* A letter (or mark) of a script that runs from right to left. */
bool bare__rtl_letter(uint32_t c) {
    if (c < 0x0590) return false;
    if (c <= 0x08FF) return !((c >= 0x0660 && c <= 0x066C) || (c >= 0x06F0 && c <= 0x06F9) || c == 0x060C || (c >= 0x0600 && c <= 0x0605));
    return (c >= 0xFB1D && c <= 0xFDFF) || (c >= 0xFE70 && c <= 0xFEFE) || (c >= 0x10800 && c <= 0x10FFF) ||
           (c >= 0x1E800 && c <= 0x1EFFF);
}

/* Whether the text needs any of this. Latin, Greek, Cyrillic and most of Asia never do: one look at each byte. */
bool bare__has_rtl(const char *s, int len) {
    for (int i = 0; i < len;) {
        unsigned char c = (unsigned char)s[i];
        if (c < 0xD6 || (c > 0xDF && c != 0xE0 && c != 0xEF && c != 0xF0)) { i++; continue; }
        if (bare__rtl_letter(bare__utf8_decode(s, len, &i))) return true;
    }
    return false;
}

/* ---- joining (Arabic letters) ------------------------------------------------ */

static const Range joins_right[] = {   /* only to the letter before them */
    { 0x0622, 0x0625 }, { 0x0627, 0x0627 }, { 0x0629, 0x0629 }, { 0x062F, 0x0632 }, { 0x0648, 0x0648 }, { 0x0671, 0x0673 },
    { 0x0675, 0x0677 }, { 0x0688, 0x0699 }, { 0x06C0, 0x06C0 }, { 0x06C3, 0x06CB }, { 0x06CD, 0x06CD }, { 0x06CF, 0x06CF },
    { 0x06D2, 0x06D3 }, { 0x06D5, 0x06D5 }, { 0x06EE, 0x06EF }, { 0x0759, 0x075B }, { 0x076B, 0x076C }, { 0x0771, 0x0771 },
    { 0x0773, 0x0774 }, { 0x0778, 0x0779 }, { 0x08AA, 0x08AC }, { 0x08AE, 0x08AE }, { 0x08B1, 0x08B2 }, { 0x08B9, 0x08B9 },
};
static const Range joins_both[] = {
    { 0x0620, 0x0620 }, { 0x0626, 0x0626 }, { 0x0628, 0x0628 }, { 0x062A, 0x062E }, { 0x0633, 0x0647 }, { 0x0649, 0x064A },
    { 0x066E, 0x066F }, { 0x0678, 0x0687 }, { 0x069A, 0x06BF }, { 0x06C1, 0x06C2 }, { 0x06CC, 0x06CC }, { 0x06CE, 0x06CE },
    { 0x06D0, 0x06D1 }, { 0x06FA, 0x06FC }, { 0x06FF, 0x06FF }, { 0x0750, 0x0758 }, { 0x075C, 0x076A }, { 0x076D, 0x0770 },
    { 0x0772, 0x0772 }, { 0x0775, 0x0777 }, { 0x077A, 0x077F }, { 0x08A0, 0x08A9 }, { 0x08AF, 0x08B0 }, { 0x08B3, 0x08B8 },
    { 0x08BA, 0x08C8 }, { 0x200D, 0x200D },                                                    /* and the zero width joiner */
};

BareJoin bare__joining(uint32_t c) {
    if (c < 0x0610 || (c > 0x08FF && c != 0x200D)) return BARE__JOIN_NONE;
    if (bare__rtl_mark(c)) return BARE__JOIN_SKIP;
    return IN(joins_both, c) ? BARE__JOIN_BOTH : IN(joins_right, c) ? BARE__JOIN_RIGHT : BARE__JOIN_NONE;
}

/* ---- levels -------------------------------------------------------------------- */

enum { L, R, AL, EN, AN, ES, ET, CS, NSM, S, WS, ON };   /* S: tabs, which always go back to the paragraph's side */

static uint8_t class_of(uint32_t c) {
    if (c < 0x80) {
        if (c >= '0' && c <= '9') return EN;
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) return L;
        switch (c) {
        case '+': case '-': return ES;
        case '#': case '$': case '%': return ET;
        case ',': case '.': case '/': case ':': return CS;
        case '\t': return S;
        case ' ': case '\r': return WS;
        default: return ON;
        }
    }
    if (c < 0x0590) {
        if (c == 0xA0) return CS;
        if ((c >= 0xA2 && c <= 0xA5) || c == 0xB0 || c == 0xB1) return ET;
        if (c == 0xB2 || c == 0xB3 || c == 0xB9) return EN;
        if (c == 0xAD || (c >= 0x0300 && c <= 0x036F)) return NSM;
        if (c < 0xC0 && c != 0xAA && c != 0xB5 && c != 0xBA) return ON;
        return c == 0xD7 || c == 0xF7 ? ON : L;
    }
    if (bare__rtl_mark(c)) return NSM;
    if (c >= 0x06F0 && c <= 0x06F9) return EN;
    if ((c >= 0x0660 && c <= 0x0669) || c == 0x066B || c == 0x066C || c == 0x06DD || (c >= 0x0600 && c <= 0x0605)) return AN;
    if (c == 0x066A) return ET;
    if (c == 0x060C) return CS;
    if (c == 0x060E || c == 0x060F || c == 0x06DE || c == 0x06E9) return ON;
    if (bare__rtl_letter(c)) return c < 0x0600 || (c >= 0x07C0 && c < 0x0860) || (c >= 0xFB1D && c < 0xFB50) || (c >= 0x10800 && c < 0x1EE00) ? R : AL;
    if (c == 0x200F) return R;
    if (c == 0x200E) return L;
    if ((c >= 0x200B && c <= 0x200D) || (c >= 0x202A && c <= 0x202E) || (c >= 0x2060 && c <= 0x206F) || c == 0xFEFF ||
        (c >= 0xFE00 && c <= 0xFE0F)) return NSM;   /* invisible: as what they follow */
    if (c >= 0x2000 && c <= 0x200A) return WS;
    if ((c >= 0x2030 && c <= 0x2034) || (c >= 0x20A0 && c <= 0x20CF)) return ET;
    if (c == 0x202F || c == 0x2044) return CS;
    if (c == 0x2212) return ES;
    if ((c >= 0x2010 && c <= 0x205F) || (c >= 0x2190 && c <= 0x2BFF) || (c >= 0x3001 && c <= 0x3020)) return ON;
    return L;
}

/* The same bracket seen from the other side; 0: not one. */
static char mirror(char c) {
    switch (c) {
    case '(': return ')'; case ')': return '(';
    case '[': return ']'; case ']': return '[';
    case '{': return '}'; case '}': return '{';
    case '<': return '>'; case '>': return '<';
    default: return 0;
    }
}

static bool numeric(int c) { return c == EN || c == AN; }
static bool neutral(int c) { return c == S || c == WS || c == ON; }
static int  side(int c) { return c == R || numeric(c) ? R : L; }   /* numbers count as right-to-left for what's around them */

/* N0: a pair of brackets goes to one side, with what it holds. */
static void brackets(const char *s, const int *at, uint8_t *c, int n) {
    int open[64], depth = 0, pair[64][2], pairs = 0;
    for (int i = 0; i < n; i++) {
        char b = s[at[i]];
        if (c[i] != ON) continue;
        if (b == '(' || b == '[' || b == '{') {
            if (depth == 64) return;
            open[depth++] = i;
        } else if (b == ')' || b == ']' || b == '}') {
            for (int d = depth - 1; d >= 0; d--) {
                if (s[at[open[d]]] != mirror(b)) continue;
                if (pairs == 64) return;
                int k = pairs++;
                for (; k > 0 && pair[k - 1][0] > open[d]; k--) { pair[k][0] = pair[k - 1][0]; pair[k][1] = pair[k - 1][1]; }
                pair[k][0] = open[d];
                pair[k][1] = i;
                depth = d;
                break;
            }
        }
    }
    for (int k = 0; k < pairs; k++) {
        bool left = false, right = false;
        for (int i = pair[k][0] + 1; i < pair[k][1] && !left; i++) {
            if (c[i] == L) left = true;
            else if (!neutral(c[i])) right = true;
        }
        if (!left && !right) continue;
        int to = L;
        if (!left) {
            int i = pair[k][0] - 1;
            while (i >= 0 && neutral(c[i])) i--;
            to = i >= 0 ? side(c[i]) : L;
        }
        c[pair[k][0]] = c[pair[k][1]] = (uint8_t)to;
    }
}

/* One paragraph: characters at s[at[i]] with classes c[i], turned into levels in place. */
static void paragraph(const char *s, const int *at, uint8_t *c, int n) {
    int strong = L;
    for (int i = 0; i < n; i++) {                       /* W1, W2, W3 */
        if (c[i] == NSM) c[i] = i ? c[i - 1] : ON;
        if (c[i] == L || c[i] == R || c[i] == AL) strong = c[i];
        else if (c[i] == EN && strong == AL) c[i] = AN;
    }
    for (int i = 0; i < n; i++) if (c[i] == AL) c[i] = R;
    for (int i = 1; i + 1 < n; i++)                     /* W4 */
        if ((c[i] == ES && c[i - 1] == EN && c[i + 1] == EN) || (c[i] == CS && numeric(c[i - 1]) && c[i + 1] == c[i - 1]))
            c[i] = c[i - 1];
    for (int i = 0; i < n; i++) {                       /* W5, W6 */
        if (c[i] == ET) {
            int e = i;
            while (e < n && c[e] == ET) e++;
            uint8_t to = (i > 0 && c[i - 1] == EN) || (e < n && c[e] == EN) ? EN : ON;
            for (; i < e; i++) c[i] = to;
            i--;
        } else if (c[i] == ES || c[i] == CS) c[i] = ON;
    }
    strong = L;
    for (int i = 0; i < n; i++) {                       /* W7 */
        if (c[i] == L || c[i] == R) strong = c[i];
        else if (c[i] == EN && strong == L) c[i] = L;
    }
    brackets(s, at, c, n);
    for (int i = 0; i < n; i++) {                       /* N1, N2 */
        if (!neutral(c[i])) continue;
        int e = i;
        while (e < n && neutral(c[e])) e++;
        uint8_t to = i > 0 && e < n && side(c[i - 1]) == R && side(c[e]) == R ? R : L;
        for (; i < e; i++) if (c[i] != S) c[i] = to;
        i--;
    }
    for (int i = 0; i < n; i++) c[i] = c[i] == R ? 1 : numeric(c[i]) ? 2 : 0;   /* I1, L1 for tabs */
}

/* The level of each character, at its first byte: 0 left to right, 1 right to left, 2 a number inside level 1. NULL: all
 * of it is 0. `mirrored` (optional): the text to shape, with the brackets of level 1 turned round. */
uint8_t *bare__bidi_levels(BareContext *ctx, const char *s, int len, const char **mirrored) {
    if (!bare__has_rtl(s, len)) return NULL;
    uint8_t *level = bare__arena_alloc(&ctx->frame, (size_t)len, 1), *c = bare__arena_alloc(&ctx->frame, (size_t)len, 1);
    int *at = bare__arena_alloc(&ctx->frame, sizeof *at * (size_t)len, 16);
    char *shown = mirrored ? bare__arena_alloc(&ctx->frame, (size_t)len + 1, 1) : NULL;
    if (!level || !c || !at) return NULL;
    memset(level, 0, (size_t)len);
    int n = 0;
    for (int i = 0; i < len;) {
        if (s[i] == '\n') {
            paragraph(s, at, c, n);
            for (int k = 0; k < n; k++) level[at[k]] = c[k];
            n = 0;
            i++;
            continue;
        }
        at[n] = i;
        c[n++] = class_of(bare__utf8_decode(s, len, &i));
    }
    paragraph(s, at, c, n);
    for (int k = 0; k < n; k++) level[at[k]] = c[k];
    if (shown) {
        memcpy(shown, s, (size_t)len);
        shown[len] = 0;
        for (int i = 0; i < len; i++) {
            if (level[i] != 1) continue;
            char m = mirror(s[i]);
            if (m) shown[i] = m;
            else if (i + 1 < len && s[i] == '\xC2' && (s[i + 1] == '\xAB' || s[i + 1] == '\xBB')) shown[i + 1] ^= 0x10;   /* « » */
        }
        *mirrored = shown;
    }
    return level;
}

/* ---- a line ---------------------------------------------------------------------- */

static void flip(int *order, const uint8_t *lev, int n, int from) {
    for (int i = 0; i < n; i++) {
        if (lev[i] < from) continue;
        int e = i;
        while (e < n && lev[e] >= from) e++;
        for (int a = i, b = e - 1; a < b; a++, b--) { int t = order[a]; order[a] = order[b]; order[b] = t; }
        i = e;
    }
}

/* L1, L2: x of the glyphs [first, end) of a line into t->vx, from the line's start. Trailing spaces go to the right end,
 * where the text continues. `gap`: room for the ellipsis next to the last glyph; returns its x. */
float bare__bidi_place(BareContext *ctx, BareText *t, int first, int end, float gap) {
    int n = end - first;
    if (n <= 0) return 0;
    int *order = bare__arena_alloc(&ctx->frame, sizeof *order * (size_t)n, 16);
    uint8_t *lev = bare__arena_alloc(&ctx->frame, (size_t)n, 1);
    if (!order || !lev) { memset(t->vx + first, 0, sizeof *t->vx * (size_t)n); return 0; }
    for (int i = 0; i < n; i++) {
        order[i] = i;
        lev[i] = t->level[t->glyphs[first + i].cluster];
    }
    for (int i = n - 1; i >= 0; i--) {
        char c = t->str[t->glyphs[first + i].cluster];
        if (c != ' ' && c != '\t' && c != '\r' && c != '\n') break;
        lev[i] = 0;
    }
    /* Numbers (2) are reversed twice, so order[] must follow them: the inner reversal first. */
    flip(order, lev, n, 2);
    flip(order, lev, n, 1);
    bool before = gap > 0 && lev[n - 1] == 1;            /* the last glyph runs to the left: so does what was cut */
    float x = 0, gx = 0;
    for (int i = 0; i < n; i++) {
        int g = first + order[i];
        if (before && g == end - 1) { gx = x; x += gap; }
        t->vx[g] = x;
        x += t->glyphs[g].advance;
    }
    return before ? gx : x;
}
