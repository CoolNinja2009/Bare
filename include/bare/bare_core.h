/*
 * bare_core.h: advanced header. The headless context and the draw list.
 *
 * Apps don't need this. It's for tests, custom backends and embedding Bare in
 * an existing render loop. See docs/ARCHITECTURE.md §9 and §14.
 */
#ifndef BARE_CORE_H
#define BARE_CORE_H

#include "../bare.h"
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------------ */
/* Allocation                                                               */
/* ------------------------------------------------------------------------ */

typedef struct BareAllocator {
    void *(*alloc)(void *user, size_t size);
    void *(*realloc)(void *user, void *ptr, size_t old_size, size_t new_size);
    void  (*free)(void *user, void *ptr, size_t size);
    void *user;
} BareAllocator;

/* ------------------------------------------------------------------------ */
/* Draw list: the core's only output. Physical pixels, already snapped.     */
/* ------------------------------------------------------------------------ */

typedef enum BareCmdKind {
    BARE_CMD_RECT,
    BARE_CMD_TEXT,
    BARE_CMD_IMAGE,
    BARE_CMD_CLIP_PUSH,
    BARE_CMD_CLIP_POP,
    BARE_CMD_GLASS
} BareCmdKind;

typedef struct BareColorF { float r, g, b, a; } BareColorF;  /* sRGB, straight alpha, opacity applied */

typedef struct BareRectCmd {
    BareRect   rect;
    BareColorF fill;
    BareColorF border_color;
    float      radius[4];          /* top-left, top-right, bottom-right, bottom-left */
    float      border;
    float      shadow[4];          /* offset x, offset y, blur, spread */
    BareColorF shadow_color;
} BareRectCmd;

typedef struct BareGlyph { BareRect dst, uv; } BareGlyph;

typedef struct BareTextCmd {
    uint32_t         atlas;        /* texture id */
    BareColorF       color;
    const BareGlyph *glyphs;
    int              count;
    float            blur;         /* text shadows: Gaussian blur radius, physical pixels (0 = sharp) */
} BareTextCmd;

typedef struct BareImageCmd {
    uint32_t   texture;
    BareRect   rect, uv;
    float      radius[4];
    BareColorF tint;
} BareImageCmd;

typedef struct BareClipCmd { BareRect rect; } BareClipCmd;  /* already intersected with the enclosing clip */

/* Liquid glass: refracts everything drawn before it. Up to BARE_GLASS_MAX_SHAPES
 * rounded boxes melt into one surface (smooth union over `merge` pixels).
 * Shapes aren't snapped to pixels: the SDF anti-aliases them, so they can move
 * smoothly. */
#define BARE_GLASS_MAX_SHAPES 8

typedef struct BareGlassShape { BareRect rect; float radius; } BareGlassShape;

typedef struct BareGlassCmd {
    const BareGlassShape *shapes;
    int        count;
    float      refraction, depth, blur, dispersion, shine, merge;   /* pixels where relevant */
    float      zoom;               /* magnification of the backdrop about each shape's centre */
    float      light;              /* rim light direction, radians clockwise from the top left */
    float      fade;               /* the lowest pixels dissolve over this height */
    float      level, slosh, ripple;   /* the liquid in the glass: how full (0..1), and its waves in pixels */
    BareColorF liquid;
    float      amount;             /* 0..1: how much glass there is (fading in or out); shadow excluded */
    BareColorF tint;
    float      shadow[4];          /* offset x, offset y, blur, spread */
    BareColorF shadow_color;
    float      opacity;
} BareGlassCmd;

typedef struct BareDrawCmd {
    BareCmdKind kind;
    union {
        BareRectCmd  rect;
        BareTextCmd  text;
        BareImageCmd image;
        BareClipCmd  clip;
        BareGlassCmd glass;
    } as;
} BareDrawCmd;

typedef enum BareTexFormat { BARE_TEX_R8 = 1, BARE_TEX_RGBA8 } BareTexFormat;

