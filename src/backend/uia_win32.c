/* uia_win32.c: Windows UI Automation over Bare's accessibility tree.
 *
 * The window answers WM_GETOBJECT with a root provider; every node of the
 * newest BareA11yTree is a fragment named by its BareId, made on demand and
 * looked up again on every call, so a provider whose element is gone answers
 * UIA_E_ELEMENTNOTAVAILABLE. Providers are plain C COM objects. UI Automation
 * may call them from its own threads: the current tree is swapped under a
 * lock, and what a screen reader asks for (press, type, focus) is queued and
 * done by the UI thread in the next frame.
 *
 * Each window has its own BareUia: its tree, its queue and its root. Every
 * provider and text range keeps the one it came from (counted), so a client
 * that holds on to one after the window closed gets "gone", not another
 * window's element.
 *
 * A long list or table declares only the items on screen (bare_visible).
 * Its ItemContainer hands out the others as placeholders named by the list
 * and the position; asking one to Realize or ScrollIntoView scrolls there,
 * and from then on the placeholder answers as the item that was declared. */
#ifdef _WIN32
#define COBJMACROS
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <ole2.h>
#include <uiautomation.h>
#include <wctype.h>
#include <limits.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "uia.h"

#ifndef UIA_IsDialogPropertyId
#define UIA_IsDialogPropertyId 30174
#endif
#ifndef UIA_PositionInSetPropertyId
#define UIA_PositionInSetPropertyId 30152
#define UIA_SizeOfSetPropertyId 30153
#define UIA_LevelPropertyId 30154
#endif

#define MAX_PENDING 16

typedef struct Pending { BareId id; BareA11yAction action; char *text; int item; double value; int anchor, caret; } Pending;   /* item: show it */

typedef struct Prov Prov;

struct BareUia {
    volatile LONG        refs;           /* the window's own, one a provider and one a text range */
    HWND                 hwnd;           /* NULL once stopped: the window is gone, for good */
    WNDPROC              old_proc;
    BareContext         *ctx;
    void               (*wake)(void *user);
    void                *wake_user;
    SRWLOCK              lock;           /* guards hwnd, tree, pending and root; the UI thread alone writes them (but pending) */
    const BareA11yTree  *tree;           /* newest; NULL until the first one is built */
    Pending              pending[MAX_PENDING];
    int                  pending_count;
    Prov                *root;           /* NULL once stopped, or root and BareUia would keep each other */
    volatile LONG        listening;      /* a client asked: build trees */
    long                 frames;
};

#define WINDOW_PROP L"BareUia"   /* HWND -> BareUia, with a reference of its own */

/* Counted, not freed by bare__uia_stop: a screen reader's thread may still be calling in while the window
 * closes, and may keep providers long after. Never used again for another window. */
static BareUia *uia_addref(BareUia *u) { InterlockedIncrement(&u->refs); return u; }
static void uia_release(BareUia *u) { if (InterlockedDecrement(&u->refs) == 0) free(u); }

/* ---- providers -------------------------------------------------------------------- */

struct Prov {
    IRawElementProviderSimple       simple;
    IRawElementProviderFragment     frag;
    IRawElementProviderFragmentRoot root;
    IInvokeProvider                 invoke;
    IValueProvider                  value;
    IToggleProvider                 toggle;
    ISelectionItemProvider          selitem;
    ISelectionProvider              sel;
    IExpandCollapseProvider         expand;
    IRangeValueProvider             range;
    IScrollItemProvider             scroll;
    IItemContainerProvider          items;
    IVirtualizedItemProvider        virt;
    IGridProvider                   grid;
    IGridItemProvider               cell;
    ITableProvider                  table;
    ITableItemProvider              tcell;
    ITextProvider                   text;
    volatile LONG                   refs;
    BareUia                        *u;       /* the window it belongs to; never changes */
    BareId                          id;      /* 0: the window */
    int                             item;    /* not 0: the item at this position (from 1) of list `id` */
};

#define PROV(field, ptr) ((Prov *)((char *)(ptr) - offsetof(Prov, field)))

static Prov *prov_new(BareUia *u, BareId id);

static ULONG prov_addref(Prov *p) { return (ULONG)InterlockedIncrement(&p->refs); }
static ULONG prov_release(Prov *p) {
    LONG n = InterlockedDecrement(&p->refs);
    if (n == 0) {
        uia_release(p->u);
        free(p);
    }
    return (ULONG)n;
}

/* The current tree of a window, NULL when there is none yet or the window is gone. Its shared lock is held
 * until done() on the same window, also when this gives NULL. */
static const BareA11yTree *begin(BareUia *u) {
    AcquireSRWLockShared(&u->lock);
    return u->tree;
}
static void done(BareUia *u) { ReleaseSRWLockShared(&u->lock); }

/* The window, NULL once it's gone. */
static HWND window_of(BareUia *u) {
    AcquireSRWLockShared(&u->lock);
    HWND hwnd = u->hwnd;
    ReleaseSRWLockShared(&u->lock);
    return hwnd;
}

/* The window's root with a reference for the caller, NULL once it's gone. */
static Prov *root_of(BareUia *u) {
    AcquireSRWLockShared(&u->lock);
    Prov *root = u->root;
    if (root) prov_addref(root);
    ReleaseSRWLockShared(&u->lock);
    return root;
}

static BareRole item_role(BareRole list) {
    return list == BARE_ROLE_TABLE ? BARE_ROLE_ROW : list == BARE_ROLE_TREE ? BARE_ROLE_TREE_ITEM :
           list == BARE_ROLE_TAB_LIST ? BARE_ROLE_TAB : BARE_ROLE_LIST_ITEM;
}

/* The node a provider stands for, or NULL when it's gone. A placeholder is the declared item at its
 * position when there is one, else `ph`, filled in (id 0, offscreen). */
static const BareA11yNode *lookup(const Prov *p, const BareA11yTree *t, int *index, BareA11yNode *ph) {
    int i = t ? bare_a11y_find(t, p->id) : -1;
    if (index) *index = -1;
    if (i < 0) return NULL;
    if (!p->item) {
        if (index) *index = i;
        return &t->nodes[i];
    }
    for (int k = i + 1; k < t->count; k++)
        if (t->nodes[k].container == i && t->nodes[k].index == p->item) {
            if (index) *index = k;
            return &t->nodes[k];
        }
    if (p->item > t->nodes[i].items) return NULL;
    memset(ph, 0, sizeof *ph);
    ph->parent = ph->container = i;
    ph->first_child = ph->last_child = ph->next = ph->prev = ph->header = -1;
    ph->name = ph->value = ph->help = ph->keys = ph->status = -1;
    ph->caret = ph->anchor = -1;
    ph->role = item_role(t->nodes[i].role);
    ph->offscreen = ph->focusable = true;
    ph->index = p->item;
    ph->count = t->nodes[i].items;
    return ph;
}

/* Queues `q` for the UI thread and takes its text. wake may still be running on this thread when
 * bare__uia_stop returns: waiting for it there could deadlock on the platform's own event lock. */
static void push(BareUia *u, Pending q) {
    AcquireSRWLockExclusive(&u->lock);
    bool alive = u->hwnd != NULL, room = alive && u->pending_count < MAX_PENDING;
    if (room) u->pending[u->pending_count++] = q;
    ReleaseSRWLockExclusive(&u->lock);
    if (!room) free(q.text);
    if (alive && u->wake) u->wake(u->wake_user);
}
static void queue(BareUia *u, BareId id, BareA11yAction action, const char *text) {
    if (id) push(u, (Pending){ .id = id, .action = action, .text = text ? _strdup(text) : NULL });
}
static void queue_show_item(BareUia *u, BareId list, int item) {
    if (list) push(u, (Pending){ .id = list, .item = item });
}

static BSTR bstr_utf8(const char *s) {
    if (!s) return NULL;
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    if (n <= 0) return SysAllocString(L"");
    BSTR b = SysAllocStringLen(NULL, (UINT)(n - 1));
    if (b) MultiByteToWideChar(CP_UTF8, 0, s, -1, b, n);
    return b;
}

static char *utf8_of(LPCWSTR w) {
    if (!w) return NULL;
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
    char *s = n > 0 ? malloc((size_t)n) : NULL;
    if (s) WideCharToMultiByte(CP_UTF8, 0, w, -1, s, n, NULL, NULL);
    return s;
}

/* Logical window pixels to the screen's physical pixels. Between begin() and done(): it reads hwnd. */
static void scale(const BareUia *u, const BareA11yTree *t, double *kx, double *ky, POINT *origin) {
    RECT rc = { 0 };
    if (!u->hwnd) { *kx = *ky = 1; origin->x = origin->y = 0; return; }
    GetClientRect(u->hwnd, &rc);
    origin->x = origin->y = 0;
    ClientToScreen(u->hwnd, origin);
    *kx = t && t->width > 0 ? (double)(rc.right - rc.left) / t->width : 1.0;
    *ky = t && t->height > 0 ? (double)(rc.bottom - rc.top) / t->height : 1.0;
}

static IRawElementProviderSimple *simple_of(Prov *p) { return p ? &p->simple : NULL; }

static IRawElementProviderFragment *frag_for(BareUia *u, BareId id) {
    Prov *p = id ? prov_new(u, id) : root_of(u);
    return p ? &p->frag : NULL;
}

static bool is_item(BareRole r) {
    return r == BARE_ROLE_LIST_ITEM || r == BARE_ROLE_ROW || r == BARE_ROLE_TREE_ITEM;
}

static bool is_list(BareRole r) { return r == BARE_ROLE_LIST || r == BARE_ROLE_TABLE || r == BARE_ROLE_TREE; }

