/* doc.h: documents (doc.c), their editing commands (doc_edit.c) and the
 * editor view (doc_view.c). See ARCHITECTURE §8. */
#ifndef BARE_DOC_H
#define BARE_DOC_H

#include "internal.h"

/* A line, without its line break. `cap` 0: the bytes belong to the loaded
 * file (doc->orig) and are copied on the first change. */
typedef struct BareLine {
    char    *s;
    int      len, cap;
    int      hl_end;        /* the highlighter's state at the line's end (valid below doc->hl_valid) */
    uint32_t rows_key;      /* the wrap settings `rows` was measured with (0 = not measured) */
    uint16_t rows;          /* screen rows when wrapped */
    bool     hidden;        /* inside a fold: no rows */
    int      fold;          /* lines after this one that it hides (0: open) */
} BareLine;

typedef struct BareSel {
    BareTextPos anchor, caret;
    float       goal_x;     /* ↑ ↓ keep this x (pixels; columns without a layout) */
    bool        has_goal;
    bool        upstream;   /* drawn at the end of the upper wrapped row */
} BareSel;

/* One change: `text` (in the pool) was inserted at `at`, or removed from there. */
typedef struct BareDocEdit { BareTextPos at; size_t text, len; bool insert; } BareDocEdit;

/* One undo step: its edits and the selections before and after (in sel_pool). */
typedef struct BareDocGroup {
    int      first, count;          /* edits */
    int      sels_before, nbefore, sels_after, nafter;
    uint8_t  kind;                  /* BARE__UNDO_* from edit.h (what may merge) */
    uint64_t id;                    /* the document state after it */
} BareDocGroup;

typedef struct BareFindMatch { int line, col, len; } BareFindMatch;

/* The editor's view of a document, kept on the document (one view each). */
typedef struct BareDocView {
    BareId     area;                /* the editor's text area (its scroll box) */
    double     blink;               /* the carets last moved */
    bool       focused, follow, overwrite;
    uint8_t    drag;                /* mouse selection by 1 characters, 2 words, 3 lines; 4 a column; 5 Alt held */
    BareTextPos drag_a, drag_b;     /* the word or line first clicked */
    float      drag_x, drag_y;      /* where a column drag started (content coordinates) */
    float      max_w;               /* widest line drawn so far (no-wrap content width) */
    char      *comp; int comp_len, comp_cap, comp_cursor;   /* IME composition at the main caret */
    /* Find, replace and go to line. */
    bool       find_open, replace_open, goto_open, was_in_bar;
    uint8_t    focus_bar;           /* 1 find, 2 replace, 3 go to: focus it this frame */
    char       query[256], replace[256], goto_line[16];
    int        find_flags;
    BareTextPos find_from;          /* where the search started (typing searches from here) */
    uint64_t   find_version, find_hash;   /* what the matches were found for */
    BareFindMatch *matches; int match_count, match_cap;
    bool       matches_capped;
    char       find_error[160];     /* the finder's reason why the query is not valid ("" = valid) */
    uint64_t   replace_key;         /* find_error is the reason why a replace did nothing, while the query, the
                                     * replacement, the flags and the text stay the same as this key (0: none) */
    BareId     find_field, replace_field, goto_field;
    BareId     self;                /* the editor's id (its bars' ids come from it) */
    uint8_t    open_req;            /* bare_editor_open: the bar + 1, for the next frame (0 = none) */
    /* The minimap: a picture made again only when what it shows changes. */
    BareContext *mm_ctx;            /* the image's context */
    BareImage  mm_image;
    int        mm_w, mm_h;          /* physical pixels */
    uint8_t   *mm_px; size_t mm_px_cap;   /* RGBA8, straight alpha */
    uint64_t   mm_key;
    /* What bare_editor_caret and bare_editor_hover answer, from the last frame. */
    BareRect   caret_rect, hover_rect;
    BareTextPos hover_at;
    bool       caret_seen, hover_seen;
    bool       center;              /* follow puts the caret in the middle */
    int        sticky_lines[8], sticky_count;   /* the lines at the top in the last frame */
    float      mm_grab;             /* a drag on the minimap: where in the visible range it was taken */
} BareDocView;

