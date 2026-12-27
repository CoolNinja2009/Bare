/* soft.h: draw lists on the CPU until the GPU is ready (soft.c). */
#ifndef BARE_SOFT_H
#define BARE_SOFT_H

#include "bare/bare_backend.h"

typedef struct BareSoft BareSoft;

BareSoft *bare__soft_new(void);
void      bare__soft_free(BareSoft *s);

/* False: this list needs the GPU (a canvas is read back), or the resources that are kept became too many. */
bool bare__soft_can(const BareSoft *s, const BareDrawList *list);

/* Draws the list and keeps its resources. The pixels (BGRA, list->width a row) are good until the next call. NULL: no memory. */
const uint32_t *bare__soft_frame(BareSoft *s, const BareDrawList *list);

/* All resources of the frames so far, as a list without commands. It is good until bare__soft_free. */
BareDrawList bare__soft_replay(BareSoft *s);

/* Drawing on the CPU for a long time (bare_window_cpu). At rest it keeps no copy of what was uploaded, only the pictures themselves and
 * the shaders. on false: the GPU starts, so from here on it keeps all that bare__soft_replay gives. */
void bare__soft_rest(BareSoft *s, bool on);
/* True: a canvas gets a pass, a draw or a read, or a buffer is in use. Only the GPU can do this. */
bool bare__soft_wants_gpu(const BareDrawList *list);
/* A picture that comes back from the GPU. px (from SDL_malloc, or NULL) is this renderer's now. image: as the app made it. NULL: one of
 * Bare's own (the glyph atlas), with bpp bytes for each pixel. */
bool bare__soft_adopt(BareSoft *s, uint32_t id, const BareGpuImage *image, int w, int h, int bpp, void *px);
bool bare__soft_adopt_shader(BareSoft *s, uint32_t id, const BareShaderCode *code);

/* The area of a canvas gets a grey checkerboard from here on, so nobody takes it for the app's own picture (the headless renderer).
 * Without this it stays empty: the GPU draws it a moment later. */
void bare__soft_mark_canvases(BareSoft *s);

/* The kept resources go: the GPU never comes, and this renderer stays. */
void bare__soft_forget(BareSoft *s);

#endif
