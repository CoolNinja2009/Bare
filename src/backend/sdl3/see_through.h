#pragma once
#include <SDL3/SDL.h>
#include <stdbool.h>

/* The window property the SDL3 platform sets when the app asked for a transparent window. */
#define BARE__SDL3_TRANSPARENT "bare.transparent"

/* macOS: makes an already claimed window composite with alpha. False where that isn't supported (see below, or the
 * window stays opaque). */
bool bare__sdl3_see_through(SDL_Window *window);

/* Windows: no swap chain can show alpha through SDL's GPU API, so a see-through window is never claimed. Its frames are
 * read back and handed to the desktop as a layered window (see_through_win32.c), which also lets the mouse through
 * wherever they are fully clear. */
typedef struct BareLayered BareLayered;
BareLayered *bare__layered_open(SDL_Window *window);   /* NULL: not here */
/* Premultiplied pixels, top row first. False if Windows refused the frame. */
bool bare__layered_show(BareLayered *l, const void *pixels, int width, int height, int pitch, bool bgra);
void bare__layered_close(BareLayered *l);
