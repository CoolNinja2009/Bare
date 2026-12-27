/* caret.c: positions in laid-out text, for carets, selections and clicks
 * (ARCHITECTURE §13).
 *
 * Offsets are byte offsets into the text, always on code point boundaries.
 * Line l covers the bytes from its first glyph's cluster up to the next
 * line's first; a hard break's '\n' and the spaces hanging off a wrapped line
 * belong to the line before. The offset where a wrapped line ends is also the
 * next line's start: `upstream` says which of the two the caret is drawn on
 * (the end of the upper line after End or a click past it, else the start of
 * the lower one), as browsers do with caret affinity. Coordinates are logical
 * pixels from the text element's top left; `box_w` is its width, for
 * alignment. */
#include "internal.h"
#include <math.h>
#include <stdlib.h>

static float align_of(BareAlign al) {
    return al == BARE_CENTER ? 0.5f : al == BARE_END ? 1.0f : 0.0f;
}

int bare__text_line_start(const BareText *t, int l) {
    if (l <= 0 || t->line_count == 0) return 0;
    if (l >= t->line_count) return t->len;
    int g = t->lines[l].first;
    return g < t->glyph_count ? (int)t->glyphs[g].cluster : t->len;
}

/* Whether line l ends at a '\n' (a hard break) rather than by wrapping. */
static bool hard_break(const BareText *t, int l) {
    if (l + 1 >= t->line_count) return true;
    int g = t->lines[l].first + t->lines[l].count;
    return g < t->glyph_count && t->str[t->glyphs[g].cluster] == '\n';
}

/* Where the caret goes for End on line l: before its '\n', or (upstream) at
 * the wrap point. */
int bare__text_line_end(const BareText *t, int l, bool *upstream) {
    if (upstream) *upstream = false;
    if (t->line_count == 0) return t->len;
    if (l >= t->line_count - 1) return t->len;
    int g = t->lines[l].first + t->lines[l].count;
    if (hard_break(t, l)) return (int)t->glyphs[g].cluster;
    if (upstream) *upstream = true;
    return bare__text_line_start(t, l + 1);
}

int bare__text_line_of(const BareText *t, int offset, bool upstream) {
    int n = t->line_count;
    if (n <= 1) return 0;
    int lo = 0, hi = n - 1;   /* the last line starting at or before offset */
    while (lo < hi) {
        int mid = (lo + hi + 1) / 2;
        if (bare__text_line_start(t, mid) <= offset) lo = mid;
        else hi = mid - 1;
    }
    /* Empty lines share their start with nothing, but a run of them can't
     * share one; a wrap point can, with the line above. */
    if (upstream && lo > 0 && offset == bare__text_line_start(t, lo) && !hard_break(t, lo - 1)) lo--;
    return lo;
}

static float line_pen0(const BareText *t, int l, float box_w) {
    return (box_w - t->lines[l].width) * align_of(t->align);
}

/* The first glyph after line l's own: its hanging spaces are included, its '\n' isn't. */
static int line_limit(const BareText *t, int l) {
    int g = l + 1 < t->line_count ? t->lines[l + 1].first : t->glyph_count;
    return g > t->lines[l].first && t->str[t->glyphs[g - 1].cluster] == '\n' ? g - 1 : g;
}

static bool leftward(const BareText *t, int g) { return t->level[t->glyphs[g].cluster] == 1; }

/* Text with right-to-left parts: the caret is at the far side of the glyph before it, so it follows what is typed. */
static float after_glyph(const BareText *t, int g) { return t->vx[g] + (leftward(t, g) ? 0 : t->glyphs[g].advance); }
static float before_glyph(const BareText *t, int g) { return t->vx[g] + (leftward(t, g) ? t->glyphs[g].advance : 0); }

