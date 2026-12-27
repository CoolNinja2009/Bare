/* picture.h: saves what a window shows (picture.c). */
#pragma once
#include <stdbool.h>

/* The last drawn frame of the window as a PNG, physical pixels. path: a whole one, whose missing folders are made. NULL: it worked, else
 * why not. */
const char *bare__picture_save(void *window, const char *path);
/* "" or what must be said about every picture of this app. */
const char *bare__picture_mark(void);
