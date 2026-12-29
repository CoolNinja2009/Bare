/* target.c: finding the element a test means, and printing one (target.h).
 * The names of roles are in words.c, which the tool has too. */
#include "target.h"
#include "../core/internal.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* ---- finding -------------------------------------------------------------- */

/* The IDs a target can mean: #row[3] is BARE_IDI("row", 3), and BARE_ID("row[3]") too, which reads and prints the same. */
typedef struct Ids { BareId a, b; } Ids;

static Ids ids_of(const BareTarget *t) {
    if (!t->id[0] && !t->has_index) return (Ids){ 0, 0 };   /* #[3] is BARE_IDI("", 3) */
    BareId a = bare__id_of(t->id, t->has_index, t->index);
    if (!t->has_index) return (Ids){ a, a };
    char text[sizeof t->id + 16];
    snprintf(text, sizeof text, "%s[%u]", t->id, (unsigned)t->index);
    return (Ids){ a, bare__id_of(text, false, 0) };
}

static bool is(const BareSeen *s, const BareTarget *t, Ids id) {
    if (id.a && s->app_id != id.a && s->app_id != id.b) return false;
    if (t->role ? s->role != t->role : t->any_box && s->role) return false;
    return !t->has_name || !strcmp(s->name ? s->name : "", t->name);
}

static bool inside(const BareSeenList *l, int i, const BareTarget *t) {
    if (!t) return true;
    Ids id = ids_of(t);
    for (; i >= 0; i = l->at[i].parent)
        if (is(&l->at[i], t, id) && inside(l, i, t->in)) return true;
    return false;
}

int bare__find(const BareSeenList *l, const BareTarget *t, int *out, int max) {
    Ids id = ids_of(t);
    int n = 0;
    for (int i = 0; i < l->count; i++) {
        if (!is(&l->at[i], t, id) || !inside(l, i, t->in)) continue;
        if (n < max) out[n] = i;
        n++;
    }
    return n;
}

bool bare__first(const BareSeenList *l, const BareTarget *t, int *out) {
    Ids id = ids_of(t);
    for (int i = 0; i < l->count; i++) if (is(&l->at[i], t, id) && inside(l, i, t->in)) { *out = i; return true; }
    return false;
}

/* ---- printing ------------------------------------------------------------- */

/* Whole pieces only, and nothing after one that didn't fit: that leaves no half character or escape. */
typedef struct Out { char *at; size_t len, room; bool full; } Out;

static void put(Out *o, const char *s, size_t n) {
    if (o->full || n > o->room - o->len) { o->full = true; return; }
    memcpy(o->at + o->len, s, n);
    o->len += n;
}

static void putf(Out *o, const char *fmt, ...) {   /* ASCII only, short: no names or values */
    char buf[256];
    va_list args;
    va_start(args, fmt);
    int n = vsnprintf(buf, sizeof buf, fmt, args);
    va_end(args);
    if (n > 0) put(o, buf, n < (int)sizeof buf ? (size_t)n : sizeof buf - 1);
}

static bool breaks_line(uint32_t c) { return c < 0x20 || (c >= 0x7F && c < 0xA0) || c == 0x2028 || c == 0x2029; }

static void quoted(Out *o, const char *s) {
    int len = (int)strlen(s), i = 0;
    put(o, "\"", 1);
    while (i < len) {
        int from = i;
        uint32_t c = bare__utf8_decode(s, len, &i);
        if (i > BARE_SEEN_TEXT) { put(o, "\"...", 4); return; }
        bool bad = c == 0xFFFD && i - from == 1;   /* not the character U+FFFD, which has three bytes */
        if (c == '"' || c == '\\') { char e[2] = { '\\', (char)c }; put(o, e, 2); }
        else if (c == '\n') put(o, "\\n", 2);
        else if (c == '\t') put(o, "\\t", 2);
        else if (bad || breaks_line(c)) for (; from < i; from++) putf(o, "\\x%02x", (unsigned char)s[from]);
        else put(o, s + from, (size_t)(i - from));
    }
    put(o, "\"", 1);
}

void bare__quote(const char *s, char *out, size_t size) {
    Out o = { out, 0, size - 1, false };
    quoted(&o, s);
    out[o.len] = 0;
}

size_t bare__start_of(const char *s, size_t max) {
    size_t n = strlen(s);
    if (n <= max) return n;
    for (n = max; n && ((unsigned char)s[n] & 0xC0) == 0x80;) n--;
    return n;
}

void bare__quote_start(const char *s, size_t max, char *out, size_t size) {
    char text[BARE_SEEN_TEXT + 1];
    size_t n = bare__start_of(s, max);
    snprintf(text, sizeof text, "%.*s", (int)n, s);
    bare__quote(text, out, size);
    if (s[n]) snprintf(out + strlen(out), size - strlen(out), "...");
}