typedef struct BareTextureUpload {
    uint32_t      texture;         /* core-assigned id, never 0 */
    int           width, height;   /* full texture size; (re)created when it changes */
    BareTexFormat format;
    int           x, y, w, h;      /* region to upload */
    const void   *pixels;          /* region pixels, `stride` bytes per row */
    int           stride;
    bool          destroy;         /* free the texture instead */
} BareTextureUpload;

/* Images, canvases, shaders and passes the app asked for since the last draw
 * list, in call order. Run them before drawing the list's commands. */
typedef enum BareGpuOpKind {
    BARE_GPU_IMAGE_CREATE,     /* image: id, w, h, format, nearest, repeat, renderable */
    BARE_GPU_IMAGE_UPLOAD,     /* image: id, pixels (RGBA8, w * h * 4 bytes) */
    BARE_GPU_IMAGE_DESTROY,
    BARE_GPU_SHADER_CREATE,
    BARE_GPU_SHADER_DESTROY,
    BARE_GPU_PASS,
    BARE_GPU_DRAW,             /* pass, with the draw fields */
    BARE_GPU_SCENE_CREATE,     /* scene: id, meshes (their arrays copied with them) */
    BARE_GPU_SCENE_MOVE,       /* scene: id, mesh, transform */
    BARE_GPU_SCENE_DESTROY,
    BARE_GPU_BUFFER_CREATE,    /* buffer: id, size, data (NULL = zeros) */
    BARE_GPU_BUFFER_UPDATE,    /* buffer: id, offset, size, data */
    BARE_GPU_BUFFER_DESTROY,
    BARE_GPU_COMPUTE,          /* compute */
    BARE_GPU_READ              /* read: copy the image back here in the order, hand it to `done` at frame end */
} BareGpuOpKind;

typedef struct BareGpuImage {
    uint32_t    id;
    int         width, height;
    BareFormat  format;
    bool        nearest, repeat;
    bool        renderable;    /* a canvas: passes draw into it */
    bool        mipmaps;       /* a canvas with a mip chain, rebuilt after each pass or draw into it;
                                  an image (bare_texture): rebuilt after each upload */
    bool        srgb;          /* bare_texture: sRGB, decoded to linear when sampled */
    bool        storage;       /* a canvas compute shaders write (imageStore) */
    const void *pixels;        /* IMAGE_UPLOAD */
} BareGpuImage;

typedef struct BareGpuShader {
    uint32_t              id;
    const BareShaderCode *code;
} BareGpuShader;

typedef struct BareGpuScene {
    uint32_t        id;
    const BareMesh *meshes;      /* CREATE */
    int             mesh_count;
    int             mesh;        /* MOVE */
    float           transform[12];
} BareGpuScene;

typedef struct BareGpuBuffer {
    uint32_t    id;
    int         offset, size;  /* bytes */
    const void *data;
} BareGpuBuffer;

/* A dispatch: arrays are packed (the core checked them); counts are what the
 * shader declares, so inputs past the app's are bound to a placeholder. */
typedef struct BareGpuCompute {
    uint32_t    shader;
    uint32_t    inputs[BARE_MAX_INPUTS];
    uint32_t    buffers[BARE_MAX_STORAGE], outputs[BARE_MAX_STORAGE], rw_buffers[BARE_MAX_STORAGE];
    int         input_count, buffer_count, output_count, rw_buffer_count;
    const void *params;
    int         params_size;
    int         groups[3];
} BareGpuCompute;

/* bare_canvas_read. The renderer calls `done` once for each, after the frame's
 * GPU work (pixels NULL if it couldn't read the image). */
typedef struct BareGpuRead {
    uint32_t    image;
    BareReadFn  done;
    void       *user;
} BareGpuRead;

