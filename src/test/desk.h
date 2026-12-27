/* desk.h: does the commands of a script that are about what is around an app: file dialogs, dropped files, windows, pictures (desk.c). */
#pragma once
#include "act.h"

void          bare__desk_script(const BareScript *s);    /* before the first frame */
void          bare__desk_begin(const BareCommand *c);
BareActResult bare__desk(BareActEvents *e);              /* as bare__act: resize, drop, answer-dialog, close, window and shot */
bool          bare__desk_sent(void);                     /* the app has all that the command does to it */

typedef enum { BARE_DESK_QUIET, BARE_DESK_FRAME, BARE_DESK_FAILED } BareDeskAsk;
/* After every frame: gives the app's file dialog its answer. FRAME: the app needs one, with the events of this turn. can_wait: the next
 * command is an answer. started: a command did, so the dialog comes from it. */
BareDeskAsk   bare__desk_dialogs(bool started, bool can_wait, BareActEvents *e);
/* The first answer that was given and that no dialog has used, an index of the script; -1: none. */
int           bare__desk_unused(void);
void          bare__desk_say_unused(void);               /* fails with it */
void          bare__desk_say_dialog(bool started);       /* fails: a file dialog has no answer */
