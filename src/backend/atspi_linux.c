/* atspi_linux.c: AT-SPI over Bare's accessibility tree, so Orca and other screen readers on Linux can read and use a Bare
 * window. The same interface as uia_win32.c (uia.h).
 *
 * A thread of its own talks to D-Bus. It asks org.a11y.Bus if a screen reader is there and waits for a change. When one is
 * there, it connects to the accessibility bus and answers for three kinds of object: the application, the window and each
 * node of the newest BareA11yTree, named by its BareId. The tree is swapped under a lock. What a screen reader asks for
 * (press, type, focus) is queued, and the UI thread does it in the next frame. libdbus loads at run time, so an app starts
 * without it.
 *
 * A long list declares only the items on screen (bare_visible). Each item has its position and the size of the list as
 * attributes (posinset, setsize), which screen readers read out. */
#ifdef __linux__
#include <dlfcn.h>
#include <errno.h>
#include <poll.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/eventfd.h>
#include <unistd.h>
#include <SDL3/SDL.h>
#include "uia.h"

/* ---- libdbus ---------------------------------------------------------------------- */

typedef struct Err { const char *name, *message; unsigned bits; void *pad; } Err;
typedef struct Iter { void *p[16]; int i[8]; } Iter;   /* larger than DBusMessageIter */
typedef struct Conn Conn;
typedef struct Msg Msg;

#define FUNCS(X) \
    X(void, error_init, (Err *)) X(void, error_free, (Err *)) \
    X(Conn *, bus_get_private, (int, Err *)) X(unsigned, bus_register, (Conn *, Err *)) \
    X(const char *, bus_get_unique_name, (Conn *)) X(void, bus_add_match, (Conn *, const char *, Err *)) \
    X(Conn *, connection_open_private, (const char *, Err *)) X(void, connection_close, (Conn *)) X(void, connection_unref, (Conn *)) \
    X(void, connection_set_exit_on_disconnect, (Conn *, unsigned)) X(unsigned, connection_get_unix_fd, (Conn *, int *)) \
    X(unsigned, connection_read_write, (Conn *, int)) X(Msg *, connection_pop_message, (Conn *)) \
    X(unsigned, connection_send, (Conn *, Msg *, uint32_t *)) X(void, connection_flush, (Conn *)) \
    X(Msg *, connection_send_with_reply_and_block, (Conn *, Msg *, int, Err *)) \
    X(Msg *, message_new_method_call, (const char *, const char *, const char *, const char *)) \
    X(Msg *, message_new_method_return, (Msg *)) X(Msg *, message_new_error, (Msg *, const char *, const char *)) \
    X(Msg *, message_new_signal, (const char *, const char *, const char *)) X(void, message_unref, (Msg *)) \
    X(int, message_get_type, (Msg *)) X(const char *, message_get_path, (Msg *)) X(const char *, message_get_interface, (Msg *)) \
    X(const char *, message_get_member, (Msg *)) X(unsigned, message_get_no_reply, (Msg *)) \
    X(unsigned, message_iter_init, (Msg *, Iter *)) X(int, message_iter_get_arg_type, (Iter *)) X(void, message_iter_recurse, (Iter *, Iter *)) \
    X(unsigned, message_iter_next, (Iter *)) X(void, message_iter_get_basic, (Iter *, void *)) X(void, message_iter_init_append, (Msg *, Iter *)) \
    X(unsigned, message_iter_open_container, (Iter *, int, const char *, Iter *)) X(unsigned, message_iter_close_container, (Iter *, Iter *)) \
    X(unsigned, message_iter_append_basic, (Iter *, int, const void *))

#define X(ret, name, args) ret (*name) args;
static struct { FUNCS(X) } db;
#undef X

static bool dbus_load(void) {
    static bool looked, ok;
    if (looked) return ok;
    looked = true;
    void *lib = dlopen("libdbus-1.so.3", RTLD_NOW | RTLD_LOCAL);
    if (!lib) return false;
    void *p;
#define X(ret, name, args) if ((p = dlsym(lib, "dbus_" #name)) == NULL) return false; memcpy(&db.name, &p, sizeof p);
    FUNCS(X)
#undef X
    return ok = true;
}

/* ---- the state -------------------------------------------------------------------- */

#define MAX_PENDING 16
#define MAX_EVENTS  256
#define ACT_SELECT_TEXT 100
#define PATH "/org/a11y/atspi/accessible/"
#define ACC  "org.a11y.atspi."

typedef struct Pending { BareId id; int action; char *text; double value; int anchor, caret; } Pending;
enum { EV_WINDOW = 100, EV_SAY };                              /* after the kinds of BareA11yEventKind */
typedef struct Event { int kind; BareId id; char *text; bool on; } Event;

struct BareUia {
    SDL_Window          *window;
    BareContext         *ctx;
    void               (*wake)(void *user);
    void                *wake_user;
    pthread_t            thread;
    pthread_mutex_t      lock;           /* guards the part below */
    const BareA11yTree  *tree;           /* newest; NULL until the first one is built */
    Pending              pending[MAX_PENDING];   int pending_count;
    Event                events[MAX_EVENTS];     int event_count;
    char                 title[256];
    int                  x, y;           /* of the window on the screen; 0 where the system does not tell (Wayland) */
    bool                 active;
    bool                 listening, stop;
    int                  kick;           /* eventfd: there are events, or it is time to stop */
    /* only the D-Bus thread */
    Conn                *session, *bus;
    char                 name[128];      /* on the accessibility bus */
    char                 desk_name[128], desk_path[128];   /* the parent of the application */
    int                  app_id;
    BareId               field;          /* the text field with focus, and its text as the screen reader knows it */
    char                *field_text;
};
static BareUia the;

static void poke(BareUia *u) { uint64_t one = 1; ssize_t k = write(u->kick, &one, sizeof one); (void)k; }

static void ask(BareUia *u, BareId id, int action, const char *text, double value, int anchor, int caret) {
    if (u->pending_count < MAX_PENDING)
        u->pending[u->pending_count++] = (Pending){ id, action, text ? strdup(text) : NULL, value, anchor, caret };
    if (u->wake) u->wake(u->wake_user);
}

/* ---- messages --------------------------------------------------------------------- */

static void put(Iter *it, int type, const void *v) { db.message_iter_append_basic(it, type, v); }
static void put_s(Iter *it, const char *s) { if (!s) s = ""; put(it, 's', &s); }
static void put_i(Iter *it, int v) { int32_t i = v; put(it, 'i', &i); }
static void put_u(Iter *it, uint32_t v) { put(it, 'u', &v); }
static void put_b(Iter *it, bool v) { uint32_t b = v; put(it, 'b', &b); }
static void put_d(Iter *it, double v) { put(it, 'd', &v); }
static void put_ref(Iter *it, const char *name, const char *path) {
    Iter s;
    db.message_iter_open_container(it, 'r', NULL, &s);
    put_s(&s, name);
    put(&s, 'o', &path);
    db.message_iter_close_container(it, &s);
}
static void put_pair(Iter *a, const char *k, const char *v) {
    Iter e;
    db.message_iter_open_container(a, 'e', NULL, &e);
    put_s(&e, k);
    put_s(&e, v);
    db.message_iter_close_container(a, &e);
}
static void put_empty(Iter *it, const char *sig) {
    Iter a;
    db.message_iter_open_container(it, 'a', sig, &a);
    db.message_iter_close_container(it, &a);
}