int bare__text_step(const BareText *t, int offset, bool upstream, int dir, bool *up) {
    *up = false;
    if (!t || !t->vx || !t->line_count) return -1;
    int l = bare__text_line_of(t, offset, upstream), first = t->lines[l].first, limit = line_limit(t, l), best = -1;
    float from = bare__text_x_on_line(t, l, offset, 0) - line_pen0(t, l, 0), best_x = 0;
    for (int g = first; g <= limit && limit > first; g++) {
        int at = g < limit ? (int)t->glyphs[g].cluster : bare__text_line_end(t, l, NULL);
        float x = g == first ? before_glyph(t, g) : after_glyph(t, g - 1);
        if ((x - from) * (float)dir <= 0.01f) continue;
        float d = (x - best_x) * (float)dir;
        if (best >= 0 && (d > 0.01f || (d > -0.01f && abs(at - offset) >= abs(best - offset)))) continue;
        best = at;
        best_x = x;
    }
    if (best >= 0) {
        if (best == bare__text_line_end(t, l, up)) return best;
        *up = false;
        return best;
    }
    if (dir < 0) return l > 0 ? bare__text_line_end(t, l - 1, up) : offset;      /* at the edge: the line above or below */
    return l + 1 < t->line_count ? bare__text_line_start(t, l + 1) : offset;
}

int bare__text_rects_cap(const BareText *t) { return t->line_count + 1 + (t->vx ? t->glyph_count : 0); }

/* x of `offset` drawn on line l (its hanging spaces included). */
float bare__text_x_on_line(const BareText *t, int l, int offset, float box_w) {
    if (t->line_count == 0) return 0;
    if (l < 0) l = 0;
    if (l >= t->line_count) l = t->line_count - 1;
    float pen = line_pen0(t, l, box_w);
    int limit = l + 1 < t->line_count ? t->lines[l + 1].first : t->glyph_count;
    if (t->vx) {
        int g = t->lines[l].first, e = line_limit(t, l);
        if (g >= e) return pen;
        if ((int)t->glyphs[g].cluster >= offset) return pen + before_glyph(t, g);
        while (g + 1 < e && (int)t->glyphs[g + 1].cluster < offset) g++;
        return pen + after_glyph(t, g);
    }
    for (int g = t->lines[l].first; g < limit; g++) {
        const BareShapedGlyph *sg = &t->glyphs[g];
        if ((int)sg->cluster >= offset || t->str[sg->cluster] == '\n') break;
        pen += sg->advance;
    }
    return pen;
}

/* The caret is as tall as the paragraph's font, on the line's baseline. */
BareRect bare__text_caret(const BareText *t, int offset, bool upstream, float box_w) {
    if (t->line_count == 0) return (BareRect){ 0, 0, 0, t->line_height };
    int l = bare__text_line_of(t, offset, upstream);
    float x = bare__text_x_on_line(t, l, offset, box_w);
    const BareTextLine *line = &t->lines[l];
    BareRect r = { x, line->y + line->asc - t->ascent, 0, t->ascent + t->descent };
    if (r.h <= 0) { r.y = line->y; r.h = line->h; }
    return r;
}

/* The offset nearest to x on line l. */
int bare__text_offset_at(const BareText *t, int l, float x, float box_w, bool *upstream) {
    if (upstream) *upstream = false;
    if (t->line_count == 0) return 0;
    if (l < 0) l = 0;
    if (l >= t->line_count) l = t->line_count - 1;
    float pen = line_pen0(t, l, box_w);
    const BareTextLine *line = &t->lines[l];
    if (t->vx && line->count > 0) {
        int end = line->first + line->count, at = -1;
        float gap = 0;
        for (int g = line->first; g < end; g++) {   /* the glyph under x, or the nearest one */
            if (t->glyphs[g].advance <= 0) continue;
            float x0 = pen + t->vx[g], d = fmaxf(fmaxf(x0 - x, x - x0 - t->glyphs[g].advance), 0);
            if (at < 0 || d < gap) { at = g; gap = d; }
        }
        if (at < 0) at = line->first;
        bool right_half = x >= pen + t->vx[at] + t->glyphs[at].advance * 0.5f;
        if (right_half == leftward(t, at)) return (int)t->glyphs[at].cluster;
        for (at++; at < end && t->glyphs[at].advance <= 0;) at++;   /* past its marks */
        return at < end ? (int)t->glyphs[at].cluster : bare__text_line_end(t, l, upstream);
    }
    for (int g = line->first; g < line->first + line->count; g++) {
        const BareShapedGlyph *sg = &t->glyphs[g];
        if (x < pen + sg->advance * 0.5f) return (int)sg->cluster;
        pen += sg->advance;
    }
    return bare__text_line_end(t, l, upstream);
}

