/* check.h: does the commands of a script that look at the app: expect, expect exit and tree (check.c). run.c tells it of every frame. */
#pragma once
#include "act.h"

void          bare__check_script(const BareScript *s, bool all);    /* before the first frame; all: a tree has every box */
void          bare__check_free(void);
/* After every frame. from: the running command, or the next one. It remembers which targets that must be gone were there. */
void          bare__check_watch(int from);
void          bare__check_acted(const BareCommand *c);              /* c has done what it had to do; what follows from it comes now */
void          bare__check_begin(const BareCommand *c);
BareActResult bare__check(double wait, BareActEvents *e);           /* as bare__act, of a settled app first */
void          bare__show_tree(void);