static void node_path(BareId id, char out[80]) { snprintf(out, 80, PATH "%llx", (unsigned long long)id); }
static void put_node(BareUia *u, Iter *it, BareId id) {
    char p[80];
    node_path(id, p);
    put_ref(it, u->name, p);
}
static void put_null(Iter *it) { put_ref(it, "", "/org/a11y/atspi/null"); }

/* ---- what a node is --------------------------------------------------------------- */

static uint32_t role_of(const BareA11yNode *n) {
    switch (n->role) {
    case BARE_ROLE_BUTTON:       return n->checked ? 62 : 43;
    case BARE_ROLE_SPLIT_BUTTON: return 43;
    case BARE_ROLE_LINK:         return 88;
    case BARE_ROLE_CHECKBOX:     return 7;
    case BARE_ROLE_RADIO:        return 44;
    case BARE_ROLE_EDIT:         return n->password ? 40 : 79;
    case BARE_ROLE_COMBO_BOX:    return 11;
    case BARE_ROLE_SLIDER:       return 51;
    case BARE_ROLE_PROGRESS:     return 42;
    case BARE_ROLE_TEXT:         return 29;
    case BARE_ROLE_IMAGE:        return 27;
    case BARE_ROLE_LIST:         return 31;
    case BARE_ROLE_LIST_ITEM:    return 32;
    case BARE_ROLE_TABLE:        return 55;
    case BARE_ROLE_ROW:          return 90;
    case BARE_ROLE_HEADER:       return 71;
    case BARE_ROLE_HEADER_ITEM:  return 57;
    case BARE_ROLE_TREE:         return 65;
    case BARE_ROLE_TREE_ITEM:    return 91;
    case BARE_ROLE_TAB_LIST:     return 38;
    case BARE_ROLE_TAB:          return 37;
    case BARE_ROLE_MENU_BAR:     return 34;
    case BARE_ROLE_MENU:         return 33;
    case BARE_ROLE_MENU_ITEM:    return n->checked ? 8 : 35;
    case BARE_ROLE_TOOLBAR:      return 63;
    case BARE_ROLE_STATUS_BAR:   return 54;
    case BARE_ROLE_TOOLTIP:      return 64;
    case BARE_ROLE_DIALOG:       return 16;
    case BARE_ROLE_SEPARATOR:    return 50;
    case BARE_ROLE_CELL:         return 56;
    default:                     return 39;    /* a panel */
    }
}
static const char *role_name(uint32_t r) {
    static const struct { uint32_t r; const char *s; } names[] = {
        { 7, "check box" }, { 8, "check menu item" }, { 11, "combo box" }, { 16, "dialog" }, { 23, "frame" }, { 27, "image" }, { 29, "label" },
        { 31, "list" }, { 32, "list item" }, { 33, "menu" }, { 34, "menu bar" }, { 35, "menu item" }, { 37, "page tab" }, { 38, "page tab list" },
        { 39, "panel" }, { 40, "password text" }, { 42, "progress bar" }, { 43, "push button" }, { 44, "radio button" }, { 50, "separator" },
        { 51, "slider" }, { 54, "status bar" }, { 55, "table" }, { 56, "table cell" }, { 57, "table column header" }, { 62, "toggle button" },
        { 63, "tool bar" }, { 64, "tool tip" }, { 65, "tree" }, { 71, "header" }, { 75, "application" }, { 79, "entry" }, { 88, "link" },
        { 90, "table row" }, { 91, "tree item" } };
    for (size_t i = 0; i < sizeof names / sizeof *names; i++) if (names[i].r == r) return names[i].s;
    return "unknown";
}

static bool is_item(BareRole r) {
    return r == BARE_ROLE_LIST_ITEM || r == BARE_ROLE_ROW || r == BARE_ROLE_TREE_ITEM || r == BARE_ROLE_TAB;
}
static bool can_press(const BareA11yNode *n) {
    switch (n->role) {
    case BARE_ROLE_BUTTON: case BARE_ROLE_SPLIT_BUTTON: case BARE_ROLE_LINK: case BARE_ROLE_CHECKBOX: case BARE_ROLE_RADIO:
    case BARE_ROLE_COMBO_BOX: case BARE_ROLE_LIST_ITEM: case BARE_ROLE_ROW: case BARE_ROLE_HEADER_ITEM: case BARE_ROLE_TREE_ITEM:
    case BARE_ROLE_TAB: case BARE_ROLE_MENU_ITEM:
        return true;
    default:
        return false;
    }
}
static bool has_text(const BareA11yNode *n)  { return n->role == BARE_ROLE_EDIT || n->role == BARE_ROLE_TEXT; }
static bool has_value(const BareA11yNode *n) { return n->role == BARE_ROLE_SLIDER || n->role == BARE_ROLE_PROGRESS; }
static bool has_items(const BareA11yNode *n) {
    return n->role == BARE_ROLE_LIST || n->role == BARE_ROLE_TABLE || n->role == BARE_ROLE_TREE || n->role == BARE_ROLE_TAB_LIST;
}
static bool editable(const BareA11yNode *n) { return n->role == BARE_ROLE_EDIT && !n->disabled && !n->read_only; }

/* States: the numbers of AtspiStateType */
enum { ST_ACTIVE = 1, ST_CHECKED = 4, ST_COLLAPSED, ST_EDITABLE = 7, ST_ENABLED, ST_EXPANDABLE, ST_EXPANDED, ST_FOCUSABLE, ST_FOCUSED,
       ST_MODAL = 16, ST_MULTISELECTABLE = 18, ST_SELECTABLE = 22, ST_SELECTED, ST_SENSITIVE, ST_SHOWING, ST_SINGLE_LINE,
       ST_TRANSIENT = 28, ST_VISIBLE = 30, ST_INDETERMINATE = 32, ST_SELECTABLE_TEXT = 38, ST_CHECKABLE = 41, ST_READ_ONLY = 43 };
#define BIT(s) ((uint64_t)1 << (s))

static uint64_t states_of(const BareA11yTree *t, int k) {
    const BareA11yNode *n = &t->nodes[k];
    /* transient: a client does not keep the children, which change with each scroll */
    uint64_t s = BIT(ST_VISIBLE) | BIT(ST_TRANSIENT);
    if (!n->offscreen) s |= BIT(ST_SHOWING);
    if (!n->disabled) s |= BIT(ST_ENABLED) | BIT(ST_SENSITIVE);
    if (n->focusable) s |= BIT(ST_FOCUSABLE);
    if (t->focus == k) s |= BIT(ST_FOCUSED);
    if (is_item(n->role)) s |= BIT(ST_SELECTABLE);
    if (n->selected) s |= BIT(ST_SELECTED);
    if (n->role == BARE_ROLE_CHECKBOX || n->role == BARE_ROLE_RADIO || n->checked) s |= BIT(ST_CHECKABLE);
    if (n->checked) s |= BIT(ST_CHECKED);
    if (n->mixed) s |= BIT(ST_INDETERMINATE);
    if (n->multiple) s |= BIT(ST_MULTISELECTABLE);
    if (n->read_only) s |= BIT(ST_READ_ONLY);
    if (n->expand) s |= BIT(ST_EXPANDABLE) | BIT(n->expand == BARE_EXPANDED ? ST_EXPANDED : ST_COLLAPSED);
    if (n->role == BARE_ROLE_EDIT) s |= BIT(ST_SINGLE_LINE) | BIT(ST_SELECTABLE_TEXT);
    if (editable(n)) s |= BIT(ST_EDITABLE);
    if (n->role == BARE_ROLE_DIALOG) s |= BIT(ST_MODAL);
    return s;
}

