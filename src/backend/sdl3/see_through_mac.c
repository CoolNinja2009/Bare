/* see_through_mac.c: transparent windows on macOS for the SDL3 GPU renderer.
 * SDL's GPU API refuses windows made with SDL_WINDOW_TRANSPARENT (SDL_ClaimWindowForGPUDevice fails on every
 * driver), so the window is made opaque and turned see-through here once the renderer has claimed it: the NSWindow
 * stops being opaque and the CAMetalLayer SDL put in its content view composites with alpha. Bare draws
 * premultiplied alpha, which is what a non-opaque CAMetalLayer expects. Plain C through the Objective-C runtime,
 * so Bare stays C11. */
#include "see_through.h"

#ifdef __APPLE__
#include <objc/message.h>
#include <objc/runtime.h>

typedef unsigned long NSUIntegerC;

static id msg(id obj, const char *sel) { return ((id (*)(id, SEL))objc_msgSend)(obj, sel_registerName(sel)); }
static void set_bool(id obj, const char *sel, bool v) {
    ((void (*)(id, SEL, signed char))objc_msgSend)(obj, sel_registerName(sel), v ? 1 : 0);
}

/* Every CAMetalLayer under view (SDL's Metal view is a subview of the content view). */
static int clear_layers(id view, Class metal, int depth) {
    if (!view || depth > 8) return 0;
    int n = 0;
    id layer = msg(view, "layer");
    if (layer && ((signed char (*)(id, SEL, Class))objc_msgSend)(layer, sel_registerName("isKindOfClass:"), metal)) {
        set_bool(layer, "setOpaque:", false);
        n++;
    }
    id subs = msg(view, "subviews");
    NSUIntegerC count = subs ? ((NSUIntegerC (*)(id, SEL))objc_msgSend)(subs, sel_registerName("count")) : 0;
    for (NSUIntegerC i = 0; i < count; i++)
        n += clear_layers(((id (*)(id, SEL, NSUIntegerC))objc_msgSend)(subs, sel_registerName("objectAtIndex:"), i),
                          metal, depth + 1);
    return n;
}

bool bare__sdl3_see_through(SDL_Window *window) {
    id win = (id)SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, NULL);
    Class metal = objc_getClass("CAMetalLayer"), color = objc_getClass("NSColor");
    if (!win || !metal || !color) return false;
    set_bool(win, "setOpaque:", false);
    ((void (*)(id, SEL, id))objc_msgSend)(win, sel_registerName("setBackgroundColor:"), msg((id)color, "clearColor"));
    return clear_layers(msg(win, "contentView"), metal, 0) > 0;
}

#else

bool bare__sdl3_see_through(SDL_Window *window) {
    (void)window;   /* Windows: bare_window_backdrop draws the desktop instead; Linux: not yet */
    return false;
}

#endif