static bool supports(const BareA11yTree *t, const BareA11yNode *n, PATTERNID pattern) {
    BareRole r = n->role;
    bool in_virt = n->container >= 0 && t->nodes[n->container].virt;
    if (!n->id) return pattern == UIA_VirtualizedItemPatternId || pattern == UIA_ScrollItemPatternId;
    if (pattern == UIA_ScrollItemPatternId) return is_item(r) || r == BARE_ROLE_TAB || r == BARE_ROLE_CELL;
    if (pattern == UIA_VirtualizedItemPatternId) return is_item(r) && in_virt;
    if (pattern == UIA_ItemContainerPatternId) return is_list(r);
    if (pattern == UIA_GridPatternId || pattern == UIA_TablePatternId) return r == BARE_ROLE_TABLE;
    if (pattern == UIA_GridItemPatternId || pattern == UIA_TableItemPatternId) return r == BARE_ROLE_CELL;
    /* UIA's ids are variables in C, not constants: no switch. */
    if (pattern == UIA_InvokePatternId)
        return r == BARE_ROLE_BUTTON || r == BARE_ROLE_SPLIT_BUTTON || r == BARE_ROLE_LINK || is_item(r) ||
               r == BARE_ROLE_HEADER_ITEM || (r == BARE_ROLE_MENU_ITEM && n->expand == BARE_EXPAND_NONE);
    if (pattern == UIA_TogglePatternId) return r == BARE_ROLE_CHECKBOX;
    /* An item's value is its details: given as its item status, because a value that can't be set makes
     * Narrator say "read-only" on every row. */
    if (pattern == UIA_ValuePatternId) return r == BARE_ROLE_EDIT || r == BARE_ROLE_COMBO_BOX || (n->value >= 0 && !is_item(r));
    if (pattern == UIA_SelectionItemPatternId) return is_item(r) || r == BARE_ROLE_TAB || r == BARE_ROLE_RADIO;
    if (pattern == UIA_SelectionPatternId)
        return r == BARE_ROLE_LIST || r == BARE_ROLE_TABLE || r == BARE_ROLE_TREE || r == BARE_ROLE_TAB_LIST;
    if (pattern == UIA_ExpandCollapsePatternId) return n->expand != BARE_EXPAND_NONE;
    if (pattern == UIA_RangeValuePatternId) return r == BARE_ROLE_SLIDER || r == BARE_ROLE_PROGRESS;
    if (pattern == UIA_TextPatternId) return r == BARE_ROLE_EDIT;
    return false;
}

/* Where a pattern's interface sits in a Prov, or 0. */
static size_t pattern_at(PATTERNID pattern) {
    if (pattern == UIA_InvokePatternId) return offsetof(Prov, invoke);
    if (pattern == UIA_ValuePatternId) return offsetof(Prov, value);
    if (pattern == UIA_TogglePatternId) return offsetof(Prov, toggle);
    if (pattern == UIA_SelectionItemPatternId) return offsetof(Prov, selitem);
    if (pattern == UIA_SelectionPatternId) return offsetof(Prov, sel);
    if (pattern == UIA_ExpandCollapsePatternId) return offsetof(Prov, expand);
    if (pattern == UIA_RangeValuePatternId) return offsetof(Prov, range);
    if (pattern == UIA_ScrollItemPatternId) return offsetof(Prov, scroll);
    if (pattern == UIA_ItemContainerPatternId) return offsetof(Prov, items);
    if (pattern == UIA_VirtualizedItemPatternId) return offsetof(Prov, virt);
    if (pattern == UIA_GridPatternId) return offsetof(Prov, grid);
    if (pattern == UIA_GridItemPatternId) return offsetof(Prov, cell);
    if (pattern == UIA_TablePatternId) return offsetof(Prov, table);
    if (pattern == UIA_TableItemPatternId) return offsetof(Prov, tcell);
    if (pattern == UIA_TextPatternId) return offsetof(Prov, text);
    return 0;
}

static PATTERNID pattern_of(REFIID riid) {
    if (IsEqualIID(riid, &IID_IInvokeProvider)) return UIA_InvokePatternId;
    if (IsEqualIID(riid, &IID_IValueProvider)) return UIA_ValuePatternId;
    if (IsEqualIID(riid, &IID_IToggleProvider)) return UIA_TogglePatternId;
    if (IsEqualIID(riid, &IID_ISelectionItemProvider)) return UIA_SelectionItemPatternId;
    if (IsEqualIID(riid, &IID_ISelectionProvider)) return UIA_SelectionPatternId;
    if (IsEqualIID(riid, &IID_IExpandCollapseProvider)) return UIA_ExpandCollapsePatternId;
    if (IsEqualIID(riid, &IID_IRangeValueProvider)) return UIA_RangeValuePatternId;
    if (IsEqualIID(riid, &IID_IScrollItemProvider)) return UIA_ScrollItemPatternId;
    if (IsEqualIID(riid, &IID_IItemContainerProvider)) return UIA_ItemContainerPatternId;
    if (IsEqualIID(riid, &IID_IVirtualizedItemProvider)) return UIA_VirtualizedItemPatternId;
    if (IsEqualIID(riid, &IID_IGridProvider)) return UIA_GridPatternId;
    if (IsEqualIID(riid, &IID_IGridItemProvider)) return UIA_GridItemPatternId;
    if (IsEqualIID(riid, &IID_ITableProvider)) return UIA_TablePatternId;
    if (IsEqualIID(riid, &IID_ITableItemProvider)) return UIA_TableItemPatternId;
    if (IsEqualIID(riid, &IID_ITextProvider)) return UIA_TextPatternId;
    return 0;
}

static CONTROLTYPEID control_type(BareRole r) {
    switch (r) {
    case BARE_ROLE_BUTTON:       return UIA_ButtonControlTypeId;
    case BARE_ROLE_SPLIT_BUTTON: return UIA_SplitButtonControlTypeId;
    case BARE_ROLE_LINK:         return UIA_HyperlinkControlTypeId;
    case BARE_ROLE_CHECKBOX:     return UIA_CheckBoxControlTypeId;
    case BARE_ROLE_RADIO:        return UIA_RadioButtonControlTypeId;
    case BARE_ROLE_EDIT:         return UIA_EditControlTypeId;
    case BARE_ROLE_COMBO_BOX:    return UIA_ComboBoxControlTypeId;
    case BARE_ROLE_SLIDER:       return UIA_SliderControlTypeId;
    case BARE_ROLE_PROGRESS:     return UIA_ProgressBarControlTypeId;
    case BARE_ROLE_TEXT:         return UIA_TextControlTypeId;
    case BARE_ROLE_IMAGE:        return UIA_ImageControlTypeId;
    case BARE_ROLE_LIST:         return UIA_ListControlTypeId;
    case BARE_ROLE_LIST_ITEM:    return UIA_ListItemControlTypeId;
    case BARE_ROLE_TABLE:        return UIA_DataGridControlTypeId;
    case BARE_ROLE_ROW:          return UIA_DataItemControlTypeId;
    case BARE_ROLE_HEADER:       return UIA_HeaderControlTypeId;
    case BARE_ROLE_HEADER_ITEM:  return UIA_HeaderItemControlTypeId;
    case BARE_ROLE_TREE:         return UIA_TreeControlTypeId;
    case BARE_ROLE_TREE_ITEM:    return UIA_TreeItemControlTypeId;
    case BARE_ROLE_TAB_LIST:     return UIA_TabControlTypeId;
    case BARE_ROLE_TAB:          return UIA_TabItemControlTypeId;
    case BARE_ROLE_MENU_BAR:     return UIA_MenuBarControlTypeId;
    case BARE_ROLE_MENU:         return UIA_MenuControlTypeId;
    case BARE_ROLE_MENU_ITEM:    return UIA_MenuItemControlTypeId;
    case BARE_ROLE_TOOLBAR:      return UIA_ToolBarControlTypeId;
    case BARE_ROLE_STATUS_BAR:   return UIA_StatusBarControlTypeId;
    case BARE_ROLE_TOOLTIP:      return UIA_ToolTipControlTypeId;
    case BARE_ROLE_DIALOG:       return UIA_WindowControlTypeId;
    case BARE_ROLE_SEPARATOR:    return UIA_SeparatorControlTypeId;
    case BARE_ROLE_PANE:         return UIA_PaneControlTypeId;
    case BARE_ROLE_CELL:         return UIA_TextControlTypeId;   /* as a details view's columns are */
    default:                     return UIA_GroupControlTypeId;
    }
}

/* ---- IUnknown, shared by every interface ------------------------------------------ */

static HRESULT prov_qi(Prov *p, REFIID riid, void **out) {
    *out = NULL;
    if (IsEqualIID(riid, &IID_IUnknown) || IsEqualIID(riid, &IID_IRawElementProviderSimple)) *out = &p->simple;
    else if (IsEqualIID(riid, &IID_IRawElementProviderFragment)) *out = &p->frag;
    else if (IsEqualIID(riid, &IID_IRawElementProviderFragmentRoot) && !p->id) *out = &p->root;
    else if (p->id) {
        PATTERNID pattern = pattern_of(riid);
        if (pattern) {
            const BareA11yTree *t = begin(p->u);
            BareA11yNode ph;
            const BareA11yNode *n = lookup(p, t, NULL, &ph);
            if (n && supports(t, n, pattern)) *out = (char *)p + pattern_at(pattern);
            done(p->u);
        }
    }
    if (!*out) return E_NOINTERFACE;
    prov_addref(p);
    return S_OK;
}

#define UNKNOWN(field, T)                                                                                       \
    static HRESULT STDMETHODCALLTYPE field##_qi(T *This, REFIID riid, void **out) {                            \
        return prov_qi(PROV(field, This), riid, out);                                                           \
    }                                                                                                           \
    static ULONG STDMETHODCALLTYPE field##_addref(T *This) { return prov_addref(PROV(field, This)); }          \
    static ULONG STDMETHODCALLTYPE field##_release(T *This) { return prov_release(PROV(field, This)); }

UNKNOWN(simple, IRawElementProviderSimple)
UNKNOWN(frag, IRawElementProviderFragment)
UNKNOWN(root, IRawElementProviderFragmentRoot)
UNKNOWN(invoke, IInvokeProvider)
UNKNOWN(value, IValueProvider)
UNKNOWN(toggle, IToggleProvider)
UNKNOWN(selitem, ISelectionItemProvider)
UNKNOWN(sel, ISelectionProvider)
UNKNOWN(expand, IExpandCollapseProvider)
UNKNOWN(range, IRangeValueProvider)
UNKNOWN(scroll, IScrollItemProvider)
UNKNOWN(items, IItemContainerProvider)
UNKNOWN(virt, IVirtualizedItemProvider)
UNKNOWN(grid, IGridProvider)
UNKNOWN(cell, IGridItemProvider)
UNKNOWN(table, ITableProvider)
UNKNOWN(tcell, ITableItemProvider)
UNKNOWN(text, ITextProvider)