struct BareDoc {
    BareAllocator alloc;
    BareLine     *lines;  int count, cap;
    char         *orig;   size_t orig_size;   /* the loaded file; lines point in until changed */
    bool          crlf;                        /* saves with \r\n */
    bool          bom;                         /* the file began with a UTF-8 BOM (kept on save) */
    uint64_t      version;                     /* every change */
    uint64_t      state, saved_state, next_state;   /* undo-aware: modified = state != saved */
    BareSel      *sels;   int sel_count, sel_cap, main;
    /* undo */
    BareDocEdit  *edits;  int edit_count, edit_cap;
    BareDocGroup *groups; int group_count, group_cap, undo_pos;
    BareSel      *sel_pool; int sel_pool_len, sel_pool_cap;
    char         *pool;   size_t pool_len, pool_cap;
    int           open;                        /* a group is being recorded (nesting depth) */
    int           open_group;                  /* its index (-1: not recording, out of memory) */
    bool          merge;                       /* the last group may still grow (a typing run) */
    bool          replaying;                   /* undo / redo: changes aren't recorded */
    uint64_t      base_state;                  /* the state before the oldest step kept */
    /* caches */
    int           hl_valid;                    /* lines below this have a valid hl_end */
    BareHighlighter hl_fn; void *hl_user;      /* the highlighter the states are from */
    int           fold_count;                  /* lines with a fold */
    int          *row_sum; int row_sum_cap; bool rows_dirty; uint32_t rows_key;   /* prefix sums of rows */
    char         *text;   size_t text_cap; uint64_t text_version; int text_len;   /* bare_doc_text */
    int           longest;                     /* bytes in the longest line (no-wrap width estimate) */
    bool          longest_dirty;
    char         *scratch; size_t scratch_cap;   /* bare__doc_scratch */
    char         *seltext; size_t seltext_cap;   /* bare_doc_selected */
    uint64_t      line_clip;                   /* hash of whole lines we copied (they paste as lines) */
    BareDocWatcher watch_fn; void *watch_user; /* bare_doc_watch */
    BareDocView   view;
};

/* doc.c: changes (each records itself for undo and moves the selections). */
BareTextPos bare__doc_insert(BareDoc *d, BareTextPos at, const char *s, int n);   /* returns the end */
void  bare__doc_delete(BareDoc *d, BareTextPos a, BareTextPos b);
void  bare__doc_begin(BareDoc *d, int kind);          /* groups changes into one undo step */
void  bare__doc_end(BareDoc *d);
bool  bare__doc_undo(BareDoc *d, bool redo);
BareTextPos bare__doc_clamp(const BareDoc *d, BareTextPos p);
int   bare__pos_cmp(BareTextPos a, BareTextPos b);
char *bare__doc_range(BareDoc *d, BareArena *arena, BareTextPos a, BareTextPos b, int *len);   /* '\n' breaks */
size_t bare__doc_range_size(const BareDoc *d, BareTextPos a, BareTextPos b);   /* a <= b, both valid */
void  bare__doc_range_copy(const BareDoc *d, BareTextPos a, BareTextPos b, char *out);
char *bare__doc_scratch(BareDoc *d, size_t n);       /* a buffer of the document's, valid until the next call */
bool  bare__doc_find_in_line(const char *s, int len, int from, const char *q, int qn, int flags, bool back,
                             int *at);
/* The find bar's passes on d->view (query, find_flags, replace), without a frame. `finder` is used when the view's
 * flags have BARE_FIND_REGEX (NULL: plain text). */
void  bare__doc_find_all(BareDoc *d, const BareFinder *finder);   /* matches and find_error, for the current text */
int   bare__doc_match_from(const BareDocView *v, BareTextPos p);  /* the first match at or after p */
int   bare__doc_match_current(BareDoc *d);                        /* the match the main selection is (-1: none) */
bool  bare__doc_replace_one(BareDoc *d, const BareFinder *finder);   /* the selected match; false: none selected */
int   bare__doc_replace_all(BareDoc *d, const BareFinder *finder);   /* one undo step; returns how many */
void  bare__doc_sels_normalize(BareDoc *d);           /* sorted, overlapping ones merged */
void  bare__doc_reveal(BareDoc *d, int line);         /* opens every fold that hides the line */
int   bare__doc_shown(const BareDoc *d, int line, int dir);   /* the first line from `line` on that isn't hidden (-1: none) */
bool  bare__doc_rows(BareDoc *d, uint32_t key);       /* prefix sums current for key; false: out of memory */
void  bare__doc_view_free(BareDoc *d);

/* doc_edit.c: commands on every selection. */
typedef struct BareDocCmd {
    BareContext *ctx;
    BareDoc     *doc;
    BareText *(*layout)(void *user, int line);   /* the line as shown, wrapped; NULL: one row, columns */
    void        *user;
    float        width;              /* what `layout` wrapped at */
    int          page;               /* rows in a page */
    bool         read_only, spaces, overwrite;
    int          tab_size;
    const char  *comment, *auto_close;
    int        (*indent)(void *user, const char *line, int len, int col, char *out, int cap);
    void        *indent_user;
    bool         changed, moved;
    bool         blur;               /* Escape with nothing left to collapse */
} BareDocCmd;

void bare__doc_run(BareDocCmd *c, BareEditAction a, bool extend);
void bare__doc_type(BareDocCmd *c, const char *s, int n);
void bare__doc_paste(BareDocCmd *c, const char *s, bool as_typed);
void bare__doc_toggle(BareDoc *d, const char *prefix);           /* comment / uncomment the selected lines */
void bare__doc_command(BareDoc *d, BareEditAction a, bool extend);   /* without a view (tests, scripts) */

#endif
