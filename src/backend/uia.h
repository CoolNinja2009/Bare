/* uia.h: the bridge from Bare's accessibility tree (core/a11y.c) to Windows
 * UI Automation, so Narrator and other screen readers can read and use a
 * Bare window. Windows only; bare.c drives it around each frame. */
#pragma once
#include "bare/bare_core.h"

typedef struct BareUia BareUia;

/* Answers WM_GETOBJECT on `hwnd`. wake: called (from any thread) when a
 * screen reader asks for something that needs a frame. */
BareUia *bare__uia_start(void *hwnd, BareContext *ctx, void (*wake)(void *user), void *user);
void     bare__uia_frame_begin(BareUia *u);   /* before bare_ctx_begin: what a screen reader asked for */
void     bare__uia_frame_end(BareUia *u);     /* after bare_ctx_end: the new tree and its events */
void     bare__uia_stop(BareUia *u);