typedef struct BareGpuPass {
    uint32_t    target, shader;
    uint32_t    extra_targets[BARE_MAX_TARGETS - 1];   /* the shader's outputs 1..7; 0 = none */
    uint32_t    inputs[BARE_MAX_INPUTS];
    int         input_count;   /* inputs after the last non-zero one are unbound */
    const void *params;
    int         params_size;
    BareBlend   blend;
    /* BARE_GPU_DRAW only */
    const void *vertices, *instances;            /* NULL: none */
    int         vertex_size, vertex_count, instance_size, instance_count;
    bool        strip, clear, flip;              /* flip: the target is bottom_up (gl_Position.y negated) */
    float       clear_color[4];
    uint32_t    depth;                           /* a BARE_DEPTH canvas, 0 = none */
    BareDepthTest depth_test;
    bool        depth_write, clear_depth;
    float       depth_clear;                     /* the value itself (1 = far) */
    uint32_t    scene;                           /* for ray queries, 0 = none */
} BareGpuPass;

typedef struct BareGpuOp {
    BareGpuOpKind kind;
    union {
        BareGpuImage  image;
        BareGpuShader shader;
        BareGpuPass   pass;
        BareGpuScene  scene;
        BareGpuBuffer buffer;
        BareGpuCompute compute;
        BareGpuRead   read;
    } as;
} BareGpuOp;

typedef struct BareDrawList {
    const BareGpuOp         *ops;      int op_count;       /* first, in order */
    const BareTextureUpload *uploads;  int upload_count;   /* then these (the glyph atlas) */
    const BareDrawCmd       *cmds;     int cmd_count;
    int        width, height;          /* framebuffer, physical pixels */
    float      scale;                  /* physical / logical */
    BareColorF clear;
} BareDrawList;

/* ------------------------------------------------------------------------ */
/* Context                                                                  */
/* ------------------------------------------------------------------------ */

typedef struct BareContext BareContext;

/* ------------------------------------------------------------------------ */
/* Input: what a platform reports, fed to the core with bare_ctx_event       */
/* ------------------------------------------------------------------------ */

typedef enum BareEventKind {
    BARE_EVENT_NONE = 0,
    BARE_EVENT_MOUSE_MOVE,
    BARE_EVENT_MOUSE_BUTTON,
    BARE_EVENT_MOUSE_LEAVE,    /* the pointer left the window */
    BARE_EVENT_WHEEL,
    BARE_EVENT_KEY,
    BARE_EVENT_RESIZE,         /* size or DPI scale changed */
    BARE_EVENT_EXPOSE,         /* the window needs redrawing */
    BARE_EVENT_FOCUS,
    BARE_EVENT_QUIT,
    BARE_EVENT_TEXT,           /* typed text (UTF-8), after the layout, dead keys and IME did their work */
    BARE_EVENT_COMPOSITION,    /* the IME's text being composed (empty: composition over); replaces the last one */
    BARE_EVENT_FILE_CHOSEN,    /* a file dialog's answer (BarePlatform.file_dialog) */
    BARE_EVENT_FILE_DROPPED,   /* a file dropped on the window: as.file.path (request 0) */
    BARE_EVENT_FILES_OVER,     /* dragged files came over the window (as.over) or left it, or were dropped (not) */
    BARE_EVENT_DRAGGED,        /* the user moved the window */
    BARE_EVENT_MONITORS        /* displays, their scale or their work areas changed */
} BareEventKind;

enum { BARE_MOUSE_LEFT = 1, BARE_MOUSE_MIDDLE = 2, BARE_MOUSE_RIGHT = 3, BARE_MOUSE_BACK = 4, BARE_MOUSE_FORWARD = 5 };

/* Logical pixels one wheel notch scrolls (Chrome on Windows: 100). */
#define BARE_WHEEL_NOTCH 100.0f