int bare__text_hit(const BareText *t, float x, float y, float box_w, bool *upstream) {
    return bare__text_offset_at(t, bare__text_line_at_y(t, y), x, box_w, upstream);
}

/* Adds r to the pieces [from, n) of a line, as one with those that it touches. Returns the new n. */
static int add_piece(BareRect *out, int from, int n, BareRect r) {
    for (int i = from; i < n;) {
        if (fabsf(out[i].x + out[i].w - r.x) > 0.01f && fabsf(r.x + r.w - out[i].x) > 0.01f) { i++; continue; }
        r.x = fminf(r.x, out[i].x);
        r.w += out[i].w;
        out[i] = out[--n];
    }
    out[n] = r;
    return n + 1;
}

/* Rects (logical, text-local) covering bytes [a, b), one per line, or
 * more where right-to-left text parts them; a selected '\n' shows as a sliver
 * past the line's end. Returns how many were written (at most `cap`). */
int bare__text_range_rects(const BareText *t, int a, int b, float box_w, BareRect *out, int cap) {
    if (a > b) { int s = a; a = b; b = s; }
    int n = 0;
    if (a == b || t->line_count == 0) return 0;
    int first = bare__text_line_of(t, a, false), last = bare__text_line_of(t, b, true);
    for (int l = first; l <= last && n < cap; l++) {
        int ls = bare__text_line_start(t, l);
        int le = l + 1 < t->line_count ? bare__text_line_start(t, l + 1) : t->len;
        int s = a > ls ? a : ls, e = b < le ? b : le;
        if (s >= e) continue;
        if (t->vx) {   /* a piece for each stretch of glyphs that are side by side */
            float pen = line_pen0(t, l, box_w), lo = 0, hi = 0;
            int limit = line_limit(t, l), from = n;
            for (int g = t->lines[l].first; g < limit && n < cap; g++) {
                if ((int)t->glyphs[g].cluster < s || (int)t->glyphs[g].cluster >= e || t->glyphs[g].advance <= 0) continue;
                float g0 = pen + t->vx[g], g1 = g0 + t->glyphs[g].advance;
                if (hi > lo && fabsf(g0 - hi) > 0.01f && fabsf(g1 - lo) > 0.01f) {
                    n = add_piece(out, from, n, (BareRect){ lo, t->lines[l].y, hi - lo, t->lines[l].h });
                    hi = lo = 0;
                }
                lo = hi > lo ? fminf(lo, g0) : g0;
                hi = hi > lo ? fmaxf(hi, g1) : g1;
            }
            if (hi > lo && n < cap) n = add_piece(out, from, n, (BareRect){ lo, t->lines[l].y, hi - lo, t->lines[l].h });
            if (b > le - 1 && hard_break(t, l) && l + 1 < t->line_count && n < cap)
                out[n++] = (BareRect){ pen + t->lines[l].width, t->lines[l].y, t->size * 0.3f, t->lines[l].h };
            continue;
        }
        float x0 = bare__text_x_on_line(t, l, s, box_w);
        float x1 = bare__text_x_on_line(t, l, e, box_w);
        if (b > le - 1 && hard_break(t, l) && l + 1 < t->line_count) x1 += t->size * 0.3f;   /* the '\n' */
        if (x1 - x0 <= 0) continue;
        out[n++] = (BareRect){ x0, t->lines[l].y, x1 - x0, t->lines[l].h };
    }
    return n;
}
