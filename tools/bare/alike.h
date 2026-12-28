/* alike.h: which of Bare's names someone meant. */
#pragma once
#include "names.h"

/* A word of CSS, React, raylib, Dear ImGui or plain English for a field: the name that `s` has for it. NULL: none. */
const char *bare_alike_meant(const BareStruct *s, const char *field);
/* The fields that are spelt like it, the best first. */
int bare_alike_fields(const BareStruct *s, const char *field, const char *to[], int cap);
/* The functions and macros (for bare_...) or the constants and macros (for BARE_...) that are like it, the best first. */
int bare_alike_names(const BareNames *n, const char *name, const BareName *to[], int cap);
/* What there is to say about a name that has no counterpart, or needs more than a name. NULL: nothing. */
const char *bare_alike_field_note(const BareNames *n, const BareStruct *s, const char *field);
const char *bare_alike_name_note(const BareNames *n, const char *name);
const char *bare_alike_foreign(const BareNames *n, const char *name, bool imgui);   /* "": it is raylib's or ImGui's, and nothing is close */
bool bare_alike_event(const char *field);      /* on_click, callback, handler: something to be called */
bool bare_alike_argument(const char *field);   /* text, value, min: what a call takes before its fields */
/* The answer in BareState that on_click or click means: "clicked". NULL: none. */
const char *bare_alike_answer(const BareNames *n, const char *word);