typedef struct BareEvent {
    BareEventKind kind;
    double time;
    union {
        struct { float x, y; } mouse;                       /* logical pixels */
        struct { int button; bool down; float x, y; } button;
        struct { float dx, dy; bool precise; } wheel;       /* + = right / up; precise = pixels (touchpads), else notches */
        struct { int key; bool down, repeat; int mods; } key;   /* key: a BareKey; mods: BARE_MOD_* bits */
        /* TEXT and COMPOSITION. The bytes only need to live until bare_ctx_event
         * returns. cursor: byte offset of the IME's cursor in the composition. */
        struct { const char *utf8; int len; int cursor; } text;
        struct { float w, h, scale; } size;
        struct { uint64_t request; const char *path; } file;   /* path NULL: cancelled; valid until the next poll */
        bool focused;
        bool over;
    } as;
} BareEvent;

/* ------------------------------------------------------------------------ */
/* Fonts: loading, shaping and rasterizing (ARCHITECTURE §13)               */
/* ------------------------------------------------------------------------ */

/* The default backend is stb_truetype. The interface is shaped so FreeType +
 * HarfBuzz can replace it without touching layout or emit; tests pass a fake. */
typedef struct BareShapedGlyph {
    uint32_t glyph;
    float    advance;              /* pixels at the size shaped, kerning with the next glyph included */
    float    x_offset, y_offset;
    uint32_t cluster;              /* byte offset of its first character in the text */
} BareShapedGlyph;

typedef struct BareGlyphBitmap {
    int width, height;             /* 0 for blank glyphs (space) */
    int left, top;                 /* top-left corner relative to the pen on the baseline (y down) */
    const unsigned char *pixels;   /* R8 coverage, `stride` bytes per row; valid until the next call */
    int stride;
} BareGlyphBitmap;

typedef struct BareFontBackend {
    void *(*load)(const BareAllocator *alloc, const void *data, int size);    /* NULL on failure */
    /* ascent and descent are distances above and below the baseline (both >= 0). */
    void  (*metrics)(void *font, float px, float *ascent, float *descent, float *line_gap);
    /* Writes at most `cap` glyphs (cap >= len) and returns how many. */
    int   (*shape)(void *font, float px, const char *utf8, int len, BareShapedGlyph *out, int cap);
    /* shift_x: sub-pixel offset 0..1 of the pen. */
    bool  (*rasterize)(void *font, uint32_t glyph, float px, float shift_x, BareGlyphBitmap *out);
    void  (*unload)(void *font);
} BareFontBackend;

/* stb_truetype, the default. */
const BareFontBackend *bare_font_backend_stb(void);

typedef struct BareConfig {
    BareAllocator allocator;       /* zero = libc */
    size_t frame_arena_block;      /* zero = 256 KB */
    const BareFontBackend *fonts;  /* NULL = stb_truetype */
    /* Read-only views of files for bare_font_later (only the pages in use take memory). NULL: files are read whole. */
    const void *(*map_file)(const char *path, size_t *size);
    void        (*unmap_file)(const void *data, size_t size);
} BareConfig;

BareContext *bare_ctx_create(const BareConfig *config);   /* config may be NULL */
/* A context for another window of the same app: images, canvases, shaders, buffers, fonts, the glyph atlas, the theme
 * and the key bindings are the same as `with`'s, and live until the last of the contexts is destroyed. One of them at
 * a time may be between bare_ctx_begin and the renderer having drawn bare_ctx_end's list. NULL without memory. */
BareContext *bare_ctx_create_shared(BareContext *with);
void         bare_ctx_destroy(BareContext *ctx);

/* The public bare_* element calls act on the current context. */
void         bare_ctx_make_current(BareContext *ctx);
BareContext *bare_ctx_current(void);

/* width/height in logical pixels; scale = physical / logical; time in seconds. */
void bare_ctx_begin(BareContext *ctx, float width, float height, float scale, double time);
/* Ends the frame and returns its draw list (valid until the next begin).
 * *still_animating (optional) tells the caller whether to keep drawing. */
const BareDrawList *bare_ctx_end(BareContext *ctx, bool *still_animating);

