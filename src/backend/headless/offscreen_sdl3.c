/* offscreen_sdl3.c: what `bare test --gpu` needs of SDL (headless.h).
 *
 * SDL makes a GPU device only while its video part is running. Its "offscreen" video driver is enough for that, and has no way to put a
 * window on a desktop: its windows are memory. (A graphics driver may still make hidden windows of its own.) */
#include "headless.h"
#include <SDL3/SDL.h>

static bool started;

bool bare__offscreen_start(void) {
    if (started) return true;
    /* Over SDL_VIDEO_DRIVER too: a driver from there could show a window. */
    SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, "offscreen", SDL_HINT_OVERRIDE);
    SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");   /* nobody looks at SDL's events here, so it would swallow a Ctrl+C */
    started = SDL_InitSubSystem(SDL_INIT_VIDEO);
    return started;
}

void bare__offscreen_stop(void) {
    if (started) SDL_QuitSubSystem(SDL_INIT_VIDEO);
    started = false;
}

void *bare__offscreen_window(int w, int h) { return started ? SDL_CreateWindow("Bare", w, h, SDL_WINDOW_HIDDEN) : NULL; }
void bare__offscreen_close(void *window) { SDL_DestroyWindow(window); }
const char *bare__offscreen_error(void) { return SDL_GetError(); }
