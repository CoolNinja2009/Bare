/* alike.h: which of Bare's names someone meant. What is sure (one of meanings.h, or the same name but for capitals, _ or a slip of the
 * fingers) is kept apart from what is only alike: the first is said as an order, the second as a choice. */
#pragma once
#include "names.h"

/* Sure: the field of `s` that has this name elsewhere, or is spelt so. NULL: none. */
const char *bare_alike_field(const BareStruct *s, const char *field);
/* Sure: what to do in place of this field, where another name isn't enough. NULL: nothing. */
const char *bare_alike_field_note(const BareNames *n, const BareStruct *s, const char *field);
/* A choice: the fields that are spelt like it, the best first. */
int bare_alike_fields(const BareStruct *s, const char *field, const char *to[], int cap);

/* Sure: what to say about a bare_ or BARE_ name that isn't there, as "use bare_text(str, ...)". NULL: nothing. */
const char *bare_alike_name(const BareNames *n, const char *name);
/* A choice: the functions and macros (for bare_...) or the constants (for BARE_...) that are like it, the best first. */
int bare_alike_names(const BareNames *n, const char *name, const BareName *to[], int cap);

/* The header of C that has this function (call), or this value. NULL: none. */
const char *bare_alike_header(const char *name, bool call);
/* raylib's, or ImGui's behind ImGui::. "": it is theirs, and nothing is close. *unsure: windows.h has it too. NULL: neither's. */
const char *bare_alike_foreign(const BareNames *n, const char *name, bool imgui, bool *unsure);

bool bare_alike_event(const char *field);      /* callback, handler, action: something to be called */
bool bare_alike_argument(const char *field);   /* text, value, min: what a call takes before its fields */
/* The answer in BareState that on_click or click means: "clicked". NULL: none. */
const char *bare_alike_answer(const BareNames *n, const char *word);
