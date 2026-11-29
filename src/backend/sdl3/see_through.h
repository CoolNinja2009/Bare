#pragma once
#include <SDL3/SDL.h>
#include <stdbool.h>

/* The window property the SDL3 platform sets when the app asked for a transparent window. */
#define BARE__SDL3_TRANSPARENT "bare.transparent"

/* Makes an already claimed window composite with alpha. False where that isn't supported (the window stays opaque). */
bool bare__sdl3_see_through(SDL_Window *window);