/* Whether the last frame asked for another because of input (a click, a key, the hover moving), not because something
 * is animating: the app may have changed what its other windows show. */
bool bare_ctx_follow_up(const BareContext *ctx);

/* Feeds one input event; call between bare_ctx_end and the next
 * bare_ctx_begin. Element states in the next frame reflect it, hit-tested
 * against what was drawn in the last frame. */
void bare_ctx_event(BareContext *ctx, const BareEvent *event);

/* The mouse cursor the UI asks for (the hovered element's .cursor), valid
 * after bare_ctx_end. */
BareCursor bare_ctx_cursor(const BareContext *ctx);
/* Whether a point (logical pixels) is in a .window_drag area of the last
 * frame, with nothing that reacts to the mouse over it. */
bool bare_ctx_window_drag(const BareContext *ctx, BareVec2 p);

/* When nothing is animating the caller may sleep until input arrives, but no
 * later than this time (on the clock passed to bare_ctx_begin): something is
 * timed to change then (a scrollbar fading out). Negative: no such time.
 * Valid after bare_ctx_end. */
double bare_ctx_wake_time(const BareContext *ctx);
/* For a context that has no frames of its own: sets its clock, which bare_wake_in counts from, and forgets the wake time. */
void bare_ctx_tick(BareContext *ctx, double time);

/* Where the last frame drew this box, logical pixels. False if it wasn't in it. Valid after bare_ctx_end. */
bool bare_ctx_rect(const BareContext *ctx, BareId id, BareRect *out);

void bare_ctx_set_clear(BareContext *ctx, BareColor color);

/* Accessibility: what a screen-reader bridge (Windows UI Automation) reads.
 * bare_ctx_a11y_update builds it from the frame just ended (call it after
 * bare_ctx_end, only while a screen reader listens: it costs a walk of the
 * tree) and returns it; it stays valid until the next update but one, so a
 * bridge can read the current tree while the next is built. Nodes are in
 * pre-order; -1 links mean none (a parent of -1 is the window). */
typedef struct BareA11yNode {
    BareId    id;
    int       parent, first_child, last_child, next, prev;
    int       container;                   /* items: the list, table, tree or tab list they belong to */
    BareRole  role;
    BareRect  rect;                        /* logical window pixels, as drawn */
    int       name, value, help, keys, status;   /* offsets into the tree's strings, -1 = none */
    bool      selected, checked, mixed, disabled, read_only, multiple, password, offscreen, focusable;
    BareExpand expand;
    int       index, count, level;
    float     now, min, max;
    int       items;                       /* lists, tables, trees: how many items, declared or not */
    int       column;                      /* cells and header items: from 0 */
    int       header;                      /* tables: their header node, -1 = none */
    bool      virt;                        /* lists and tables: items not declared can be scrolled to */
    int       caret, anchor;               /* a text field with focus: byte offsets into its value, the selection
                                              between them; -1 = none (no focus, or a password) */
} BareA11yNode;

typedef enum BareA11yEventKind {
    BARE_A11Y_FOCUS = 1,           /* focus moved to it */
    BARE_A11Y_SELECTED,            /* it became the selected item */
    BARE_A11Y_ADDED,               /* it joined a multiple selection */
    BARE_A11Y_REMOVED,             /* it left a multiple selection */
    BARE_A11Y_NAME, BARE_A11Y_VALUE, BARE_A11Y_TOGGLE, BARE_A11Y_EXPAND, BARE_A11Y_RANGE,
    BARE_A11Y_STRUCTURE,           /* elements came or went (id 0) */
    BARE_A11Y_STATUS,              /* its status changed */
    BARE_A11Y_CARET                /* a text field's caret or selection moved */
} BareA11yEventKind;
typedef struct BareA11yEvent { BareA11yEventKind kind; BareId id; } BareA11yEvent;

