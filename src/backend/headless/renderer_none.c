/* renderer_none.c: what the test driver (src/test/) asks the headless renderer, for a library that has none: bare_rt. There bare.c refuses a
 * test before its first frame, so none of this is ever called. It is here so that apps with bare_rt link. */
#include "headless.h"

void            bare__headless_draw_next(void) {}
const uint32_t *bare__headless_pixels(void *window, int *w, int *h) { (void)window, (void)w, (void)h; return NULL; }
bool            bare__headless_drawn(void *window) { (void)window; return false; }
const char     *bare__headless_gpu_failure(void *window) { (void)window; return NULL; }
const char     *bare__headless_needs_gpu(void) { return NULL; }
bool            bare__headless_used_canvas(void) { return false; }
bool            bare__headless_reads(void) { return false; }
