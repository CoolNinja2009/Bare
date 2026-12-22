/* uia.h: the bridge from Bare's accessibility tree (core/a11y.c) to a screen
 * reader, so Narrator, Orca and others can read and use a Bare window: UI
 * Automation on Windows (uia_win32.c) and AT-SPI on Linux (atspi_linux.c).
 * bare.c drives it around each frame. */
#pragma once
#include "bare/bare_core.h"

/* The native window that the bridge needs (BareNativeKind). Not defined where there is no bridge. */
#ifdef _WIN32
#define BARE_SCREEN_READER BARE_NATIVE_HWND
#elif defined(__linux__)
#define BARE_SCREEN_READER BARE_NATIVE_SDL_WINDOW
#endif

typedef struct BareUia BareUia;

/* Windows: answers WM_GETOBJECT on `window`. wake: called (from any thread) when a
 * screen reader asks for something that needs a frame. */
BareUia *bare__uia_start(void *window, BareContext *ctx, void (*wake)(void *user), void *user);
void     bare__uia_frame_begin(BareUia *u);   /* before bare_ctx_begin: what a screen reader asked for */
void     bare__uia_frame_end(BareUia *u);     /* after bare_ctx_end: the new tree and its events */
void     bare__uia_stop(BareUia *u);