static void print_id(Out *o, const char *id) {   /* "#room[1]" */
    bool plain = true;
    for (const char *c = id + 1; *c; c++)
        if (!((unsigned char)*c >= 0x80 || (*c >= '0' && *c <= '9') || (*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') ||
              strchr("_-.:/[]", *c))) plain = false;
    int len = (int)strlen(id);
    for (int i = 0; i < len && plain;) {
        int from = i;
        uint32_t c = bare__utf8_decode(id, len, &i);
        if (breaks_line(c) || c == 0xA0 || c == 0x3000 || (c == 0xFFFD && i - from == 1)) plain = false;
    }
    put(o, " ", 1);
    if (plain) { put(o, id, strlen(id)); return; }
    put(o, "#", 1);
    quoted(o, id + 1);
}

/* An app that sets a locale mustn't turn 0.5 into 0,5. */
static void write_number(float v, char *out, size_t size) {
    bool long_whole = fabsf(v) >= 1e6f && fabsf(v) < 1e15f;   /* 1234567, not 1.23457e+06 */
    snprintf(out, size, long_whole ? "%.0f" : "%g", (double)(v + 0.0f));   /* + 0: no "-0" */
    for (char *c = out; *c; c++) if (*c == ',') *c = '.';
}

static void number(Out *o, float v) {
    char buf[32];
    write_number(v, buf, sizeof buf);
    put(o, buf, strlen(buf));
}

static bool has_number(const BareSeen *s) { return s->role == BARE_ROLE_SLIDER || (s->role == BARE_ROLE_PROGRESS && s->min != s->max); }

bool bare__seen_number(const BareSeen *s, char *out, size_t size) {
    if (has_number(s)) write_number(s->now, out, size);
    return has_number(s);
}

/* A control nobody can name can't be used by a screen reader either. Rows are named by their cells. */
static bool needs_name(BareRole r) {
    switch (r) {
    case BARE_ROLE_BUTTON: case BARE_ROLE_SPLIT_BUTTON: case BARE_ROLE_LINK: case BARE_ROLE_CHECKBOX: case BARE_ROLE_RADIO:
    case BARE_ROLE_EDIT: case BARE_ROLE_COMBO_BOX: case BARE_ROLE_SLIDER: case BARE_ROLE_LIST_ITEM:
    case BARE_ROLE_TREE_ITEM: case BARE_ROLE_TAB: case BARE_ROLE_MENU_ITEM:
        return true;
    default:
        return false;
    }
}

static double whole(float v) { return floor((double)v + 0.5) + 0.0; }

static const char *id_of(const BareSeen *s) { return s->id_name && s->id_name[1] ? s->id_name : NULL; }   /* no target can mean an empty one */
static const char *name_of(const BareSeen *s) { return s->name ? s->name : ""; }
static bool is_nameless(const BareSeen *s) { return !name_of(s)[0] && needs_name(s->role); }

/* The part of its line that a target reads. */
static void print_target(Out *o, const BareSeen *s) {
    const char *id = id_of(s), *role = bare__role_name(s->role);
    put(o, role, strlen(role));
    if (!s->role && id) print_id(o, id);
    if (name_of(s)[0] || is_nameless(s)) { put(o, " ", 1); quoted(o, name_of(s)); }
    if (s->role && id) print_id(o, id);
}

static void print(Out *o, const BareSeen *s) {
    print_target(o, s);
    if (has_number(s)) {
        put(o, " ", 1);
        number(o, s->now);
        put(o, " (", 2);
        number(o, s->min);
        put(o, "..", 2);
        number(o, s->max);
        put(o, ")", 1);
    }
    if (s->value) { put(o, " value ", 7); quoted(o, s->value); }
    if (s->mixed) putf(o, " mixed");
    else if (s->checked) putf(o, " checked");
    else if (s->role == BARE_ROLE_CHECKBOX || s->role == BARE_ROLE_RADIO) putf(o, " unchecked");
    if (s->selected) putf(o, " selected");
    if (s->focused) putf(o, " focused");
    if (s->disabled) putf(o, " disabled");
    if (s->only_a11y_disabled) putf(o, " disabled?");
    bool hint = !s->role && s->clickable;
    if (hint) putf(o, " clickable?");
    putf(o, " [%.0f,%.0f %.0fx%.0f]", whole(s->rect.x), whole(s->rect.y), whole(s->rect.w), whole(s->rect.h));

    if (is_nameless(s)) putf(o, "   ! no name: give it .label");
    if (hint) putf(o, "   ! no role");
    if (s->only_a11y_disabled) putf(o, "   ! .a11y.disabled doesn't stop clicks: use .disabled");
}

void bare__seen_print(const BareSeenList *l, int i, bool indent, char *out, size_t size) {
    if (!size) return;
    out[0] = 0;
    if (i < 0 || i >= l->count) return;
    size_t dots = size > 8 ? 3 : 0;   /* kept free for the mark of a line that doesn't fit */
    Out o = { out, 0, size - 1, false };
    for (int again = 0; again < 2; again++) {
        for (int p = indent ? l->at[i].parent : -1; p >= 0; p = l->at[p].parent) put(&o, "  ", 2);
        print(&o, &l->at[i]);
        if (!o.full) dots = 0;
        if (!o.full || again) break;
        o = (Out){ out, 0, size - 1 - dots, false };
    }
    memcpy(out + o.len, "...", dots);
    out[o.len + dots] = 0;
}

/* ---- elements that are printed the same ------------------------------------ */

bool bare__seen_listed(const BareSeen *s) { return s->role || (!s->own && (s->app_id || s->clickable)); }

void bare__seen_short(const BareSeen *s, char *out, size_t size) {
    Out o = { out, 0, size - 1, false };
    if (id_of(s)) print_id(&o, id_of(s));
    else print_target(&o, s);
    out[o.len] = 0;
    if (id_of(s)) memmove(out, out + 1, o.len);   /* print_id begins with a space */
}

/* What is printed of a, read as a target, matches b. */
static bool means(const BareSeen *a, const BareSeen *b) {
    if (a->role != b->role || !bare__seen_listed(b)) return false;
    if ((name_of(a)[0] || is_nameless(a)) && strcmp(name_of(a), name_of(b))) return false;
    return !id_of(a) || a->app_id == b->app_id;
}

/* How many the line of i means, with `in` and the line of `in` after it if that isn't -1. */
static int meant(const BareSeenList *l, int i, int in) {
    int n = 0;
    for (int k = 0; k < l->count; k++) {
        if (!means(&l->at[i], &l->at[k])) continue;
        int around = in < 0 ? -1 : k;
        while (around >= 0 && !means(&l->at[in], &l->at[around])) around = l->at[around].parent;
        n += in < 0 || around >= 0;
    }
    return n;
}

static bool fits(const BareSeen *s) { return strlen(name_of(s)) <= BARE_SEEN_TEXT; }   /* a longer name is printed cut */

void bare__seen_hint(const BareSeenList *l, int i, char *out, size_t size) {
    out[0] = 0;
    const BareSeen *s = &l->at[i];
    int n = bare__seen_listed(s) ? meant(l, i, -1) : 0;
    if (n < 2) return;
    Out o = { out, 0, size - 1, false };
    putf(&o, "   ! one of %d: ", n);
    for (int in = fits(s) ? s->parent : -1; in >= 0; in = l->at[in].parent) {
        const BareSeen *p = &l->at[in];
        if (!bare__seen_listed(p) || !fits(p) || meant(l, i, in) != 1) continue;
        put(&o, "write ", 6);
        print_target(&o, s);
        put(&o, " in ", 4);
        print_target(&o, p);
        out[o.full ? 0 : o.len] = 0;
        return;
    }
    putf(&o, "give it an .id");
    out[is_nameless(s) ? 0 : o.len] = 0;   /* that it needs a name is said already */
}

/* ---- what may have been meant ---------------------------------------------- */

static char lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }

/* Edits from a to b, of their first bytes. */
static int distance(const char *a, const char *b) {
    enum { MOST = 64 };
    int row[MOST + 1], n = 0;
    while (b[n] && n < MOST) n++;
    for (int j = 0; j <= n; j++) row[j] = j;
    for (int i = 0; a[i] && i < MOST; i++) {
        int corner = row[0];
        row[0] = i + 1;
        for (int j = 0; j < n; j++) {
            int best = corner + (lower(a[i]) != lower(b[j]));
            corner = row[j + 1];
            if (corner + 1 < best) best = corner + 1;
            if (row[j] + 1 < best) best = row[j] + 1;
            row[j + 1] = best;
        }
    }
    return row[n];
}

/* Less is nearer; -1: it isn't near at all. */
static int far_from(const BareSeen *s, const BareTarget *t, const char *id, Ids ids) {
    if (ids.a && (s->app_id == ids.a || s->app_id == ids.b)) return 0;
    bool role = t->role ? s->role == t->role : !t->any_box || !s->role;
    if (!t->has_name) return role && (!id[0] || id_of(s)) ? 1000 + (id[0] ? distance(id, id_of(s) + 1) : 0) : -1;
    const char *name = name_of(s);
    if (!role && !strcmp(name, t->name)) return 1;
    int d = distance(t->name, name);
    return role ? 1000 + d : name[0] && d * 3 <= (int)strlen(t->name) ? 2000 + d : -1;
}

int bare__near(const BareSeenList *l, const BareTarget *t, int but, int *out, int max) {
    char id[sizeof t->id + 16];
    Ids ids = ids_of(t);
    int far[BARE_NEAR], n = 0;
    if (t->has_index) snprintf(id, sizeof id, "%s[%u]", t->id, (unsigned)t->index);
    else snprintf(id, sizeof id, "%s", t->id);
    if (max > BARE_NEAR) max = BARE_NEAR;
    for (int i = 0; i < l->count; i++) {
        const BareSeen *s = &l->at[i];
        if (i == but || is(s, t, ids) || !bare__seen_listed(s)) continue;
        int d = far_from(s, t, id, ids), at = n;
        if (d < 0 || (d > 0 && !(s->visible.w > 0 && s->visible.h > 0))) continue;   /* its very ID counts out of view too */
        while (at > 0 && far[at - 1] > d) at--;
        if (at >= max) continue;
        if (n < max) n++;
        for (int k = n - 1; k > at; k--) far[k] = far[k - 1], out[k] = out[k - 1];
        far[at] = d, out[at] = i;
    }
    return n;
}