/* The text that a client reads from the node: a field's own text, or the name of a label. */
static const char *text_of(const BareA11yTree *t, const BareA11yNode *n) {
    const char *s = n->role == BARE_ROLE_EDIT ? (n->password ? NULL : bare_a11y_str(t, n->value)) : bare_a11y_str(t, n->name);
    return s ? s : "";
}
static int chars(const char *s, int bytes) {        /* characters in the first bytes; -1: all */
    int n = 0;
    for (int i = 0; s[i] && (bytes < 0 || i < bytes); i++) n += ((unsigned char)s[i] & 0xC0) != 0x80;
    return n;
}
static int byte_at(const char *s, int ch) {         /* the byte where character ch starts */
    int i = 0;
    if (ch < 0) return (int)strlen(s);
    for (; s[i]; i++) if (((unsigned char)s[i] & 0xC0) != 0x80 && ch-- == 0) return i;
    return i;
}
static char *slice(const char *s, int from, int to) {   /* bytes; free it */
    int n = (int)strlen(s);
    if (to > n) to = n;
    if (from < 0 || from > to) from = to;
    char *out = malloc((size_t)(to - from) + 1);
    if (!out) return NULL;
    memcpy(out, s + from, (size_t)(to - from));
    out[to - from] = 0;
    return out;
}

/* ---- answers ---------------------------------------------------------------------- */

typedef enum Kind { K_NONE, K_APP, K_WINDOW, K_NODE } Kind;
typedef struct Obj { Kind kind; BareId id; int k; const BareA11yTree *t; const BareA11yNode *n; } Obj;

static Obj object(BareUia *u, const char *path) {
    Obj o = { K_NONE, 0, -1, u->tree, NULL };
    if (!path || strncmp(path, PATH, sizeof PATH - 1) != 0) return o;
    path += sizeof PATH - 1;
    if (!strcmp(path, "root")) o.kind = K_APP;
    else if (!strcmp(path, "window")) o.kind = K_WINDOW;
    else {
        char *end;
        o.id = strtoull(path, &end, 16);
        o.k = o.t && !*end ? bare_a11y_find(o.t, o.id) : -1;
        if (o.k >= 0) { o.kind = K_NODE; o.n = &o.t->nodes[o.k]; }
    }
    return o;
}

/* The child after `k` (-1: the first one), -1 at the end */
static int next_child(const Obj *o, int k) {
    if (!o->t || o->kind == K_APP) return -1;
    if (k >= 0) return o->t->nodes[k].next;
    if (o->kind == K_NODE) return o->n->first_child;
    for (int i = 0; i < o->t->count; i++) if (o->t->nodes[i].parent < 0) return i;
    return -1;
}
static int child_count(const Obj *o) {
    if (o->kind == K_APP) return 1;
    int n = 0;
    for (int k = next_child(o, -1); k >= 0; k = next_child(o, k)) n++;
    return n;
}
static void put_child(BareUia *u, Iter *it, const Obj *o, int index) {
    if (o->kind == K_APP && index == 0) { put_ref(it, u->name, PATH "window"); return; }
    int k = next_child(o, -1);
    while (k >= 0 && index-- > 0) k = next_child(o, k);
    if (k >= 0) put_node(u, it, o->t->nodes[k].id); else put_null(it);
}
static void put_parent(BareUia *u, Iter *it, const Obj *o) {
    if (o->kind == K_APP) put_ref(it, u->desk_name, u->desk_path[0] ? u->desk_path : "/org/a11y/atspi/null");
    else if (o->kind == K_WINDOW) put_ref(it, u->name, PATH "root");
    else if (o->n->parent < 0) put_ref(it, u->name, PATH "window");
    else put_node(u, it, o->t->nodes[o->n->parent].id);
}
static uint32_t obj_role(const Obj *o) { return o->kind == K_APP ? 75 : o->kind == K_WINDOW ? 23 : role_of(o->n); }

static uint64_t obj_states(BareUia *u, const Obj *o) {
    if (o->kind == K_NODE) return states_of(o->t, o->k);
    uint64_t s = BIT(ST_VISIBLE) | BIT(ST_SHOWING) | BIT(ST_ENABLED) | BIT(ST_SENSITIVE);
    return o->kind == K_WINDOW ? s | BIT(ST_TRANSIENT) | (u->active ? BIT(ST_ACTIVE) : 0) : s;
}

static bool implements(const Obj *o, const char *face) {      /* without org.a11y.atspi. */
    if (!strcmp(face, "Accessible")) return true;
    if (o->kind == K_APP) return !strcmp(face, "Application");
    if (!strcmp(face, "Component")) return true;
    if (o->kind != K_NODE) return false;
    if (!strcmp(face, "Action"))       return can_press(o->n);
    if (!strcmp(face, "Text"))         return has_text(o->n);
    if (!strcmp(face, "EditableText")) return editable(o->n);
    if (!strcmp(face, "Value"))        return has_value(o->n);
    if (!strcmp(face, "Selection"))    return has_items(o->n);
    return false;
}

/* Coordinates: 0 the screen, 1 the window, 2 the parent */
static void extents(BareUia *u, const Obj *o, uint32_t from, int r[4]) {
    BareRect b = o->kind == K_NODE ? o->n->rect : (BareRect){ 0, 0, o->t ? o->t->width : 0, o->t ? o->t->height : 0 };
    float x = b.x, y = b.y;
    if (from == 0) x += (float)u->x, y += (float)u->y;
    if (from == 2 && o->kind == K_NODE && o->n->parent >= 0) { x -= o->t->nodes[o->n->parent].rect.x; y -= o->t->nodes[o->n->parent].rect.y; }
    r[0] = (int)x; r[1] = (int)y; r[2] = (int)(b.w + 0.5f); r[3] = (int)(b.h + 0.5f);
}

/* What a double click or a press does */
static const char *action_name(const BareA11yNode *n, int i) {
    if (i == 0) return is_item(n->role) ? "select" : n->role == BARE_ROLE_CHECKBOX || n->role == BARE_ROLE_RADIO ? "toggle" : "click";
    return i == 1 && is_item(n->role) && n->role != BARE_ROLE_TAB ? "open" : NULL;
}
static int action_count(const BareA11yNode *n) { return !can_press(n) ? 0 : action_name(n, 1) ? 2 : 1; }

static int get_int(Iter *in) {      /* the next argument, for i and u */
    int32_t v = 0;
    int t = db.message_iter_get_arg_type(in);
    if (t == 'i' || t == 'u') db.message_iter_get_basic(in, &v);
    db.message_iter_next(in);
    return v;
}
static const char *get_str(Iter *in) {
    const char *s = "";
    int t = db.message_iter_get_arg_type(in);
    if (t == 's' || t == 'o') db.message_iter_get_basic(in, &s);
    db.message_iter_next(in);
    return s;
}

