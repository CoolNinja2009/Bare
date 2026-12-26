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

/* The kept resources go: the GPU never comes, and this renderer stays. */
void bare__soft_forget(BareSoft *s);

#endif
