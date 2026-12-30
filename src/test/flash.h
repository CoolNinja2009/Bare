/* flash.h: what a check or a command looks for was there, but only in the frames in which the app was told of the last click or key: it is
 * drawn inside if (....clicked), which is true once (flash.c). Only the targets from one command that acts up to the next are watched. */
#pragma once
#include "script.h"

void        bare__flash_begin(const BareScript *s, const BareCommand *c);   /* c starts */
/* Around the script's part of a turn. look: the last frame is there to be seen. drew: what the coming frame is for. input: it has events of the
 * mouse, the keyboard or another; release: only keys that go up. */
void        bare__flash_look(void);
void        bare__flash_drew(bool input, bool release);
const char *bare__flash_hint(const BareTarget *t);   /* t matches nothing now: the line about it. NULL: that isn't why. Valid until the next call */
