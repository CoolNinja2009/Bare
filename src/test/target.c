/* target.c: finding the element a test means, and printing one (target.h). */
#include "target.h"
#include "../core/internal.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* ---- roles ---------------------------------------------------------------- */

static const char *const roles[BARE_ROLE_COUNT] = {
    [BARE_ROLE_NONE] = "box",
    [BARE_ROLE_BUTTON] = "button", [BARE_ROLE_SPLIT_BUTTON] = "split-button", [BARE_ROLE_LINK] = "link",
    [BARE_ROLE_CHECKBOX] = "checkbox", [BARE_ROLE_RADIO] = "radio", [BARE_ROLE_EDIT] = "edit",
    [BARE_ROLE_COMBO_BOX] = "combo-box", [BARE_ROLE_SLIDER] = "slider", [BARE_ROLE_PROGRESS] = "progress",
    [BARE_ROLE_TEXT] = "text", [BARE_ROLE_IMAGE] = "image",
    [BARE_ROLE_LIST] = "list", [BARE_ROLE_LIST_ITEM] = "list-item",
    [BARE_ROLE_TABLE] = "table", [BARE_ROLE_ROW] = "row", [BARE_ROLE_HEADER] = "header",
    [BARE_ROLE_HEADER_ITEM] = "header-item", [BARE_ROLE_TREE] = "tree", [BARE_ROLE_TREE_ITEM] = "tree-item",
    [BARE_ROLE_TAB_LIST] = "tab-list", [BARE_ROLE_TAB] = "tab",
    [BARE_ROLE_MENU_BAR] = "menu-bar", [BARE_ROLE_MENU] = "menu", [BARE_ROLE_MENU_ITEM] = "menu-item",
    [BARE_ROLE_TOOLBAR] = "toolbar", [BARE_ROLE_STATUS_BAR] = "status-bar", [BARE_ROLE_TOOLTIP] = "tooltip",
    [BARE_ROLE_GROUP] = "group", [BARE_ROLE_PANE] = "pane", [BARE_ROLE_DIALOG] = "dialog",
    [BARE_ROLE_SEPARATOR] = "separator", [BARE_ROLE_CELL] = "cell",
};

const char *bare__role_name(BareRole r) {
    const char *name = (int)r >= 0 && (int)r < BARE_ROLE_COUNT ? roles[r] : NULL;
    return name ? name : "?";
}

BareRole bare__role_from(const char *name) {
    for (int r = 1; name && r < BARE_ROLE_COUNT; r++)
        if (roles[r] && !strcmp(roles[r], name)) return (BareRole)r;
    return BARE_ROLE_NONE;
}

/* ---- finding -------------------------------------------------------------- */

/* The IDs a target can mean: #row[3] is BARE_IDI("row", 3), and BARE_ID("row[3]") too, which reads and prints the same. */
typedef struct Ids { BareId a, b; } Ids;

static Ids ids_of(const BareTarget *t) {
    if (!t->id[0]) return (Ids){ 0, 0 };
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

static void print_id(Out *o, const char *id) {   /* "#room[1]" */
    bool plain = id[1] != 0;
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
static void number(Out *o, float v) {
    char buf[32];
    bool long_whole = fabsf(v) >= 1e6f && fabsf(v) < 1e15f;   /* 1234567, not 1.23457e+06 */
    snprintf(buf, sizeof buf, long_whole ? "%.0f" : "%g", (double)(v + 0.0f));   /* + 0: no "-0" */
    for (char *c = buf; *c; c++) if (*c == ',') *c = '.';
    put(o, buf, strlen(buf));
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

static void print(Out *o, const BareSeen *s) {
    bool named = s->name && s->name[0], nameless = !named && needs_name(s->role);
    const char *role = bare__role_name(s->role);
    put(o, role, strlen(role));
    if (!s->role && s->id_name) print_id(o, s->id_name);
    if (named || nameless) { put(o, " ", 1); quoted(o, named ? s->name : ""); }
    if (s->role && s->id_name) print_id(o, s->id_name);

    if (s->role == BARE_ROLE_SLIDER || (s->role == BARE_ROLE_PROGRESS && s->min != s->max)) {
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

    if (nameless) putf(o, "   ! no name: give it .a11y.label");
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