/* One property as a variant. false: the object does not have it. */
static bool property(BareUia *u, const Obj *o, const char *face, const char *name, Iter *out) {
    Iter v;
    const BareA11yNode *n = o->n;
#define VARIANT(sig, code) do { db.message_iter_open_container(out, 'v', sig, &v); code; db.message_iter_close_container(out, &v); return true; } while (0)
#define IS(s) !strcmp(name, s)
    if (!implements(o, face)) return false;
    if (!strcmp(face, "Accessible")) {
        if (IS("Name")) VARIANT("s", put_s(&v, n ? bare_a11y_str(o->t, n->name) : o->kind == K_APP ? program_invocation_short_name : u->title));
        if (IS("Description")) {
            char d[1024] = "";
            const char *part[] = { NULL, n ? bare_a11y_str(o->t, n->status) : NULL, n ? bare_a11y_str(o->t, n->help) : NULL };
            if (n && n->role != BARE_ROLE_EDIT && !has_value(n)) part[0] = bare_a11y_str(o->t, n->value);
            for (int i = 0; i < 3; i++)
                if (part[i] && part[i][0]) {
                    size_t at = strlen(d);
                    snprintf(d + at, sizeof d - at, "%s%s", at ? ", " : "", part[i]);
                }
            size_t end = strlen(d);                       /* a character that did not fit is not cut in two */
            if (end == sizeof d - 1) { while (end && ((unsigned char)d[end - 1] & 0xC0) == 0x80) end--; if (end) d[end - 1] = 0; }
            VARIANT("s", put_s(&v, d));
        }
        if (IS("Parent")) VARIANT("(so)", put_parent(u, &v, o));
        if (IS("ChildCount")) VARIANT("i", put_i(&v, child_count(o)));
        if (IS("Locale")) VARIANT("s", put_s(&v, ""));
        if (IS("AccessibleId") || IS("HelpText")) VARIANT("s", put_s(&v, ""));
    } else if (!strcmp(face, "Application")) {
        if (IS("ToolkitName")) VARIANT("s", put_s(&v, "Bare"));
        if (IS("Version") || IS("ToolkitVersion")) VARIANT("s", put_s(&v, "1"));
        if (IS("AtspiVersion") || IS("InterfaceVersion")) VARIANT("s", put_s(&v, "2.1"));
        if (IS("Id")) VARIANT("i", put_i(&v, u->app_id));
    } else if (!strcmp(face, "Action")) {
        if (IS("NActions")) VARIANT("i", put_i(&v, action_count(n)));
    } else if (!strcmp(face, "Text")) {
        const char *s = text_of(o->t, n);
        if (IS("CharacterCount")) VARIANT("i", put_i(&v, chars(s, -1)));
        if (IS("CaretOffset")) VARIANT("i", put_i(&v, n->caret < 0 ? -1 : chars(s, n->caret)));
    } else if (!strcmp(face, "Value")) {
        if (IS("MinimumValue")) VARIANT("d", put_d(&v, n->min));
        if (IS("MaximumValue")) VARIANT("d", put_d(&v, n->max));
        if (IS("MinimumIncrement")) VARIANT("d", put_d(&v, 0));
        if (IS("CurrentValue")) VARIANT("d", put_d(&v, n->now));
        if (IS("Text")) VARIANT("s", put_s(&v, bare_a11y_str(o->t, n->value)));
    } else if (!strcmp(face, "Selection")) {
        int c = 0;
        for (int k = o->k + 1; k < o->t->count; k++) c += o->t->nodes[k].container == o->k && o->t->nodes[k].selected;
        if (IS("NSelectedChildren")) VARIANT("i", put_i(&v, c));
    }
    return false;
#undef IS
#undef VARIANT
}

static const char *const properties[][8] = {
    { "Accessible", "Name", "Description", "Parent", "ChildCount", "Locale", "AccessibleId" }, { "Application", "ToolkitName", "Version", "AtspiVersion", "Id" },
    { "Action", "NActions" }, { "Text", "CharacterCount", "CaretOffset" }, { "Value", "MinimumValue", "MaximumValue", "MinimumIncrement", "CurrentValue", "Text" },
    { "Selection", "NSelectedChildren" } };

static void put_attributes(Iter *it, const Obj *o) {
    Iter a;
    char s[24];
    db.message_iter_open_container(it, 'a', "{ss}", &a);
    put_pair(&a, "toolkit", "Bare");
    if (o->n) {
        const BareA11yNode *n = o->n;
        if (n->index > 0) { snprintf(s, sizeof s, "%d", n->index); put_pair(&a, "posinset", s); }
        if (n->index > 0 && n->count > 0) { snprintf(s, sizeof s, "%d", n->count); put_pair(&a, "setsize", s); }
        if (n->level > 0) { snprintf(s, sizeof s, "%d", n->level); put_pair(&a, "level", s); }
        const char *keys = bare_a11y_str(o->t, n->keys);
        if (keys && *keys) put_pair(&a, "keyshortcuts", keys);
    }
    db.message_iter_close_container(it, &a);
}

static bool accessible(BareUia *u, const Obj *o, const char *m, Iter *in, Iter *out) {
    if (!strcmp(m, "GetChildAtIndex")) put_child(u, out, o, get_int(in));
    else if (!strcmp(m, "GetChildren")) {
        Iter a;
        db.message_iter_open_container(out, 'a', "(so)", &a);
        if (o->kind == K_APP) put_child(u, &a, o, 0);
        for (int k = next_child(o, -1); k >= 0; k = next_child(o, k)) put_node(u, &a, o->t->nodes[k].id);
        db.message_iter_close_container(out, &a);
    } else if (!strcmp(m, "GetIndexInParent")) {
        int i = o->kind == K_WINDOW ? 0 : -1;
        if (o->n) for (int k = o->k; k >= 0; k = o->t->nodes[k].prev) i++;
        put_i(out, i);
    } else if (!strcmp(m, "GetRelationSet")) put_empty(out, "(ua(so))");
    else if (!strcmp(m, "GetRole")) put_u(out, obj_role(o));
    else if (!strcmp(m, "GetRoleName") || !strcmp(m, "GetLocalizedRoleName")) put_s(out, role_name(obj_role(o)));
    else if (!strcmp(m, "GetState")) {
        uint64_t s = obj_states(u, o);
        Iter a;
        db.message_iter_open_container(out, 'a', "u", &a);
        put_u(&a, (uint32_t)s);
        put_u(&a, (uint32_t)(s >> 32));
        db.message_iter_close_container(out, &a);
    } else if (!strcmp(m, "GetAttributes")) put_attributes(out, o);
    else if (!strcmp(m, "GetApplication")) put_ref(out, u->name, PATH "root");
    else if (!strcmp(m, "GetInterfaces")) {
        static const char *const all[] = { "Accessible", "Application", "Component", "Action", "Text", "EditableText", "Value", "Selection" };
        Iter a;
        db.message_iter_open_container(out, 'a', "s", &a);
        for (size_t i = 0; i < sizeof all / sizeof *all; i++)
            if (implements(o, all[i])) { char s[64]; snprintf(s, sizeof s, ACC "%s", all[i]); put_s(&a, s); }
        db.message_iter_close_container(out, &a);
    } else return false;
    return true;
}

