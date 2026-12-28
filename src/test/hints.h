/* hints.h: two reasons for a failure that only Bare knows, said after it (hints.c): a control the script used that got no
 * room, and a key that the app asked for and a focused element took. */
#pragma once
#include "script.h"
#include "bare/bare_core.h"

void bare__hints_begin(const BareCommand *c);              /* a command starts */
void bare__hints_used(void *window, BareId id);            /* it clicks, drags or types into this one */
void bare__hints_key_sends(void *window, const BareCommand *c, int mods);   /* before the events of a `key` command */
void bare__hints_key_ran(void);                            /* after their frame */
void bare__hints_passed(const BareCommand *c);             /* c has done its part: a check that passed ends the doubt about a key */
void bare__hints_clock(void);                              /* the failing check saw a clock that may stand still */
void bare__hints_tell(const BareCommand *failed);          /* a command failed: prints at most one line of each kind */