/* Every pattern call starts the same way: the node, or "it's gone". */
#define NODE(field, This)                                                                                        \
    Prov *p = PROV(field, This);                                                                                \
    const BareA11yTree *t = begin(p->u);                                                                        \
    int index;                                                                                                  \
    BareA11yNode ph_;                                                                                           \
    const BareA11yNode *n = lookup(p, t, &index, &ph_);                                                        \
    (void)index;                                                                                                \
    if (!n) { done(p->u); return UIA_E_ELEMENTNOTAVAILABLE; }                                                   \
    BareId nid = n->id;   /* 0: a placeholder */                                                                \
    (void)nid;

/* ---- IRawElementProviderSimple ------------------------------------------------------ */

static HRESULT STDMETHODCALLTYPE simple_options(IRawElementProviderSimple *This, enum ProviderOptions *ret) {
    (void)This;
    *ret = ProviderOptions_ServerSideProvider;   /* thread-safe: called on whatever thread UIA picks */
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE simple_pattern(IRawElementProviderSimple *This, PATTERNID pattern, IUnknown **ret) {
    Prov *p = PROV(simple, This);
    *ret = NULL;
    if (!p->id) return S_OK;
    const BareA11yTree *t = begin(p->u);
    BareA11yNode ph;
    const BareA11yNode *n = lookup(p, t, NULL, &ph);
    bool yes = n && supports(t, n, pattern);
    done(p->u);
    size_t at = yes ? pattern_at(pattern) : 0;
    if (!at) return S_OK;
    prov_addref(p);
    *ret = (IUnknown *)((char *)p + at);
    return S_OK;
}

static void set_bool(VARIANT *v, bool b) { V_VT(v) = VT_BOOL; V_BOOL(v) = b ? VARIANT_TRUE : VARIANT_FALSE; }
static void set_i4(VARIANT *v, int i) { V_VT(v) = VT_I4; V_I4(v) = i; }
static void set_str(VARIANT *v, const char *s) {
    if (!s) return;
    BSTR b = bstr_utf8(s);
    if (b) { V_VT(v) = VT_BSTR; V_BSTR(v) = b; }
}
/* An item's status: its details (value) and its status, joined. */
static void set_item_status(VARIANT *v, const BareA11yTree *t, const BareA11yNode *n) {
    const char *a = is_item(n->role) && !n->password ? bare_a11y_str(t, n->value) : NULL, *b = bare_a11y_str(t, n->status);
    if (a && !a[0]) a = NULL;
    if (b && !b[0]) b = NULL;
    if (!a || !b) { set_str(v, a ? a : b ? b : ""); return; }
    size_t la = strlen(a), lb = strlen(b);
    char *s = malloc(la + lb + 3);
    if (!s) { set_str(v, a); return; }
    memcpy(s, a, la);
    memcpy(s + la, ", ", 2);
    memcpy(s + la + 2, b, lb + 1);
    set_str(v, s);
    free(s);
}
static void set_wstr(VARIANT *v, const wchar_t *s) {
    BSTR b = SysAllocString(s);
    if (b) { V_VT(v) = VT_BSTR; V_BSTR(v) = b; }
}

static HRESULT STDMETHODCALLTYPE simple_property(IRawElementProviderSimple *This, PROPERTYID id, VARIANT *ret) {
    Prov *p = PROV(simple, This);
    VariantInit(ret);
    if (id == UIA_FrameworkIdPropertyId) { set_wstr(ret, L"Bare"); return S_OK; }
    if (id == UIA_ProviderDescriptionPropertyId) { set_wstr(ret, L"Bare UI Automation"); return S_OK; }
    if (!p->id) return window_of(p->u) ? S_OK : UIA_E_ELEMENTNOTAVAILABLE;   /* the window: the host provider answers */
    const BareA11yTree *t = begin(p->u);
    int index;
    BareA11yNode ph;
    const BareA11yNode *n = lookup(p, t, &index, &ph);
    if (!n) { done(p->u); return UIA_E_ELEMENTNOTAVAILABLE; }
    if (id == UIA_ControlTypePropertyId) set_i4(ret, control_type(n->role));
    else if (id == UIA_NamePropertyId) set_str(ret, bare_a11y_str(t, n->name));
    else if (id == UIA_HelpTextPropertyId) set_str(ret, bare_a11y_str(t, n->help));
    else if (id == UIA_AcceleratorKeyPropertyId) set_str(ret, bare_a11y_str(t, n->keys));
    else if (id == UIA_ItemStatusPropertyId) set_item_status(ret, t, n);
    else if (id == UIA_IsKeyboardFocusablePropertyId) set_bool(ret, n->focusable);
    else if (id == UIA_HasKeyboardFocusPropertyId) set_bool(ret, t->focus == index);
    else if (id == UIA_IsEnabledPropertyId) set_bool(ret, !n->disabled);
    else if (id == UIA_IsOffscreenPropertyId) set_bool(ret, n->offscreen);
    else if (id == UIA_IsPasswordPropertyId) set_bool(ret, n->password);
    else if (id == UIA_IsControlElementPropertyId) set_bool(ret, true);
    else if (id == UIA_IsContentElementPropertyId)
        set_bool(ret, n->role != BARE_ROLE_GROUP && n->role != BARE_ROLE_PANE && n->role != BARE_ROLE_SEPARATOR);
    else if (id == UIA_IsDialogPropertyId) set_bool(ret, n->role == BARE_ROLE_DIALOG);
    else if (id == UIA_AutomationIdPropertyId) {
        char s[48];
        if (n->id) snprintf(s, sizeof s, "bare-%016llx", (unsigned long long)n->id);
        else snprintf(s, sizeof s, "bare-%016llx-%d", (unsigned long long)p->id, p->item);
        set_str(ret, s);
    }
    else if (id == UIA_PositionInSetPropertyId) { if (n->index > 0) set_i4(ret, n->index); }
    else if (id == UIA_SizeOfSetPropertyId) { if (n->count > 0) set_i4(ret, n->count); }
    else if (id == UIA_LevelPropertyId) { if (n->level > 0) set_i4(ret, n->level); }
    done(p->u);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE simple_host(IRawElementProviderSimple *This, IRawElementProviderSimple **ret) {
    Prov *p = PROV(simple, This);
    *ret = NULL;
    if (p->id) return S_OK;
    HWND hwnd = window_of(p->u);
    if (!hwnd) return UIA_E_ELEMENTNOTAVAILABLE;
    return UiaHostProviderFromHwnd(hwnd, ret);
}

static IRawElementProviderSimpleVtbl simple_vtbl = {
    simple_qi, simple_addref, simple_release, simple_options, simple_pattern, simple_property, simple_host
};

/* ---- IRawElementProviderFragment ----------------------------------------------------- */

static HRESULT STDMETHODCALLTYPE frag_navigate(IRawElementProviderFragment *This, enum NavigateDirection dir,
                                               IRawElementProviderFragment **ret) {
    Prov *p = PROV(frag, This);
    *ret = NULL;
    const BareA11yTree *t = begin(p->u);
    BareId to = 0;
    bool found = false;
    if (!p->id) {
        if (!p->u->hwnd) { done(p->u); return UIA_E_ELEMENTNOTAVAILABLE; }
        if (t && t->count > 0) {
            int last = 0;
            while (t->nodes[last].next >= 0) last = t->nodes[last].next;
            if (dir == NavigateDirection_FirstChild) { to = t->nodes[0].id; found = true; }
            if (dir == NavigateDirection_LastChild) { to = t->nodes[last].id; found = true; }
        }
    } else {
        BareA11yNode ph;
        const BareA11yNode *n = lookup(p, t, NULL, &ph);
        if (!n) { done(p->u); return UIA_E_ELEMENTNOTAVAILABLE; }
        int k = -2;
        switch (dir) {
        case NavigateDirection_Parent:          k = n->parent; break;
        case NavigateDirection_NextSibling:     k = n->next; break;
        case NavigateDirection_PreviousSibling: k = n->prev; break;
        case NavigateDirection_FirstChild:      k = n->first_child; break;
        case NavigateDirection_LastChild:       k = n->last_child; break;
        }
        if (k >= 0) { to = t->nodes[k].id; found = true; }
        else if (k == -1 && dir == NavigateDirection_Parent) { to = 0; found = true; }   /* the window */
    }
    done(p->u);
    if (found) *ret = frag_for(p->u, to);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE frag_runtime_id(IRawElementProviderFragment *This, SAFEARRAY **ret) {
    Prov *p = PROV(frag, This);
    *ret = NULL;
    if (!p->id) return S_OK;   /* the host's */
    int ids[4] = { UiaAppendRuntimeId, (int)(uint32_t)p->id, (int)(uint32_t)(p->id >> 32), p->item };
    LONG count = p->item ? 4 : 3;   /* a placeholder: its list and position */
    SAFEARRAY *sa = SafeArrayCreateVector(VT_I4, 0, (ULONG)count);
    if (!sa) return E_OUTOFMEMORY;
    for (LONG i = 0; i < count; i++) SafeArrayPutElement(sa, &i, &ids[i]);
    *ret = sa;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE frag_bounds(IRawElementProviderFragment *This, struct UiaRect *ret) {
    Prov *p = PROV(frag, This);
    memset(ret, 0, sizeof *ret);
    if (!p->id) return S_OK;
    const BareA11yTree *t = begin(p->u);
    BareA11yNode ph;
    const BareA11yNode *n = lookup(p, t, NULL, &ph);
    if (!n) { done(p->u); return UIA_E_ELEMENTNOTAVAILABLE; }
    double kx, ky;
    POINT o;
    scale(p->u, t, &kx, &ky, &o);
    ret->left = o.x + n->rect.x * kx;
    ret->top = o.y + n->rect.y * ky;
    ret->width = n->rect.w * kx;
    ret->height = n->rect.h * ky;
    done(p->u);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE frag_embedded(IRawElementProviderFragment *This, SAFEARRAY **ret) {
    (void)This;
    *ret = NULL;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE frag_set_focus(IRawElementProviderFragment *This) {
    Prov *p = PROV(frag, This);
    if (!p->id) return S_OK;
    const BareA11yTree *t = begin(p->u);
    BareA11yNode ph;
    const BareA11yNode *n = lookup(p, t, NULL, &ph);
    BareId id = n ? n->id : 0;
    done(p->u);
    if (!n) return UIA_E_ELEMENTNOTAVAILABLE;
    if (id) queue(p->u, id, BARE_A11Y_SET_FOCUS, NULL);
    else queue_show_item(p->u, p->id, p->item);   /* declared next frame; focus it then */
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE frag_root(IRawElementProviderFragment *This, IRawElementProviderFragmentRoot **ret) {
    *ret = NULL;
    Prov *root = root_of(PROV(frag, This)->u);
    if (!root) return UIA_E_ELEMENTNOTAVAILABLE;
    *ret = &root->root;
    return S_OK;
}

static IRawElementProviderFragmentVtbl frag_vtbl = {
    frag_qi, frag_addref, frag_release, frag_navigate, frag_runtime_id, frag_bounds, frag_embedded,
    frag_set_focus, frag_root
};

/* ---- IRawElementProviderFragmentRoot (the window) ------------------------------------ */

static HRESULT STDMETHODCALLTYPE root_from_point(IRawElementProviderFragmentRoot *This, double x, double y,
                                                 IRawElementProviderFragment **ret) {
    Prov *p = PROV(root, This);
    *ret = NULL;
    const BareA11yTree *t = begin(p->u);
    bool gone = !p->u->hwnd;
    BareId hit = 0;
    if (t) {
        double kx, ky;
        POINT o;
        scale(p->u, t, &kx, &ky, &o);
        float lx = (float)((x - o.x) / kx), ly = (float)((y - o.y) / ky);
        for (int i = 0; i < t->count; i++) {   /* later in pre-order: deeper, or drawn over */
            const BareA11yNode *n = &t->nodes[i];
            if (!n->offscreen && lx >= n->rect.x && ly >= n->rect.y && lx < n->rect.x + n->rect.w &&
                ly < n->rect.y + n->rect.h)
                hit = n->id;
        }
    }
    done(p->u);
    if (gone) return UIA_E_ELEMENTNOTAVAILABLE;
    if (hit) *ret = frag_for(p->u, hit);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE root_focus(IRawElementProviderFragmentRoot *This, IRawElementProviderFragment **ret) {
    Prov *p = PROV(root, This);
    *ret = NULL;
    const BareA11yTree *t = begin(p->u);
    bool gone = !p->u->hwnd;
    BareId id = t && t->focus >= 0 ? t->nodes[t->focus].id : 0;
    done(p->u);
    if (gone) return UIA_E_ELEMENTNOTAVAILABLE;
    if (id) *ret = frag_for(p->u, id);
    return S_OK;
}

static IRawElementProviderFragmentRootVtbl root_vtbl = {
    root_qi, root_addref, root_release, root_from_point, root_focus
};

/* ---- patterns ---------------------------------------------------------------------- */

static HRESULT STDMETHODCALLTYPE invoke_invoke(IInvokeProvider *This) {
    NODE(invoke, This);
    bool open = is_item(n->role);
    bool off = n->disabled;
    done(p->u);
    if (off) return UIA_E_ELEMENTNOTENABLED;
    queue(p->u, nid, open ? BARE_A11Y_DOUBLE : BARE_A11Y_CLICK, NULL);
    return S_OK;
}
static IInvokeProviderVtbl invoke_vtbl = { invoke_qi, invoke_addref, invoke_release, invoke_invoke };

static bool editable(const BareA11yNode *n) {
    return (n->role == BARE_ROLE_EDIT || n->role == BARE_ROLE_COMBO_BOX) && !n->read_only && !n->disabled;
}

static HRESULT STDMETHODCALLTYPE value_set(IValueProvider *This, LPCWSTR text) {
    NODE(value, This);
    bool ok = editable(n);
    done(p->u);
    if (!ok) return UIA_E_INVALIDOPERATION;
    char *s = utf8_of(text);
    queue(p->u, nid, BARE_A11Y_SET_TEXT, s ? s : "");
    free(s);
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE value_get(IValueProvider *This, BSTR *ret) {
    NODE(value, This);
    *ret = n->password ? SysAllocString(L"") : bstr_utf8(bare_a11y_str(t, n->value) ? bare_a11y_str(t, n->value) : "");
    done(p->u);
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE value_read_only(IValueProvider *This, BOOL *ret) {
    NODE(value, This);
    *ret = !editable(n);
    done(p->u);
    return S_OK;
}
static IValueProviderVtbl value_vtbl = { value_qi, value_addref, value_release, value_set, value_get, value_read_only };

/* ---- the Text pattern (text fields) -------------------------------------------------- */
/* A screen reader reads a field's text through ranges: by character, word and line, and the caret and
 * selection as a range. A range keeps UTF-16 offsets and reads the field's text again on every call, so it
 * follows typing; offsets past the end are clamped. */

#define ACT_SELECT_TEXT ((BareA11yAction)100)   /* push: Pending.anchor .. caret, byte offsets */

typedef struct Range {
    ITextRangeProvider iface;
    volatile LONG      refs;
    BareUia           *u;            /* the window it belongs to; never changes */
    BareId             id;
    int                start, end;   /* UTF-16 offsets, start <= end */
} Range;

static ITextRangeProviderVtbl range_text_vtbl;

/* The field's text as UTF-16 (malloc'd, never NULL on success), and its caret and anchor in UTF-16 (-1:
 * none). False when the field is gone. A password reads as empty. */
static bool field_text(BareUia *u, BareId id, WCHAR **out, int *len, int *caret, int *anchor, bool *read_only) {
    const BareA11yTree *t = begin(u);
    int i = t ? bare_a11y_find(t, id) : -1;
    if (i < 0) { done(u); return false; }
    const BareA11yNode *n = &t->nodes[i];
    const char *s = n->password ? "" : bare_a11y_str(t, n->value);
    if (!s) s = "";
    int bytes = (int)strlen(s);
    int w = bytes ? MultiByteToWideChar(CP_UTF8, 0, s, bytes, NULL, 0) : 0;
    WCHAR *buf = malloc(sizeof(WCHAR) * (size_t)(w + 1));
    if (!buf) { done(u); return false; }
    if (w) MultiByteToWideChar(CP_UTF8, 0, s, bytes, buf, w);
    buf[w] = 0;
    int c = n->caret, a = n->anchor;
    if (caret) *caret = c >= 0 && c <= bytes ? (c ? MultiByteToWideChar(CP_UTF8, 0, s, c, NULL, 0) : 0) : -1;
    if (anchor) *anchor = a >= 0 && a <= bytes ? (a ? MultiByteToWideChar(CP_UTF8, 0, s, a, NULL, 0) : 0) : -1;
    if (read_only) *read_only = !editable(n);
    done(u);
    *out = buf;
    *len = w;
    return true;
}

static Range *range_new(BareUia *u, BareId id, int start, int end) {
    Range *r = calloc(1, sizeof *r);
    if (!r) return NULL;
    r->iface.lpVtbl = &range_text_vtbl;
    r->refs = 1;
    r->u = uia_addref(u);
    r->id = id;
    r->start = start < end ? start : end;
    r->end = start < end ? end : start;
    return r;
}
static Range *range_of(ITextRangeProvider *x) {
    return x && x->lpVtbl == &range_text_vtbl ? (Range *)x : NULL;
}
static void clamp_range(Range *r, int len) {
    if (r->start > len) r->start = len;
    if (r->end > len) r->end = len;
    if (r->start < 0) r->start = 0;
    if (r->end < r->start) r->end = r->start;
}

/* Whether a unit starts at i. Page and Document: only the ends. Format: one format, so the ends too. */
static bool boundary(const WCHAR *s, int len, int i, enum TextUnit unit) {
    if (i <= 0 || i >= len) return true;
    switch (unit) {
    case TextUnit_Character: return !(s[i] >= 0xDC00 && s[i] <= 0xDFFF);   /* not inside a surrogate pair */
    case TextUnit_Word:      return !iswspace(s[i]) && (iswspace(s[i - 1]) || !iswpunct(s[i]) != !iswpunct(s[i - 1]));
    case TextUnit_Line:
    case TextUnit_Paragraph: return s[i - 1] == L'\n';
    default:                 return false;
    }
}
/* Moves pos by count units (to unit starts, and the ends); *moved gets how many it moved. */
static int move_by(const WCHAR *s, int len, int pos, enum TextUnit unit, int count, int *moved) {
    int done_ = 0;
    while (count > 0 && pos < len) { do pos++; while (!boundary(s, len, pos, unit)); count--; done_++; }
    while (count < 0 && pos > 0)   { do pos--; while (!boundary(s, len, pos, unit)); count++; done_--; }
    if (moved) *moved = done_;
    return pos;
}
static int unit_start(const WCHAR *s, int len, int pos, enum TextUnit unit) {
    while (pos > 0 && !boundary(s, len, pos, unit)) pos--;
    return pos;
}
static int unit_end(const WCHAR *s, int len, int pos, enum TextUnit unit) {
    if (pos >= len) return len;
    do pos++; while (!boundary(s, len, pos, unit));
    return pos;
}

static HRESULT STDMETHODCALLTYPE tr_qi(ITextRangeProvider *This, REFIID riid, void **out) {
    if (IsEqualIID(riid, &IID_IUnknown) || IsEqualIID(riid, &IID_ITextRangeProvider)) {
        *out = This;
        InterlockedIncrement(&((Range *)This)->refs);
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG STDMETHODCALLTYPE tr_addref(ITextRangeProvider *This) { return (ULONG)InterlockedIncrement(&((Range *)This)->refs); }
static ULONG STDMETHODCALLTYPE tr_release(ITextRangeProvider *This) {
    LONG n = InterlockedDecrement(&((Range *)This)->refs);
    if (n == 0) {
        uia_release(((Range *)This)->u);
        free(This);
    }
    return (ULONG)n;
}

#define RANGE_TEXT(This)                                                                                        \
    Range *r = (Range *)(This);                                                                                 \
    WCHAR *s;                                                                                                   \
    int len, caret_, anchor_;                                                                                   \
    bool ro_;                                                                                                   \
    if (!field_text(r->u, r->id, &s, &len, &caret_, &anchor_, &ro_)) return UIA_E_ELEMENTNOTAVAILABLE;          \
    (void)caret_; (void)anchor_; (void)ro_;                                                                     \
    clamp_range(r, len);

static HRESULT STDMETHODCALLTYPE tr_clone(ITextRangeProvider *This, ITextRangeProvider **ret) {
    Range *r = (Range *)This, *c = range_new(r->u, r->id, r->start, r->end);
    *ret = c ? &c->iface : NULL;
    return c ? S_OK : E_OUTOFMEMORY;
}
/* Offsets of two ranges compare only in the same field of the same window. */
static bool same_field(const Range *a, const Range *b) { return a->u == b->u && a->id == b->id; }
static HRESULT STDMETHODCALLTYPE tr_compare(ITextRangeProvider *This, ITextRangeProvider *other, BOOL *ret) {
    Range *r = (Range *)This, *o = range_of(other);
    *ret = o && same_field(o, r) && o->start == r->start && o->end == r->end;
    return S_OK;
}
static int endpoint_of(const Range *r, enum TextPatternRangeEndpoint e) { return e == TextPatternRangeEndpoint_Start ? r->start : r->end; }
static HRESULT STDMETHODCALLTYPE tr_compare_endpoints(ITextRangeProvider *This, enum TextPatternRangeEndpoint e,
                                                      ITextRangeProvider *other, enum TextPatternRangeEndpoint oe, int *ret) {
    Range *r = (Range *)This, *o = range_of(other);
    if (!o || !same_field(o, r)) return E_INVALIDARG;
    *ret = endpoint_of(r, e) - endpoint_of(o, oe);
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE tr_expand(ITextRangeProvider *This, enum TextUnit unit) {
    RANGE_TEXT(This);
    int a = unit_start(s, len, r->start, unit);
    if (a == len && len > 0 && unit == TextUnit_Character) a = unit_start(s, len, len - 1, unit);   /* the last one */
    r->start = a;
    r->end = unit_end(s, len, a, unit);
    free(s);
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE tr_find_attribute(ITextRangeProvider *This, TEXTATTRIBUTEID id, VARIANT v, BOOL back,
                                                   ITextRangeProvider **ret) {
    (void)This; (void)id; (void)v; (void)back;
    *ret = NULL;   /* one format: nothing to find */
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE tr_find_text(ITextRangeProvider *This, BSTR text, BOOL back, BOOL ignore_case,
                                              ITextRangeProvider **ret) {
    *ret = NULL;
    RANGE_TEXT(This);
    int n = text ? (int)SysStringLen(text) : 0;
    int found = -1;
    for (int k = 0; n > 0 && k + n <= r->end - r->start; k++) {
        int at = back ? r->end - n - k : r->start + k;
        if (CompareStringOrdinal(s + at, n, text, n, ignore_case) == CSTR_EQUAL) { found = at; break; }
    }
    free(s);
    if (found >= 0) {
        Range *c = range_new(r->u, r->id, found, found + n);
        if (!c) return E_OUTOFMEMORY;
        *ret = &c->iface;
    }
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE tr_get_attribute(ITextRangeProvider *This, TEXTATTRIBUTEID id, VARIANT *ret) {
    RANGE_TEXT(This);
    free(s);
    VariantInit(ret);
    if (id == UIA_IsReadOnlyAttributeId) {
        V_VT(ret) = VT_BOOL;
        V_BOOL(ret) = ro_ ? VARIANT_TRUE : VARIANT_FALSE;
        return S_OK;
    }
    IUnknown *ns = NULL;
    if (SUCCEEDED(UiaGetReservedNotSupportedValue(&ns)) && ns) {
        IUnknown_AddRef(ns);
        V_VT(ret) = VT_UNKNOWN;
        V_UNKNOWN(ret) = ns;
    }
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE tr_bounds(ITextRangeProvider *This, SAFEARRAY **ret) {
    RANGE_TEXT(This);
    bool empty = r->start == r->end;
    free(s);
    *ret = NULL;
    /* No glyph positions here: a range with text is the field's box, a caret is nothing. */
    const BareA11yTree *t = begin(r->u);
    int i = t ? bare_a11y_find(t, r->id) : -1;
    BareRect b = i >= 0 ? t->nodes[i].rect : (BareRect){ 0 };
    double kx, ky;
    POINT o;
    scale(r->u, t, &kx, &ky, &o);
    done(r->u);
    SAFEARRAY *sa = SafeArrayCreateVector(VT_R8, 0, empty || i < 0 ? 0 : 4);
    if (!sa) return E_OUTOFMEMORY;
    if (!empty && i >= 0) {
        double v[4] = { o.x + b.x * kx, o.y + b.y * ky, b.w * kx, b.h * ky };
        for (LONG k = 0; k < 4; k++) SafeArrayPutElement(sa, &k, &v[k]);
    }
    *ret = sa;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE tr_enclosing(ITextRangeProvider *This, IRawElementProviderSimple **ret) {
    Prov *p = prov_new(((Range *)This)->u, ((Range *)This)->id);
    *ret = simple_of(p);
    return p ? S_OK : E_OUTOFMEMORY;
}
static HRESULT STDMETHODCALLTYPE tr_get_text(ITextRangeProvider *This, int max, BSTR *ret) {
    RANGE_TEXT(This);
    int n = r->end - r->start;
    if (max >= 0 && n > max) n = max;
    *ret = SysAllocStringLen(s + r->start, (UINT)n);
    free(s);
    return *ret ? S_OK : E_OUTOFMEMORY;
}
static HRESULT STDMETHODCALLTYPE tr_move(ITextRangeProvider *This, enum TextUnit unit, int count, int *ret) {
    RANGE_TEXT(This);
    bool degenerate = r->start == r->end;
    int pos = r->start;
    if (count < 0 && !boundary(s, len, pos, unit)) { pos = unit_start(s, len, pos, unit); count++; }
    int moved = 0;
    pos = move_by(s, len, pos, unit, count, &moved);
    /* a whole unit can't start at the end: the last step forward is no move */
    if (!degenerate && pos == len && len > 0 && moved > 0) { moved--; pos = unit_start(s, len, len - 1, unit); }
    r->start = pos;
    r->end = degenerate ? pos : unit_end(s, len, pos, unit);
    free(s);
    *ret = moved;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE tr_move_endpoint(ITextRangeProvider *This, enum TextPatternRangeEndpoint e,
                                                  enum TextUnit unit, int count, int *ret) {
    RANGE_TEXT(This);
    int pos = move_by(s, len, endpoint_of(r, e), unit, count, ret);
    free(s);
    if (e == TextPatternRangeEndpoint_Start) { r->start = pos; if (r->end < pos) r->end = pos; }
    else { r->end = pos; if (r->start > pos) r->start = pos; }
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE tr_move_endpoint_range(ITextRangeProvider *This, enum TextPatternRangeEndpoint e,
                                                        ITextRangeProvider *other, enum TextPatternRangeEndpoint oe) {
    Range *r = (Range *)This, *o = range_of(other);
    if (!o || !same_field(o, r)) return E_INVALIDARG;
    int pos = endpoint_of(o, oe);
    if (e == TextPatternRangeEndpoint_Start) { r->start = pos; if (r->end < pos) r->end = pos; }
    else { r->end = pos; if (r->start > pos) r->start = pos; }
    return S_OK;
}
/* UTF-16 offset to a byte offset in the field's UTF-8 text. */
static int bytes_at(const WCHAR *s, int len, int at) {
    if (at > len) at = len;
    return at > 0 ? WideCharToMultiByte(CP_UTF8, 0, s, at, NULL, 0, NULL, NULL) : 0;
}
static HRESULT STDMETHODCALLTYPE tr_select(ITextRangeProvider *This) {
    RANGE_TEXT(This);
    int a = bytes_at(s, len, r->start), c = bytes_at(s, len, r->end);
    free(s);
    if (ro_) return UIA_E_INVALIDOPERATION;
    push(r->u, (Pending){ .id = r->id, .action = ACT_SELECT_TEXT, .anchor = a, .caret = c });
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE tr_add_selection(ITextRangeProvider *This) { (void)This; return UIA_E_INVALIDOPERATION; }
static HRESULT STDMETHODCALLTYPE tr_remove_selection(ITextRangeProvider *This) { (void)This; return UIA_E_INVALIDOPERATION; }
static HRESULT STDMETHODCALLTYPE tr_scroll(ITextRangeProvider *This, BOOL top) {
    (void)top;
    queue(((Range *)This)->u, ((Range *)This)->id, BARE_A11Y_SHOW, NULL);
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE tr_children(ITextRangeProvider *This, SAFEARRAY **ret) {
    (void)This;
    *ret = SafeArrayCreateVector(VT_UNKNOWN, 0, 0);
    return *ret ? S_OK : E_OUTOFMEMORY;
}
static ITextRangeProviderVtbl range_text_vtbl = {
    tr_qi, tr_addref, tr_release, tr_clone, tr_compare, tr_compare_endpoints, tr_expand, tr_find_attribute,
    tr_find_text, tr_get_attribute, tr_bounds, tr_enclosing, tr_get_text, tr_move, tr_move_endpoint,
    tr_move_endpoint_range, tr_select, tr_add_selection, tr_remove_selection, tr_scroll, tr_children
};

static HRESULT one_range(BareUia *u, BareId id, int start, int end, SAFEARRAY **ret) {
    Range *r = range_new(u, id, start, end);
    SAFEARRAY *sa = SafeArrayCreateVector(VT_UNKNOWN, 0, r ? 1 : 0);
    if (!sa) { if (r) tr_release(&r->iface); return E_OUTOFMEMORY; }
    if (r) {
        LONG k = 0;
        SafeArrayPutElement(sa, &k, (IUnknown *)&r->iface);   /* adds its own reference */
        tr_release(&r->iface);
    }
    *ret = sa;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE text_selection(ITextProvider *This, SAFEARRAY **ret) {
    BareUia *u = PROV(text, This)->u;
    BareId id = PROV(text, This)->id;
    WCHAR *s;
    int len, caret, anchor;
    if (!field_text(u, id, &s, &len, &caret, &anchor, NULL)) return UIA_E_ELEMENTNOTAVAILABLE;
    free(s);
    if (caret < 0) { *ret = SafeArrayCreateVector(VT_UNKNOWN, 0, 0); return *ret ? S_OK : E_OUTOFMEMORY; }
    return one_range(u, id, anchor < 0 ? caret : anchor, caret, ret);
}
static HRESULT STDMETHODCALLTYPE text_visible(ITextProvider *This, SAFEARRAY **ret) {
    BareUia *u = PROV(text, This)->u;
    BareId id = PROV(text, This)->id;
    WCHAR *s;
    int len;
    if (!field_text(u, id, &s, &len, NULL, NULL, NULL)) return UIA_E_ELEMENTNOTAVAILABLE;
    free(s);
    return one_range(u, id, 0, len, ret);
}
static HRESULT STDMETHODCALLTYPE text_from_child(ITextProvider *This, IRawElementProviderSimple *child, ITextRangeProvider **ret) {
    (void)This; (void)child;
    *ret = NULL;
    return E_INVALIDARG;   /* a field has no child elements */
}
static HRESULT STDMETHODCALLTYPE text_from_point(ITextProvider *This, struct UiaPoint pt, ITextRangeProvider **ret) {
    BareUia *u = PROV(text, This)->u;
    BareId id = PROV(text, This)->id;
    WCHAR *s;
    int len;
    if (!field_text(u, id, &s, &len, NULL, NULL, NULL)) return UIA_E_ELEMENTNOTAVAILABLE;
    free(s);
    /* No glyph positions: the left half of the field is its start, the right half its end. */
    const BareA11yTree *t = begin(u);
    int i = t ? bare_a11y_find(t, id) : -1;
    double kx, ky;
    POINT o;
    scale(u, t, &kx, &ky, &o);
    double mid = i >= 0 ? o.x + (t->nodes[i].rect.x + t->nodes[i].rect.w / 2) * kx : 0;
    done(u);
    int at = pt.x < mid ? 0 : len;
    Range *r = range_new(u, id, at, at);
    *ret = r ? &r->iface : NULL;
    return r ? S_OK : E_OUTOFMEMORY;
}
static HRESULT STDMETHODCALLTYPE text_document(ITextProvider *This, ITextRangeProvider **ret) {
    BareUia *u = PROV(text, This)->u;
    BareId id = PROV(text, This)->id;
    WCHAR *s;
    int len;
    if (!field_text(u, id, &s, &len, NULL, NULL, NULL)) return UIA_E_ELEMENTNOTAVAILABLE;
    free(s);
    Range *r = range_new(u, id, 0, len);
    *ret = r ? &r->iface : NULL;
    return r ? S_OK : E_OUTOFMEMORY;
}
static HRESULT STDMETHODCALLTYPE text_supported(ITextProvider *This, enum SupportedTextSelection *ret) {
    (void)This;
    *ret = SupportedTextSelection_Single;
    return S_OK;
}
static ITextProviderVtbl text_vtbl = {
    text_qi, text_addref, text_release, text_selection, text_visible, text_from_child, text_from_point,
    text_document, text_supported
};


static HRESULT STDMETHODCALLTYPE toggle_toggle(IToggleProvider *This) {
    NODE(toggle, This);
    bool off = n->disabled;
    done(p->u);
    if (off) return UIA_E_ELEMENTNOTENABLED;
    queue(p->u, nid, BARE_A11Y_CLICK, NULL);
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE toggle_state(IToggleProvider *This, enum ToggleState *ret) {
    NODE(toggle, This);
    *ret = n->mixed ? ToggleState_Indeterminate : n->checked ? ToggleState_On : ToggleState_Off;
    done(p->u);
    return S_OK;
}
static IToggleProviderVtbl toggle_vtbl = { toggle_qi, toggle_addref, toggle_release, toggle_toggle, toggle_state };

static bool item_selected(const BareA11yNode *n) { return n->role == BARE_ROLE_RADIO ? n->checked : n->selected; }

static HRESULT STDMETHODCALLTYPE selitem_select(ISelectionItemProvider *This) {
    NODE(selitem, This);
    bool off = n->disabled;
    done(p->u);
    if (off) return UIA_E_ELEMENTNOTENABLED;
    queue(p->u, nid, BARE_A11Y_CLICK, NULL);
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE selitem_add(ISelectionItemProvider *This) {
    NODE(selitem, This);
    bool already = item_selected(n);
    done(p->u);
    if (!already) queue(p->u, nid, BARE_A11Y_CLICK, NULL);
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE selitem_remove(ISelectionItemProvider *This) {
    NODE(selitem, This);
    bool selected = item_selected(n);
    done(p->u);
    if (selected) return UIA_E_INVALIDOPERATION;   /* a click would select it again; the app's keys do this */
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE selitem_is(ISelectionItemProvider *This, BOOL *ret) {
    NODE(selitem, This);
    *ret = item_selected(n);
    done(p->u);
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE selitem_container(ISelectionItemProvider *This, IRawElementProviderSimple **ret) {
    *ret = NULL;
    NODE(selitem, This);
    BareId c = n->container >= 0 ? t->nodes[n->container].id : 0;
    done(p->u);
    if (c) *ret = simple_of(prov_new(p->u, c));
    return S_OK;
}
static ISelectionItemProviderVtbl selitem_vtbl = {
    selitem_qi, selitem_addref, selitem_release, selitem_select, selitem_add, selitem_remove, selitem_is,
    selitem_container
};

static HRESULT STDMETHODCALLTYPE sel_get(ISelectionProvider *This, SAFEARRAY **ret) {
    *ret = NULL;
    NODE(sel, This);
    BareId *ids = NULL;
    int count = 0;
    for (int i = index + 1; i < t->count; i++) {
        const BareA11yNode *c = &t->nodes[i];
        if (c->container != index || !item_selected(c)) continue;
        BareId *m = realloc(ids, (size_t)(count + 1) * sizeof *ids);
        if (!m) break;
        ids = m;
        ids[count++] = c->id;
    }
    done(p->u);
    SAFEARRAY *sa = SafeArrayCreateVector(VT_UNKNOWN, 0, (ULONG)count);
    if (!sa) { free(ids); return E_OUTOFMEMORY; }
    for (LONG i = 0; i < count; i++) {
        Prov *c = prov_new(p->u, ids[i]);
        if (!c) continue;
        SafeArrayPutElement(sa, &i, (IUnknown *)&c->simple);
        prov_release(c);
    }
    free(ids);
    *ret = sa;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE sel_multiple(ISelectionProvider *This, BOOL *ret) {
    NODE(sel, This);
    *ret = n->multiple;
    done(p->u);
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE sel_required(ISelectionProvider *This, BOOL *ret) {
    NODE(sel, This);
    *ret = n->role == BARE_ROLE_TAB_LIST;   /* one tab is always the selected one */
    done(p->u);
    return S_OK;
}
static ISelectionProviderVtbl sel_vtbl = { sel_qi, sel_addref, sel_release, sel_get, sel_multiple, sel_required };

static HRESULT expand_to(IExpandCollapseProvider *This, BareExpand want) {
    NODE(expand, This);
    bool change = n->expand != want, off = n->disabled;
    done(p->u);
    if (off) return UIA_E_ELEMENTNOTENABLED;
    if (change) queue(p->u, nid, BARE_A11Y_CLICK, NULL);
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE expand_expand(IExpandCollapseProvider *This) { return expand_to(This, BARE_EXPANDED); }
static HRESULT STDMETHODCALLTYPE expand_collapse(IExpandCollapseProvider *This) { return expand_to(This, BARE_COLLAPSED); }
static HRESULT STDMETHODCALLTYPE expand_state(IExpandCollapseProvider *This, enum ExpandCollapseState *ret) {
    NODE(expand, This);
    *ret = n->expand == BARE_EXPANDED ? ExpandCollapseState_Expanded : ExpandCollapseState_Collapsed;
    done(p->u);
    return S_OK;
}
static IExpandCollapseProviderVtbl expand_vtbl = {
    expand_qi, expand_addref, expand_release, expand_expand, expand_collapse, expand_state
};

/* A slider that is not read-only and not disabled takes a value (Narrator, Accessibility Insights). */
static bool settable(const BareA11yNode *n) { return n->role == BARE_ROLE_SLIDER && !n->read_only && !n->disabled; }

static HRESULT STDMETHODCALLTYPE range_set(IRangeValueProvider *This, double v) {
    NODE(range, This);
    HRESULT hr = S_OK;
    if (n->disabled) hr = UIA_E_ELEMENTNOTENABLED;
    else if (!settable(n) || !nid) hr = UIA_E_INVALIDOPERATION;
    else if (v != v || v < (n->min < n->max ? n->min : n->max) || v > (n->min < n->max ? n->max : n->min))
        hr = E_INVALIDARG;
    done(p->u);
    if (hr != S_OK) return hr;
    /* Only the queue here: the core takes it on the main thread in bare__uia_frame_begin. */
    push(p->u, (Pending){ .id = nid, .action = BARE_A11Y_SET_VALUE, .value = v });
    return S_OK;
}
#define RANGE_GET(name, expr)                                                                                    \
    static HRESULT STDMETHODCALLTYPE name(IRangeValueProvider *This, double *ret) {                            \
        NODE(range, This);                                                                                      \
        *ret = (expr);                                                                                          \
        done(p->u);                                                                                             \
        return S_OK;                                                                                            \
    }
RANGE_GET(range_value, n->now)
RANGE_GET(range_max, n->max)
RANGE_GET(range_min, n->min)
RANGE_GET(range_large, (n->max - n->min) / 10.0)
RANGE_GET(range_small, (n->max - n->min) / 100.0)
static HRESULT STDMETHODCALLTYPE range_read_only(IRangeValueProvider *This, BOOL *ret) {
    NODE(range, This);
    *ret = settable(n) ? FALSE : TRUE;
    done(p->u);
    return S_OK;
}
static IRangeValueProviderVtbl range_vtbl = {
    range_qi, range_addref, range_release, range_set, range_value, range_read_only, range_max, range_min,
    range_large, range_small
};

/* ---- scrolling, and the items of a long list ------------------------------------------- */

static HRESULT STDMETHODCALLTYPE scroll_into_view(IScrollItemProvider *This) {
    NODE(scroll, This);
    done(p->u);
    if (nid) queue(p->u, nid, BARE_A11Y_SHOW, NULL);
    else queue_show_item(p->u, p->id, p->item);
    return S_OK;
}
static IScrollItemProviderVtbl scroll_vtbl = { scroll_qi, scroll_addref, scroll_release, scroll_into_view };

static HRESULT STDMETHODCALLTYPE virt_realize(IVirtualizedItemProvider *This) {
    NODE(virt, This);
    done(p->u);
    if (!nid) queue_show_item(p->u, p->id, p->item);
    return S_OK;
}
static IVirtualizedItemProviderVtbl virt_vtbl = { virt_qi, virt_addref, virt_release, virt_realize };

static void automation_id(const BareA11yNode *n, char *out, size_t cap) {
    snprintf(out, cap, "bare-%016llx", (unsigned long long)n->id);
}

/* The next item after `start` (all of them, or by name, automation id or selection). Items are in
 * position order when they have one; one not declared comes back as a placeholder. */
static HRESULT STDMETHODCALLTYPE items_find(IItemContainerProvider *This, IRawElementProviderSimple *start,
                                            PROPERTYID prop, VARIANT value, IRawElementProviderSimple **ret) {
    *ret = NULL;
    bool any = prop == 0;
    bool by_name = prop == UIA_NamePropertyId && V_VT(&value) == VT_BSTR;
    bool by_aid = prop == UIA_AutomationIdPropertyId && V_VT(&value) == VT_BSTR;
    bool by_sel = prop == UIA_SelectionItemIsSelectedPropertyId && V_VT(&value) == VT_BOOL;
    if (!any && !by_name && !by_aid && !by_sel) return E_INVALIDARG;
    if (start && start->lpVtbl != &simple_vtbl) return E_INVALIDARG;
    NODE(items, This);
    char *want = by_name || by_aid ? utf8_of(V_BSTR(&value)) : NULL;
    if ((by_name || by_aid) && !want) { done(p->u); return E_OUTOFMEMORY; }
    int after = 0, after_at = index;   /* by position; and, for items without one, by place in the tree */
    if (start) {
        Prov *sp = PROV(simple, start);
        if (sp->u != p->u) { done(p->u); free(want); return E_INVALIDARG; }   /* another window's: ids can be equal */
        BareA11yNode sph;
        int sk;
        const BareA11yNode *sn = lookup(sp, t, &sk, &sph);
        if (!sn) { done(p->u); free(want); return UIA_E_ELEMENTNOTAVAILABLE; }
        after = sn->index;
        if (sk >= 0) after_at = sk;
    }
    bool by_pos = n->items > 0;
    BareId hit = 0;
    int best = INT_MAX;
    for (int k = index + 1; k < t->count; k++) {
        const BareA11yNode *c = &t->nodes[k];
        if (c->container != index || (!is_item(c->role) && c->role != BARE_ROLE_TAB)) continue;
        if (by_pos ? c->index <= after || c->index >= best : k <= after_at) continue;
        bool ok = any;
        if (by_sel) ok = item_selected(c) == (V_BOOL(&value) != VARIANT_FALSE);
        if (by_name) ok = !strcmp(bare_a11y_str(t, c->name) ? bare_a11y_str(t, c->name) : "", want);
        if (by_aid) {
            char aid[32];
            automation_id(c, aid, sizeof aid);
            ok = !strcmp(aid, want);
        }
        if (!ok) continue;
        hit = c->id;
        if (!by_pos) break;
        best = c->index;
    }
    bool placeholder = any && by_pos && n->virt && after < n->items && best != after + 1;
    BareId list = n->id;
    done(p->u);
    free(want);
    if (placeholder) {
        Prov *q = prov_new(p->u, list);
        if (q) { q->item = after + 1; *ret = &q->simple; }
    } else if (hit) {
        *ret = simple_of(prov_new(p->u, hit));
    }
    return S_OK;
}
static IItemContainerProviderVtbl items_vtbl = { items_qi, items_addref, items_release, items_find };

/* ---- tables -------------------------------------------------------------------------------- */

static int columns_of(const BareA11yTree *t, int ti) {
    const BareA11yNode *tn = &t->nodes[ti];
    int n = 0;
    if (tn->header >= 0)
        for (int c = t->nodes[tn->header].first_child; c >= 0; c = t->nodes[c].next)
            if (t->nodes[c].role == BARE_ROLE_HEADER_ITEM) n++;
    for (int k = ti + 1; k < t->count; k++)
        if (t->nodes[k].role == BARE_ROLE_CELL && t->nodes[k].container == ti && t->nodes[k].column >= n)
            n = t->nodes[k].column + 1;
    return n;
}

static int rows_of(const BareA11yTree *t, int ti) {
    if (t->nodes[ti].items > 0) return t->nodes[ti].items;
    int n = 0;
    for (int k = ti + 1; k < t->count; k++)
        if (t->nodes[k].container == ti && t->nodes[k].role == BARE_ROLE_ROW) n++;
    return n;
}

static int row_of(const BareA11yTree *t, const BareA11yNode *cell) {
    int r = cell->parent;
    while (r >= 0 && t->nodes[r].role != BARE_ROLE_ROW) r = t->nodes[r].parent;
    return r;
}

static SAFEARRAY *array_of(BareUia *u, const BareId *ids, int count) {
    SAFEARRAY *sa = SafeArrayCreateVector(VT_UNKNOWN, 0, (ULONG)count);
    if (!sa) return NULL;
    for (LONG i = 0; i < count; i++) {
        Prov *c = prov_new(u, ids[i]);
        if (!c) continue;
        SafeArrayPutElement(sa, &i, (IUnknown *)&c->simple);
        prov_release(c);
    }
    return sa;
}

/* The header items of table ti, in column order: `only` one column, or all (-1). */
static int header_items(const BareA11yTree *t, int ti, int only, BareId *ids, int cap) {
    int n = 0, h = ti >= 0 ? t->nodes[ti].header : -1;
    if (h < 0) return 0;
    for (int c = t->nodes[h].first_child; c >= 0 && n < cap; c = t->nodes[c].next)
        if (t->nodes[c].role == BARE_ROLE_HEADER_ITEM && (only < 0 || t->nodes[c].column == only))
            ids[n++] = t->nodes[c].id;
    return n;
}

static HRESULT STDMETHODCALLTYPE grid_item(IGridProvider *This, int row, int column, IRawElementProviderSimple **ret) {
    *ret = NULL;
    NODE(grid, This);
    if (row < 0 || column < 0 || row >= rows_of(t, index) || column >= columns_of(t, index)) {
        done(p->u);
        return E_INVALIDARG;
    }
    BareId hit = 0;
    for (int k = index + 1; k < t->count && !hit; k++) {
        const BareA11yNode *c = &t->nodes[k];
        if (c->role != BARE_ROLE_CELL || c->container != index || c->column != column) continue;
        int r = row_of(t, c);
        if (r >= 0 && t->nodes[r].index == row + 1) hit = c->id;
    }
    done(p->u);
    if (hit) *ret = simple_of(prov_new(p->u, hit));   /* a row not declared has no cells to give */
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE grid_rows(IGridProvider *This, int *ret) {
    NODE(grid, This);
    *ret = rows_of(t, index);
    done(p->u);
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE grid_columns(IGridProvider *This, int *ret) {
    NODE(grid, This);
    *ret = columns_of(t, index);
    done(p->u);
    return S_OK;
}
static IGridProviderVtbl grid_vtbl = { grid_qi, grid_addref, grid_release, grid_item, grid_rows, grid_columns };

static HRESULT STDMETHODCALLTYPE cell_row(IGridItemProvider *This, int *ret) {
    NODE(cell, This);
    int r = row_of(t, n);
    *ret = r >= 0 && t->nodes[r].index > 0 ? t->nodes[r].index - 1 : 0;
    done(p->u);
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE cell_column(IGridItemProvider *This, int *ret) {
    NODE(cell, This);
    *ret = n->column;
    done(p->u);
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE cell_span(IGridItemProvider *This, int *ret) {
    (void)This;
    *ret = 1;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE cell_grid(IGridItemProvider *This, IRawElementProviderSimple **ret) {
    *ret = NULL;
    NODE(cell, This);
    BareId c = n->container >= 0 ? t->nodes[n->container].id : 0;
    done(p->u);
    if (c) *ret = simple_of(prov_new(p->u, c));
    return S_OK;
}
static IGridItemProviderVtbl cell_vtbl = {
    cell_qi, cell_addref, cell_release, cell_row, cell_column, cell_span, cell_span, cell_grid
};

#define MAX_COLUMNS 64

static HRESULT STDMETHODCALLTYPE table_row_headers(ITableProvider *This, SAFEARRAY **ret) {
    *ret = array_of(PROV(table, This)->u, NULL, 0);
    return *ret ? S_OK : E_OUTOFMEMORY;
}
static HRESULT STDMETHODCALLTYPE table_column_headers(ITableProvider *This, SAFEARRAY **ret) {
    *ret = NULL;
    NODE(table, This);
    BareId ids[MAX_COLUMNS];
    int count = header_items(t, index, -1, ids, MAX_COLUMNS);
    done(p->u);
    *ret = array_of(p->u, ids, count);
    return *ret ? S_OK : E_OUTOFMEMORY;
}
static HRESULT STDMETHODCALLTYPE table_major(ITableProvider *This, enum RowOrColumnMajor *ret) {
    (void)This;
    *ret = RowOrColumnMajor_RowMajor;
    return S_OK;
}
static ITableProviderVtbl table_vtbl = {
    table_qi, table_addref, table_release, table_row_headers, table_column_headers, table_major
};

static HRESULT STDMETHODCALLTYPE tcell_row_headers(ITableItemProvider *This, SAFEARRAY **ret) {
    *ret = array_of(PROV(tcell, This)->u, NULL, 0);
    return *ret ? S_OK : E_OUTOFMEMORY;
}
static HRESULT STDMETHODCALLTYPE tcell_column_headers(ITableItemProvider *This, SAFEARRAY **ret) {
    *ret = NULL;
    NODE(tcell, This);
    BareId ids[1];
    int count = header_items(t, n->container, n->column, ids, 1);
    done(p->u);
    *ret = array_of(p->u, ids, count);
    return *ret ? S_OK : E_OUTOFMEMORY;
}
static ITableItemProviderVtbl tcell_vtbl = {
    tcell_qi, tcell_addref, tcell_release, tcell_row_headers, tcell_column_headers
};

static Prov *prov_new(BareUia *u, BareId id) {
    Prov *p = calloc(1, sizeof *p);
    if (!p) return NULL;
    p->simple.lpVtbl = &simple_vtbl;
    p->frag.lpVtbl = &frag_vtbl;
    p->root.lpVtbl = &root_vtbl;
    p->invoke.lpVtbl = &invoke_vtbl;
    p->value.lpVtbl = &value_vtbl;
    p->toggle.lpVtbl = &toggle_vtbl;
    p->selitem.lpVtbl = &selitem_vtbl;
    p->sel.lpVtbl = &sel_vtbl;
    p->expand.lpVtbl = &expand_vtbl;
    p->range.lpVtbl = &range_vtbl;
    p->scroll.lpVtbl = &scroll_vtbl;
    p->items.lpVtbl = &items_vtbl;
    p->virt.lpVtbl = &virt_vtbl;
    p->grid.lpVtbl = &grid_vtbl;
    p->cell.lpVtbl = &cell_vtbl;
    p->table.lpVtbl = &table_vtbl;
    p->tcell.lpVtbl = &tcell_vtbl;
    p->text.lpVtbl = &text_vtbl;
    p->refs = 1;
    p->u = uia_addref(u);
    p->id = id;
    return p;
}

/* ---- the window ------------------------------------------------------------------------- */

/* All of this section runs on the UI thread, which alone writes hwnd and root: it reads them without the lock. */

static LRESULT CALLBACK window_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    BareUia *u = (BareUia *)GetPropW(hwnd, WINDOW_PROP);
    WNDPROC old = u ? u->old_proc : NULL;
    if (u && u->root && msg == WM_GETOBJECT && (LONG)lp == (LONG)UiaRootObjectId) {
        if (!InterlockedExchange(&u->listening, 1) && u->wake) u->wake(u->wake_user);
        return UiaReturnRawElementProvider(hwnd, wp, lp, &u->root->simple);
    }
    if (u && msg == WM_DESTROY) UiaReturnRawElementProvider(hwnd, 0, 0, NULL);
    if (u && msg == WM_NCDESTROY) {   /* the last message: closed before bare__uia_stop, or still hooked after it */
        RemovePropW(hwnd, WINDOW_PROP);
        uia_release(u);
    }
    return old ? CallWindowProcW(old, hwnd, msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
}

BareUia *bare__uia_start(void *window, BareContext *ctx, void (*wake)(void *user), void *user) {
    HWND hwnd = (HWND)window;
    if (!hwnd || !ctx || GetPropW(hwnd, WINDOW_PROP)) return NULL;
    BareUia *u = calloc(1, sizeof *u);
    if (!u) return NULL;
    u->refs = 1;   /* the caller's, until bare__uia_stop */
    u->hwnd = hwnd;
    u->ctx = ctx;
    u->wake = wake;
    u->wake_user = user;
    InitializeSRWLock(&u->lock);
    u->root = prov_new(u, 0);
    if (!u->root || !SetPropW(hwnd, WINDOW_PROP, (HANDLE)uia_addref(u))) {
        if (u->root) { prov_release(u->root); uia_release(u); }   /* the property's reference */
        uia_release(u);
        return NULL;
    }
    u->old_proc = (WNDPROC)SetWindowLongPtrW(hwnd, GWLP_WNDPROC, (LONG_PTR)window_proc);
    return u;
}

void bare__uia_frame_begin(BareUia *u) {
    if (!u) return;
    Pending todo = { 0 };
    bool more = false;
    AcquireSRWLockExclusive(&u->lock);
    if (u->pending_count > 0) {
        todo = u->pending[0];   /* one a frame: an element sees one click at a time */
        memmove(u->pending, u->pending + 1, (size_t)(u->pending_count - 1) * sizeof *u->pending);
        u->pending_count--;
        more = u->pending_count > 0;
    }
    ReleaseSRWLockExclusive(&u->lock);
    if (todo.id && todo.item) {
        bare_ctx_a11y_show_item(u->ctx, todo.id, todo.item);
    } else if (todo.id && todo.action == ACT_SELECT_TEXT) {
        bare_ctx_a11y_select_text(u->ctx, todo.id, todo.anchor, todo.caret);
    } else if (todo.id && todo.action == BARE_A11Y_SET_VALUE) {
        bare_ctx_a11y_set_value(u->ctx, todo.id, todo.value);
    } else if (todo.id) {
        bare_ctx_a11y_act(u->ctx, todo.id, todo.action, todo.text);
        free(todo.text);
    }
    if (more && u->wake) u->wake(u->wake_user);
}

typedef HRESULT (WINAPI *NotifyFn)(IRawElementProviderSimple *, enum NotificationKind, enum NotificationProcessing,
                                   BSTR, BSTR);

static void raise_property(Prov *p, PROPERTYID id, VARIANT now) {
    VARIANT was;
    VariantInit(&was);
    UiaRaiseAutomationPropertyChangedEvent(&p->simple, id, was, now);
    VariantClear(&now);
}

static void raise_events(BareUia *u, const BareA11yTree *t) {
    for (int i = 0; i < t->event_count; i++) {
        const BareA11yEvent *ev = &t->events[i];
        if (ev->kind == BARE_A11Y_STRUCTURE) {
            UiaRaiseStructureChangedEvent(&u->root->simple, StructureChangeType_ChildrenInvalidated, NULL, 0);
            continue;
        }
        int k = bare_a11y_find(t, ev->id);
        if (k < 0) continue;
        const BareA11yNode *n = &t->nodes[k];
        Prov *p = prov_new(u, ev->id);
        if (!p) continue;
        VARIANT v;
        VariantInit(&v);
        switch (ev->kind) {
        case BARE_A11Y_FOCUS:    UiaRaiseAutomationEvent(&p->simple, UIA_AutomationFocusChangedEventId); break;
        case BARE_A11Y_SELECTED: UiaRaiseAutomationEvent(&p->simple, UIA_SelectionItem_ElementSelectedEventId); break;
        case BARE_A11Y_ADDED:    UiaRaiseAutomationEvent(&p->simple, UIA_SelectionItem_ElementAddedToSelectionEventId); break;
        case BARE_A11Y_REMOVED:  UiaRaiseAutomationEvent(&p->simple, UIA_SelectionItem_ElementRemovedFromSelectionEventId); break;
        case BARE_A11Y_NAME:     set_str(&v, bare_a11y_str(t, n->name)); raise_property(p, UIA_NamePropertyId, v); break;
        case BARE_A11Y_VALUE:
            if (is_item(n->role)) { set_item_status(&v, t, n); raise_property(p, UIA_ItemStatusPropertyId, v); }
            else if (!n->password) { set_str(&v, bare_a11y_str(t, n->value)); raise_property(p, UIA_ValueValuePropertyId, v); }
            if (n->role == BARE_ROLE_EDIT) UiaRaiseAutomationEvent(&p->simple, UIA_Text_TextChangedEventId);
            break;
        case BARE_A11Y_CARET:    UiaRaiseAutomationEvent(&p->simple, UIA_Text_TextSelectionChangedEventId); break;
        case BARE_A11Y_TOGGLE:
            set_i4(&v, n->mixed ? ToggleState_Indeterminate : n->checked ? ToggleState_On : ToggleState_Off);
            raise_property(p, UIA_ToggleToggleStatePropertyId, v);
            break;
        case BARE_A11Y_EXPAND:
            set_i4(&v, n->expand == BARE_EXPANDED ? ExpandCollapseState_Expanded : ExpandCollapseState_Collapsed);
            raise_property(p, UIA_ExpandCollapseExpandCollapseStatePropertyId, v);
            break;
        case BARE_A11Y_STATUS:
            set_item_status(&v, t, n);
            raise_property(p, UIA_ItemStatusPropertyId, v);
            break;
        case BARE_A11Y_RANGE:
            V_VT(&v) = VT_R8;
            V_R8(&v) = n->now;
            raise_property(p, UIA_RangeValueValuePropertyId, v);
            break;
        default: break;
        }
        prov_release(p);
    }
    if (t->announce && t->announce[0]) {
        static NotifyFn notify;
        static bool looked;
        if (!looked) {
            looked = true;
            HMODULE m = GetModuleHandleW(L"uiautomationcore.dll");
            if (m) notify = (NotifyFn)(void *)GetProcAddress(m, "UiaRaiseNotificationEvent");
        }
        if (notify) {
            BSTR text = bstr_utf8(t->announce), activity = SysAllocString(L"bare.announce");
            notify(&u->root->simple, NotificationKind_ActionCompleted,
                   t->interrupt ? NotificationProcessing_ImportantMostRecent : NotificationProcessing_MostRecent,
                   text, activity);
            SysFreeString(text);
            SysFreeString(activity);
        }
    }
}

void bare__uia_frame_end(BareUia *u) {
    if (!u) return;
    u->frames++;
    if (!u->listening) {
        /* A screen reader that started before this window asks through WM_GETOBJECT too; this catches
         * one that only listens for events. */
        if (u->frames % 120 != 1 || !UiaClientsAreListening()) return;
        InterlockedExchange(&u->listening, 1);
    }
    /* Built in the buffer no reader holds; only the swap needs the lock. */
    const BareA11yTree *t = bare_ctx_a11y_update(u->ctx);
    if (!t) { if (u->wake) u->wake(u->wake_user); return; }   /* names are kept from the next frame on */
    AcquireSRWLockExclusive(&u->lock);
    bool changed = u->tree != t;
    u->tree = t;
    ReleaseSRWLockExclusive(&u->lock);
    if (changed && UiaClientsAreListening()) raise_events(u, t);
}

void bare__uia_stop(BareUia *u) {
    if (!u) return;
    HWND hwnd = u->hwnd;
    /* The property says the window is still this one: a closed window's handle can be given to a new one. */
    if (GetPropW(hwnd, WINDOW_PROP) == (HANDLE)u) {
        UiaReturnRawElementProvider(hwnd, 0, 0, NULL);
        /* Hooked by someone after us: window_proc stays, and passes on to old_proc until WM_NCDESTROY. */
        if ((WNDPROC)GetWindowLongPtrW(hwnd, GWLP_WNDPROC) == window_proc) {
            SetWindowLongPtrW(hwnd, GWLP_WNDPROC, (LONG_PTR)u->old_proc);
            RemovePropW(hwnd, WINDOW_PROP);
            uia_release(u);
        }
    }
    Prov *root = u->root;
    UiaDisconnectProvider(&root->simple);
    /* From here on, providers clients still hold answer UIA_E_ELEMENTNOTAVAILABLE. */
    AcquireSRWLockExclusive(&u->lock);
    u->hwnd = NULL;
    u->root = NULL;
    u->tree = NULL;   /* the context may go now: no reader is in it, and none gets in */
    for (int i = 0; i < u->pending_count; i++) free(u->pending[i].text);
    u->pending_count = 0;
    ReleaseSRWLockExclusive(&u->lock);
    prov_release(root);
    uia_release(u);
}
#endif