static bool component(BareUia *u, const Obj *o, const char *m, Iter *in, Iter *out) {
    int r[4];
    if (!strcmp(m, "GetExtents")) {
        Iter s;
        extents(u, o, (uint32_t)get_int(in), r);
        db.message_iter_open_container(out, 'r', NULL, &s);
        for (int i = 0; i < 4; i++) put_i(&s, r[i]);
        db.message_iter_close_container(out, &s);
    } else if (!strcmp(m, "GetPosition")) { extents(u, o, (uint32_t)get_int(in), r); put_i(out, r[0]); put_i(out, r[1]); }
    else if (!strcmp(m, "GetSize")) { extents(u, o, 1, r); put_i(out, r[2]); put_i(out, r[3]); }
    else if (!strcmp(m, "Contains") || !strcmp(m, "GetAccessibleAtPoint")) {
        int x = get_int(in), y = get_int(in);
        uint32_t from = (uint32_t)get_int(in);
        extents(u, o, from, r);
        bool inside = x >= r[0] && y >= r[1] && x < r[0] + r[2] && y < r[1] + r[3];
        if (m[0] == 'C') { put_b(out, inside); return true; }
        int w[4];
        extents(u, o, 1, w);
        float px = (float)(x - r[0] + w[0]), py = (float)(y - r[1] + w[1]);
        int hit = -1;                                  /* the last (top) node at the point that is below the object */
        for (int k = 0; inside && o->t && k < o->t->count; k++) {
            const BareA11yNode *n = &o->t->nodes[k];
            if (n->offscreen || px < n->rect.x || py < n->rect.y || px >= n->rect.x + n->rect.w || py >= n->rect.y + n->rect.h) continue;
            int p = k;
            while (p >= 0 && p != o->k) p = o->t->nodes[p].parent;
            if (p == o->k) hit = k;
        }
        if (hit >= 0) put_node(u, out, o->t->nodes[hit].id); else put_null(out);
    } else if (!strcmp(m, "GetLayer")) put_u(out, o->kind == K_WINDOW ? 7 : 3);
    else if (!strcmp(m, "GetMDIZOrder")) { int16_t z = 0; put(out, 'n', &z); }
    else if (!strcmp(m, "GetAlpha")) put_d(out, 1);
    else if (!strcmp(m, "GrabFocus")) {
        bool can = o->n && o->n->focusable && !o->n->disabled;
        if (can) ask(u, o->id, BARE_A11Y_SET_FOCUS, NULL, 0, 0, 0);
        put_b(out, can);
    } else if (!strcmp(m, "ScrollTo")) {
        if (o->n) ask(u, o->id, BARE_A11Y_SHOW, NULL, 0, 0, 0);
        put_b(out, o->n != NULL);
    } else return false;
    return true;
}

static bool action(BareUia *u, const Obj *o, const char *m, Iter *in, Iter *out) {
    int i = strcmp(m, "GetActions") ? get_int(in) : 0;
    bool there = i >= 0 && i < action_count(o->n);
    if (!strcmp(m, "GetName") || !strcmp(m, "GetLocalizedName")) put_s(out, there ? action_name(o->n, i) : "");
    else if (!strcmp(m, "GetDescription")) put_s(out, "");
    else if (!strcmp(m, "GetKeyBinding")) put_s(out, there && i == 0 ? bare_a11y_str(o->t, o->n->keys) : "");
    else if (!strcmp(m, "GetActions")) {
        Iter a, s;
        db.message_iter_open_container(out, 'a', "(sss)", &a);
        for (i = 0; i < action_count(o->n); i++) {
            db.message_iter_open_container(&a, 'r', NULL, &s);
            put_s(&s, action_name(o->n, i));
            put_s(&s, "");
            put_s(&s, i ? "" : bare_a11y_str(o->t, o->n->keys));
            db.message_iter_close_container(&a, &s);
        }
        db.message_iter_close_container(out, &a);
    } else if (!strcmp(m, "DoAction")) {
        there = there && !o->n->disabled;
        if (there) ask(u, o->id, i ? BARE_A11Y_DOUBLE : BARE_A11Y_CLICK, NULL, 0, 0, 0);
        put_b(out, there);
    } else return false;
    return true;
}

/* The part of the text around a character. unit: 'c' a character, 'w' a word, anything else a line. Bytes. */
static void part(const char *s, int at, int unit, int *from, int *to) {
    int n = (int)strlen(s), a = byte_at(s, at), b;
    if (unit == 'c') {
        for (b = a < n ? a + 1 : a; b < n && ((unsigned char)s[b] & 0xC0) == 0x80; b++) {}
    } else if (unit == 'w') {
        while (a > 0 && !(strchr(" \t\n", s[a - 1]) && !strchr(" \t\n", s[a]))) a--;     /* a word with the spaces after it */
        for (b = a; b < n && !strchr(" \t\n", s[b]); b++) {}
        while (b < n && strchr(" \t\n", s[b])) b++;
    } else {
        while (a > 0 && s[a - 1] != '\n') a--;
        for (b = a; b < n && s[b] != '\n'; b++) {}
        if (b < n) b++;
    }
    *from = a;
    *to = b;
}

static bool text(BareUia *u, const Obj *o, const char *m, Iter *in, Iter *out) {
    const char *s = text_of(o->t, o->n);
    const BareA11yNode *n = o->n;
    bool field = n->role == BARE_ROLE_EDIT, sel = field && n->caret >= 0 && n->anchor >= 0 && n->caret != n->anchor;
    if (!strcmp(m, "GetText")) {
        int a = get_int(in), b = get_int(in);
        char *t = slice(s, byte_at(s, a < 0 ? 0 : a), byte_at(s, b));
        put_s(out, t);
        free(t);
    } else if (!strcmp(m, "GetStringAtOffset") || !strcmp(m, "GetTextAtOffset")) {
        int at = get_int(in), g = get_int(in), from, to;
        bool string = m[3] == 'S';          /* granularity: 0 char, 1 word, 2 sentence, 3 line, 4 paragraph; boundary: 0 char, 1-2 word */
        part(s, at, g == 0 ? 'c' : g == 1 || (!string && g == 2) ? 'w' : 'l', &from, &to);
        char *t = slice(s, from, to);
        put_s(out, t);
        put_i(out, chars(s, from));
        put_i(out, chars(s, to));
        free(t);
    } else if (!strcmp(m, "GetCharacterAtOffset")) {
        const unsigned char *c = (const unsigned char *)s + byte_at(s, get_int(in));
        int v = *c < 0x80 ? *c : *c < 0xE0 ? *c & 0x1F : *c < 0xF0 ? *c & 0x0F : *c & 7;
        if (*c >= 0x80) while ((*++c & 0xC0) == 0x80) v = v << 6 | (*c & 0x3F);
        put_i(out, v);
    } else if (!strcmp(m, "GetNSelections")) put_i(out, sel);
    else if (!strcmp(m, "GetSelection")) {
        int a = sel ? chars(s, n->anchor) : 0, b = sel ? chars(s, n->caret) : 0;
        put_i(out, a < b ? a : b);
        put_i(out, a < b ? b : a);
    } else if (!strcmp(m, "SetSelection") || !strcmp(m, "AddSelection") || !strcmp(m, "SetCaretOffset") || !strcmp(m, "RemoveSelection")) {
        if (!strcmp(m, "SetSelection")) get_int(in);     /* the number of the selection: there is one */
        int a = m[0] == 'R' ? 0 : get_int(in), b = m[3] == 'C' ? a : m[0] == 'R' ? 0 : get_int(in);
        if (m[0] == 'R' && n->caret >= 0) a = b = chars(s, n->caret);
        if (field) ask(u, o->id, ACT_SELECT_TEXT, NULL, 0, byte_at(s, a), byte_at(s, b));
        put_b(out, field);
    } else if (!strcmp(m, "GetAttributes") || !strcmp(m, "GetAttributeRun")) { put_empty(out, "{ss}"); put_i(out, 0); put_i(out, chars(s, -1)); }
    else if (!strcmp(m, "GetDefaultAttributes") || !strcmp(m, "GetDefaultAttributeSet")) put_empty(out, "{ss}");
    else if (!strcmp(m, "GetCharacterExtents") || !strcmp(m, "GetRangeExtents")) {
        int r[4];
        get_int(in);
        if (m[3] == 'R') get_int(in);
        extents(u, o, (uint32_t)get_int(in), r);         /* the rectangle of the field: Bare does not give one for each character */
        for (int i = 0; i < 4; i++) put_i(out, r[i]);
    } else return false;
    return true;
}

