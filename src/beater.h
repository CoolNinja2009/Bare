/* beater.h: the Beater, Bare's instant start (beater.c). */
#ifndef BARE_BEATER_H
#define BARE_BEATER_H

#include <stdbool.h>
#include <stddef.h>

/* Where this program's snapshot lives: the user's cache folder (made if missing), one file per executable and window
 * title. False if there is no cache folder. */
bool  bare__beater_path(const char *title, char *out, size_t cap);
/* The saved picture (malloc'd, rows top first, width * 4 bytes apart), or NULL if missing or unreadable. */
void *bare__beater_load(const char *path, int *width, int *height, bool *bgra);
/* Saves a frame (rows `pitch` bytes apart) for the next start; written aside and renamed, so a crash mid-write never
 * leaves half a picture. */
bool  bare__beater_save(const char *path, const void *pixels, int width, int height, int pitch, bool bgra);

#endif