typedef struct BareA11yTree {
    const BareA11yNode  *nodes;   int count;
    const char          *strings;
    int                  focus;        /* node with keyboard focus, -1 = the window */
    float                width, height;/* the window, logical pixels */
    const BareA11yEvent *events;  int event_count;   /* since the last update */
    const char          *announce;     /* bare_announce since the last update, or NULL */
    bool                 interrupt;
    const int32_t       *map;     int map_mask;      /* id -> node + 1 (bare_a11y_find) */
} BareA11yTree;

const BareA11yTree *bare_ctx_a11y_update(BareContext *ctx);   /* NULL until the first frame after it's called */
void bare_ctx_a11y_listen(BareContext *ctx, bool on);         /* off: names aren't copied, nothing is built */
int bare_a11y_find(const BareA11yTree *tree, BareId id);   /* node index, -1 if gone */
static inline const char *bare_a11y_str(const BareA11yTree *t, int at) { return at >= 0 ? t->strings + at : NULL; }

/* What a screen reader asks a control to do; it happens in the next frame
 * (call before bare_ctx_begin). CLICK: BareState.clicked; DOUBLE: a double
 * click (opening a list item); FOCUS: Bare's focus moves there; TEXT: a
 * field's text is replaced by `text` (UTF-8). */
typedef enum BareA11yAction {
    BARE_A11Y_CLICK = 1, BARE_A11Y_DOUBLE, BARE_A11Y_SET_FOCUS, BARE_A11Y_SET_TEXT,
    BARE_A11Y_SHOW,                /* scroll it into view */
    BARE_A11Y_SET_VALUE            /* a slider's value: use bare_ctx_a11y_set_value */
} BareA11yAction;
void bare_ctx_a11y_act(BareContext *ctx, BareId id, BareA11yAction action, const char *text);
/* A screen reader sets a slider's value: next frame its a11y node has it (clamped to min..max) and
 * bare_a11y_value / bare_slider give it to the app. */
void bare_ctx_a11y_set_value(BareContext *ctx, BareId id, double value);
/* A screen reader moves a text field's caret and selection (byte offsets into its text, as in BareA11yNode):
 * done next frame, when the field has been focused before. */
void bare_ctx_a11y_select_text(BareContext *ctx, BareId id, int anchor, int caret);
/* The ring around the focused element (bare_set_focus_ring for this context). */
void bare_ctx_set_focus_ring(BareContext *ctx, BareFocusRing ring);
/* Scrolls a list or table (virt) so its item `index` (from 1) is declared next frame. */
void bare_ctx_a11y_show_item(BareContext *ctx, BareId list, int index);

/* Text input: whether a text field has focus (the platform should deliver
 * TEXT and COMPOSITION events and show an IME there), what kind it is, and the
 * caret's rect in logical window pixels (where the IME's candidate window
 * goes). Valid after bare_ctx_end. */
typedef enum BareTextInputKind { BARE_TEXT_INPUT_NONE = 0, BARE_TEXT_INPUT_LINE, BARE_TEXT_INPUT_MULTILINE,
                                 BARE_TEXT_INPUT_PASSWORD } BareTextInputKind;
BareTextInputKind bare_ctx_text_input(const BareContext *ctx, BareRect *caret);

/* The clipboard text fields use. Without one (headless) the context keeps
 * its own. get returns a string valid until the next call. */
void bare_ctx_set_clipboard(BareContext *ctx, const char *(*get)(void *user), void (*set)(void *user, const char *text),
                            void *user);

/* Editing keys follow macOS (Cmd shortcuts, Option word jumps) or Windows /
 * Linux; the default is the platform built for. Tests switch it. */
void bare_ctx_set_mac_keys(BareContext *ctx, bool mac);

/* Logs from the core (user mistakes, warnings). Default: stderr. */
typedef void (*BareLogFn)(void *user, const char *message);
void bare_ctx_set_log(BareContext *ctx, BareLogFn fn, void *user);

#ifdef __cplusplus
}
#endif

#endif /* BARE_CORE_H */