static bool edit_text(BareUia *u, const Obj *o, const char *m, Iter *in, Iter *out) {
    const char *s = text_of(o->t, o->n);
    int n = (int)strlen(s), a, b;
    const char *add = "";
    if (!strcmp(m, "SetTextContents")) { a = 0; b = n; add = get_str(in); }
    else if (!strcmp(m, "InsertText")) { a = b = byte_at(s, get_int(in)); add = get_str(in); }
    else if (!strcmp(m, "DeleteText")) { a = byte_at(s, get_int(in)); b = byte_at(s, get_int(in)); }
    else return false;
    size_t k = strlen(add);
    char *t = b >= a ? malloc((size_t)n + k + 1) : NULL;
    if (t) {
        memcpy(t, s, (size_t)a);
        memcpy(t + a, add, k);
        memcpy(t + a + k, s + b, (size_t)(n - b) + 1);
        ask(u, o->id, BARE_A11Y_SET_TEXT, t, 0, 0, 0);
    }
    put_b(out, t != NULL);
    free(t);
    return true;
}

static bool selection(BareUia *u, const Obj *o, const char *m, Iter *in, Iter *out) {
    int i = get_int(in), found = -1;
    if (!strcmp(m, "GetSelectedChild")) {
        for (int k = o->k + 1; k < o->t->count && found < 0; k++)
            if (o->t->nodes[k].container == o->k && o->t->nodes[k].selected && i-- == 0) found = k;
        if (found >= 0) put_node(u, out, o->t->nodes[found].id); else put_null(out);
        return true;
    }
    found = next_child(o, -1);
    while (found >= 0 && i-- > 0) found = next_child(o, found);
    const BareA11yNode *c = found >= 0 ? &o->t->nodes[found] : NULL;
    if (!strcmp(m, "IsChildSelected")) put_b(out, c && c->selected);
    else if (!strcmp(m, "SelectChild")) {
        if (c && is_item(c->role)) ask(u, c->id, BARE_A11Y_CLICK, NULL, 0, 0, 0);
        put_b(out, c && is_item(c->role));
    } else if (!strcmp(m, "SelectAll") || !strcmp(m, "ClearSelection") || !strcmp(m, "DeselectChild") || !strcmp(m, "DeselectSelectedChild")) put_b(out, false);
    else return false;
    return true;
}

static void answer(BareUia *u, Msg *q) {
    const char *face = db.message_get_interface(q), *m = db.message_get_member(q), *path = db.message_get_path(q);
    if (db.message_get_type(q) != 1 || !m) return;      /* only calls */
    Msg *r = db.message_new_method_return(q);
    if (!r) return;
    Iter in, out;
    if (!db.message_iter_init(q, &in)) memset(&in, 0, sizeof in);
    bool args = db.message_iter_init(q, &in) != 0, ok = false, gone = false;
    db.message_iter_init_append(r, &out);
    if (!face) face = "";
    pthread_mutex_lock(&u->lock);
    Obj o = object(u, path);
    if (!strcmp(face, "org.freedesktop.DBus.Peer") && !strcmp(m, "Ping")) ok = true;
    else if (!strcmp(face, "org.freedesktop.DBus.Introspectable")) { put_s(&out, "<node/>"); ok = true; }
    else if (!strcmp(face, ACC "Cache")) { if (!strcmp(m, "GetItems")) { put_empty(&out, "((so)(so)(so)iiassusau)"); ok = true; } }
    else if (o.kind == K_NONE) gone = true;
    else if (!strcmp(face, "org.freedesktop.DBus.Properties") && args) {
        const char *of = get_str(&in);
        of = strncmp(of, ACC, sizeof ACC - 1) ? "" : of + sizeof ACC - 1;
        if (!strcmp(m, "Get")) ok = property(u, &o, of, get_str(&in), &out);
        else if (!strcmp(m, "GetAll")) {
            Iter a, e;
            ok = true;
            db.message_iter_open_container(&out, 'a', "{sv}", &a);
            for (size_t i = 0; i < sizeof properties / sizeof *properties; i++)
                if (!strcmp(properties[i][0], of) && implements(&o, of))
                    for (int k = 1; k < 8 && properties[i][k]; k++) {
                        db.message_iter_open_container(&a, 'e', NULL, &e);
                        put_s(&e, properties[i][k]);
                        property(u, &o, of, properties[i][k], &e);
                        db.message_iter_close_container(&a, &e);
                    }
            db.message_iter_close_container(&out, &a);
        } else if (!strcmp(m, "Set")) {
            const char *what = get_str(&in);
            Iter v;
            db.message_iter_recurse(&in, &v);
            int t = db.message_iter_get_arg_type(&v);
            if (o.kind == K_APP && !strcmp(what, "Id") && t == 'i') { db.message_iter_get_basic(&v, &u->app_id); ok = true; }
            if (o.n && o.n->role == BARE_ROLE_SLIDER && !o.n->disabled && !strcmp(what, "CurrentValue") && t == 'd') {
                double d;
                db.message_iter_get_basic(&v, &d);
                ask(u, o.id, BARE_A11Y_SET_VALUE, NULL, d, 0, 0);
                ok = true;
            }
        }
    } else if (!strncmp(face, ACC, sizeof ACC - 1) && implements(&o, face + sizeof ACC - 1)) {
        face += sizeof ACC - 1;
        if (!strcmp(face, "Accessible")) ok = accessible(u, &o, m, &in, &out);
        else if (!strcmp(face, "Component")) ok = component(u, &o, m, &in, &out);
        else if (!strcmp(face, "Action")) ok = action(u, &o, m, &in, &out);
        else if (!strcmp(face, "Text")) ok = text(u, &o, m, &in, &out);
        else if (!strcmp(face, "EditableText")) ok = edit_text(u, &o, m, &in, &out);
        else if (!strcmp(face, "Selection")) ok = selection(u, &o, m, &in, &out);
        else if (!strcmp(face, "Application") && !strcmp(m, "GetLocale")) { put_s(&out, ""); ok = true; }
    }
    pthread_mutex_unlock(&u->lock);
    if (!ok) {
        db.message_unref(r);
        r = db.message_new_error(q, gone ? "org.freedesktop.DBus.Error.UnknownObject" : "org.freedesktop.DBus.Error.UnknownMethod", gone ? "It is gone" : m);
    }
    if (r && !db.message_get_no_reply(q)) db.connection_send(u->bus, r, NULL);
    if (r) db.message_unref(r);
}

/* ---- events ----------------------------------------------------------------------- */

/* (siiva{sv}): what changed, two numbers, a value. */
static void emit(BareUia *u, const char *path, const char *face, const char *member, const char *detail, int a, int b, const char *value) {
    char f[64];
    snprintf(f, sizeof f, ACC "Event.%s", face);
    Msg *m = db.message_new_signal(path, f, member);
    if (!m) return;
    Iter it, v;
    db.message_iter_init_append(m, &it);
    put_s(&it, detail);
    put_i(&it, a);
    put_i(&it, b);
    db.message_iter_open_container(&it, 'v', value ? "s" : "i", &v);
    if (value) put_s(&v, value); else put_i(&v, 0);
    db.message_iter_close_container(&it, &v);
    put_empty(&it, "{sv}");
    db.connection_send(u->bus, m, NULL);
    db.message_unref(m);
}

/* A field's text changed: what went away and what came. The lock is held. */
static void text_changed(BareUia *u, const char *path, BareId id, const char *now) {
    if (u->field == id && u->field_text) {
        const char *was = u->field_text;
        size_t w = strlen(was), n = strlen(now), a = 0, b = 0;
        while (a < w && a < n && was[a] == now[a]) a++;
        while (a > 0 && (((unsigned char)was[a] & 0xC0) == 0x80 || ((unsigned char)now[a] & 0xC0) == 0x80)) a--;
        while (b < w - a && b < n - a && was[w - 1 - b] == now[n - 1 - b]) b++;
        while (b > 0 && ((unsigned char)now[n - b] & 0xC0) == 0x80) b--;
        char *gone = slice(was, (int)a, (int)(w - b)), *come = slice(now, (int)a, (int)(n - b));
        int at = chars(now, (int)a);
        if (gone && *gone) emit(u, path, "Object", "TextChanged", "delete", at, chars(gone, -1), gone);
        if (come && *come) emit(u, path, "Object", "TextChanged", "insert", at, chars(come, -1), come);
        free(gone);
        free(come);
    }
    if (u->field == id) { free(u->field_text); u->field_text = strdup(now); }
}

static void send_events(BareUia *u) {
    static BareId focus;
    pthread_mutex_lock(&u->lock);
    for (int i = 0; i < u->event_count; i++) {
        Event *e = &u->events[i];
        const BareA11yTree *t = u->tree;
        char p[80] = PATH "window";
        if (e->kind == EV_WINDOW) {
            emit(u, p, "Window", e->on ? "Activate" : "Deactivate", "", 0, 0, u->title);
            emit(u, p, "Object", "StateChanged", "active", e->on, 0, NULL);
            if (e->on && t && t->focus >= 0) { node_path(t->nodes[t->focus].id, p); emit(u, p, "Object", "StateChanged", "focused", 1, 0, NULL); }
            continue;
        }
        if (e->kind == EV_SAY) { emit(u, p, "Object", "Announcement", "", e->on ? 2 : 1, 0, e->text); free(e->text); e->text = NULL; continue; }
        int k = t ? bare_a11y_find(t, e->id) : -1;
        if (k < 0) continue;
        const BareA11yNode *n = &t->nodes[k];
        node_path(e->id, p);
        switch (e->kind) {
        case BARE_A11Y_FOCUS:
            if (focus && focus != e->id) { char old[80]; node_path(focus, old); emit(u, old, "Object", "StateChanged", "focused", 0, 0, NULL); }
            focus = e->id;
            u->field = n->role == BARE_ROLE_EDIT ? e->id : 0;
            free(u->field_text);
            u->field_text = u->field ? strdup(text_of(t, n)) : NULL;
            emit(u, p, "Object", "StateChanged", "focused", 1, 0, NULL);
            break;
        case BARE_A11Y_SELECTED: case BARE_A11Y_ADDED: case BARE_A11Y_REMOVED:
            emit(u, p, "Object", "StateChanged", "selected", e->kind != BARE_A11Y_REMOVED, 0, NULL);
            if (n->container >= 0) { node_path(t->nodes[n->container].id, p); emit(u, p, "Object", "SelectionChanged", "", 0, 0, NULL); }
            break;
        case BARE_A11Y_NAME: { const char *s = bare_a11y_str(t, n->name); emit(u, p, "Object", "PropertyChange", "accessible-name", 0, 0, s ? s : ""); } break;
        case BARE_A11Y_VALUE:
            if (n->role == BARE_ROLE_EDIT) { if (!n->password) text_changed(u, p, e->id, text_of(t, n)); }
            else emit(u, p, "Object", "PropertyChange", "accessible-description", 0, 0, n->value >= 0 ? bare_a11y_str(t, n->value) : "");
            break;
        case BARE_A11Y_STATUS: emit(u, p, "Object", "PropertyChange", "accessible-description", 0, 0, n->status >= 0 ? bare_a11y_str(t, n->status) : ""); break;
        case BARE_A11Y_CARET:
            if (n->caret >= 0) emit(u, p, "Object", "TextCaretMoved", "", chars(text_of(t, n), n->caret), 0, NULL);
            emit(u, p, "Object", "TextSelectionChanged", "", 0, 0, NULL);
            break;
        case BARE_A11Y_TOGGLE: emit(u, p, "Object", "StateChanged", n->mixed ? "indeterminate" : "checked", n->mixed || n->checked, 0, NULL); break;
        case BARE_A11Y_EXPAND: emit(u, p, "Object", "StateChanged", "expanded", n->expand == BARE_EXPANDED, 0, NULL); break;
        case BARE_A11Y_RANGE:  emit(u, p, "Object", "PropertyChange", "accessible-value", 0, 0, NULL); break;
        default: break;
        }
    }
    u->event_count = 0;
    pthread_mutex_unlock(&u->lock);
}

/* ---- the thread ------------------------------------------------------------------- */

static Msg *call(Conn *c, Msg *q) {
    Err e;
    if (!q) return NULL;
    db.error_init(&e);
    Msg *r = db.connection_send_with_reply_and_block(c, q, 3000, &e);
    db.error_free(&e);
    db.message_unref(q);
    return r;
}

static bool status(BareUia *u, const char *name) {      /* a property of org.a11y.Status */
    Msg *q = db.message_new_method_call("org.a11y.Bus", "/org/a11y/bus", "org.freedesktop.DBus.Properties", "Get");
    uint32_t on = 0;
    Iter it, v;
    if (!q) return false;
    db.message_iter_init_append(q, &it);
    put_s(&it, "org.a11y.Status");
    put_s(&it, name);
    Msg *r = call(u->session, q);
    if (r && db.message_iter_init(r, &it) && db.message_iter_get_arg_type(&it) == 'v') {
        db.message_iter_recurse(&it, &v);
        if (db.message_iter_get_arg_type(&v) == 'b') db.message_iter_get_basic(&v, &on);
    }
    if (r) db.message_unref(r);
    return on != 0;
}

static void leave(BareUia *u) {
    if (u->bus) { db.connection_close(u->bus); db.connection_unref(u->bus); u->bus = NULL; }
    pthread_mutex_lock(&u->lock);
    u->listening = false;
    pthread_mutex_unlock(&u->lock);
}

static void join(BareUia *u) {
    char address[512] = "";
    const char *env = getenv("AT_SPI_BUS_ADDRESS"), *s;
    Iter it, sub;
    if (env && *env) snprintf(address, sizeof address, "%s", env);
    else {
        Msg *r = call(u->session, db.message_new_method_call("org.a11y.Bus", "/org/a11y/bus", "org.a11y.Bus", "GetAddress"));
        if (r && db.message_iter_init(r, &it)) snprintf(address, sizeof address, "%s", get_str(&it));
        if (r) db.message_unref(r);
    }
    Err e;
    db.error_init(&e);
    u->bus = address[0] ? db.connection_open_private(address, &e) : NULL;
    if (u->bus) {
        db.connection_set_exit_on_disconnect(u->bus, 0);
        if (!db.bus_register(u->bus, &e) || (s = db.bus_get_unique_name(u->bus)) == NULL) { db.error_free(&e); leave(u); return; }
        snprintf(u->name, sizeof u->name, "%s", s);
        Msg *q = db.message_new_method_call("org.a11y.atspi.Registry", PATH "root", ACC "Socket", "Embed");
        if (q) {
            db.message_iter_init_append(q, &it);
            put_ref(&it, u->name, PATH "root");
            Msg *r = call(u->bus, q);
            if (r && db.message_iter_init(r, &it) && db.message_iter_get_arg_type(&it) == 'r') {
                db.message_iter_recurse(&it, &sub);
                snprintf(u->desk_name, sizeof u->desk_name, "%s", get_str(&sub));
                snprintf(u->desk_path, sizeof u->desk_path, "%s", get_str(&sub));
            }
            if (r) db.message_unref(r);
        }
        pthread_mutex_lock(&u->lock);
        u->listening = true;
        pthread_mutex_unlock(&u->lock);
        if (u->wake) u->wake(u->wake_user);
    }
    db.error_free(&e);
}

static void *run(void *arg) {
    BareUia *u = arg;
    Err e;
    if (!dbus_load()) return NULL;
    db.error_init(&e);
    u->session = db.bus_get_private(0, &e);
    db.error_free(&e);
    if (!u->session) return NULL;
    db.connection_set_exit_on_disconnect(u->session, 0);
    db.error_init(&e);
    db.bus_add_match(u->session, "type='signal',interface='org.freedesktop.DBus.Properties',member='PropertiesChanged',path='/org/a11y/bus'", &e);
    db.error_free(&e);
    bool look = true;
    for (;;) {
        if (look) {
            bool on = status(u, "IsEnabled") || status(u, "ScreenReaderEnabled");
            if (on && !u->bus) join(u);
            if (!on && u->bus) leave(u);
            look = false;
        }
        Msg *m;
        bool alive = db.connection_read_write(u->session, 0) != 0;
        while ((m = db.connection_pop_message(u->session)) != NULL) {
            const char *name = db.message_get_member(m);
            if (name && !strcmp(name, "PropertiesChanged")) look = true;
            db.message_unref(m);
        }
        if (u->bus) {
            send_events(u);
            bool there = db.connection_read_write(u->bus, 0) != 0;
            while ((m = db.connection_pop_message(u->bus)) != NULL) { answer(u, m); db.message_unref(m); }
            db.connection_flush(u->bus);
            if (!there) { leave(u); look = alive; }        /* the bus stopped: it can start again */
        }
        pthread_mutex_lock(&u->lock);
        bool stop = u->stop;
        pthread_mutex_unlock(&u->lock);
        if (stop || !alive) break;
        if (look) { usleep(200000); continue; }
        struct pollfd f[3] = { { u->kick, POLLIN, 0 }, { -1, POLLIN, 0 }, { -1, POLLIN, 0 } };
        db.connection_get_unix_fd(u->session, &f[1].fd);
        if (u->bus) db.connection_get_unix_fd(u->bus, &f[2].fd);
        poll(f, 3, -1);
        if (f[0].revents) { uint64_t n; ssize_t k = read(u->kick, &n, sizeof n); (void)k; }
    }
    leave(u);
    db.connection_close(u->session);
    db.connection_unref(u->session);
    u->session = NULL;
    return NULL;
}

/* ---- the UI thread ---------------------------------------------------------------- */

BareUia *bare__uia_start(void *window, BareContext *ctx, void (*wake)(void *user), void *user) {
    if (!window || !ctx) return NULL;
    /* Without a session bus, libdbus would start one. */
    const char *bus = getenv("DBUS_SESSION_BUS_ADDRESS"), *dir = getenv("XDG_RUNTIME_DIR"), *off = getenv("NO_AT_BRIDGE");
    char p[512];
    snprintf(p, sizeof p, "%s/bus", dir ? dir : "");
    if ((off && !strcmp(off, "1")) || !((bus && *bus) || (dir && access(p, F_OK) == 0))) return NULL;
    BareUia *u = &the;
    memset(u, 0, sizeof *u);
    u->window = window;
    u->ctx = ctx;
    u->wake = wake;
    u->wake_user = user;
    u->kick = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    if (u->kick < 0) return NULL;
    pthread_mutex_init(&u->lock, NULL);
    if (pthread_create(&u->thread, NULL, run, u)) { close(u->kick); return NULL; }
    return u;
}

void bare__uia_frame_begin(BareUia *u) {
    if (!u) return;
    Pending todo = { 0 };
    pthread_mutex_lock(&u->lock);
    if (u->pending_count > 0) {
        todo = u->pending[0];   /* one a frame: an element sees one click at a time */
        memmove(u->pending, u->pending + 1, (size_t)--u->pending_count * sizeof *u->pending);
    }
    bool more = u->pending_count > 0;
    pthread_mutex_unlock(&u->lock);
    if (!todo.id) return;
    if (todo.action == ACT_SELECT_TEXT) bare_ctx_a11y_select_text(u->ctx, todo.id, todo.anchor, todo.caret);
    else if (todo.action == BARE_A11Y_SET_VALUE) bare_ctx_a11y_set_value(u->ctx, todo.id, todo.value);
    else bare_ctx_a11y_act(u->ctx, todo.id, (BareA11yAction)todo.action, todo.text);
    free(todo.text);
    if (more && u->wake) u->wake(u->wake_user);
}

static void add_event(BareUia *u, int kind, BareId id, const char *text_, bool on) {
    if (u->event_count < MAX_EVENTS) u->events[u->event_count++] = (Event){ kind, id, text_ ? strdup(text_) : NULL, on };
}

void bare__uia_frame_end(BareUia *u) {
    if (!u) return;
    pthread_mutex_lock(&u->lock);
    bool on = u->listening;
    pthread_mutex_unlock(&u->lock);
    if (!on) {
        if (u->tree) {
            pthread_mutex_lock(&u->lock);
            u->tree = NULL;
            pthread_mutex_unlock(&u->lock);
            bare_ctx_a11y_listen(u->ctx, false);
        }
        return;
    }
    /* Built in the buffer that no reader holds; only the swap needs the lock. */
    const BareA11yTree *t = bare_ctx_a11y_update(u->ctx);
    if (!t) { if (u->wake) u->wake(u->wake_user); return; }   /* names are kept from the next frame on */
    const char *title = SDL_GetWindowTitle(u->window);
    bool active = (SDL_GetWindowFlags(u->window) & SDL_WINDOW_INPUT_FOCUS) != 0;
    int x = 0, y = 0;
    SDL_GetWindowPosition(u->window, &x, &y);
    pthread_mutex_lock(&u->lock);
    bool changed = u->tree != t, first = !u->tree;
    u->tree = t;
    u->x = x;
    u->y = y;
    snprintf(u->title, sizeof u->title, "%s", title ? title : "");
    if (first || active != u->active) add_event(u, EV_WINDOW, 0, NULL, active);
    u->active = active;
    for (int i = 0; changed && i < t->event_count; i++)
        if (t->events[i].kind != BARE_A11Y_STRUCTURE) add_event(u, (int)t->events[i].kind, t->events[i].id, NULL, false);
    if (changed && t->announce && t->announce[0]) add_event(u, EV_SAY, 0, t->announce, t->interrupt);
    bool news = u->event_count > 0;
    pthread_mutex_unlock(&u->lock);
    if (news) poke(u);
}

void bare__uia_stop(BareUia *u) {
    if (!u) return;
    pthread_mutex_lock(&u->lock);
    u->stop = true;
    u->tree = NULL;
    pthread_mutex_unlock(&u->lock);
    poke(u);
    pthread_join(u->thread, NULL);
    for (int i = 0; i < u->pending_count; i++) free(u->pending[i].text);
    for (int i = 0; i < u->event_count; i++) free(u->events[i].text);
    free(u->field_text);
    close(u->kick);
    pthread_mutex_destroy(&u->lock);
    memset(u, 0, sizeof *u);
}
#endif
