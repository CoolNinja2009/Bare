/* target.h: what a line of a test points at (button "Save", #room[1]), and how an element is printed.
 *
 * bare__seen_print writes what a target reads, so a line of the tree can be copied into a test:
 *
 *     ROLE "NAME" #ID STATE... [X,Y WxH]   ! WARNING        a box: box #ID "NAME" ...
 *
 * In quotes, \" \\ \n \t stand for themselves, and \xNN (always two hex digits) for a byte of any other control character or
 * line break, or one that isn't UTF-8. An ID with anything but letters, digits, _ - . : / [ ] in it is quoted the same way:
 * #"my row[3]"; an empty one is left out. A name or value over BARE_SEEN_TEXT bytes is cut:
 * "the start"... , with the dots outside the quotes, so it can't be taken for a whole one. */
#pragma once
#include "../core/inspect.h"

typedef struct BareTarget {
    BareRole role;                  /* 0: any, or with any_box only boxes without one */
    bool     any_box;
    char     name[256], id[BARE__ID_BYTES];    /* id: without the '#', "" = none */
    bool     has_name, has_index;   /* has_name with "": one without a name */
    uint32_t index;                 /* #id[index]: BARE_IDI(id, index), or BARE_ID of that very text */
    struct BareTarget *in;          /* it is this one or inside it; NULL = anywhere */
} BareTarget;

#define BARE_SEEN_TEXT 255          /* what fits in BareTarget.name */
#define BARE_SEEN_LINE 4096         /* enough for any line */

/* The number of elements that match; the first max of them are written to out. */
bool        bare__first(const BareSeenList *l, const BareTarget *t, int *out);   /* only the first: cheaper */
int         bare__find(const BareSeenList *l, const BareTarget *t, int *out, int max);
/* One line, without a line break. indent: two spaces for each listed ancestor. A line that doesn't fit ends in "...". */
void        bare__seen_print(const BareSeenList *l, int i, bool indent, char *out, size_t size);
void        bare__quote(const char *s, char *out, size_t size);    /* a name as it is printed, with its quotes */
size_t      bare__start_of(const char *s, size_t max);              /* how much of s fits in max bytes, whole characters only */
/* The start of s in quotes, and ... if that isn't all: a line is no place for a whole page. Cut before it is quoted, so both quotes stay. */
void        bare__quote_start(const char *s, size_t max, char *out, size_t size);
/* What the line of element i needs after it when others are printed the same, so that it can still be copied into a test:
 *     "   ! one of 6: write text "Open" in box #card[2]"      or, when nothing around it tells them apart, that it needs an .id
 * "" if its line alone means it. */
void        bare__seen_hint(const BareSeenList *l, int i, char *out, size_t size);
/* A target can mean it. Not so the plain boxes that only a list of all elements has. */
bool        bare__seen_listed(const BareSeen *s);
/* The shortest target for it: #rows, or list "Rows". */
void        bare__seen_short(const BareSeen *s, char *out, size_t size);
/* A slider's number as it is printed. false: it has none. */
bool        bare__seen_number(const BareSeen *s, char *out, size_t size);
/* What t may have been meant for when it found nothing, or something else (but, -1: none): the one with its very ID, then those of the same
 * name and another role, then those of its role with the nearest name or ID. Returns how many, at most max. */
#define BARE_NEAR 3
int         bare__near(const BareSeenList *l, const BareTarget *t, int but, int *out, int max);
const char *bare__role_name(BareRole r);            /* "list-item"; "box" for 0 */
BareRole    bare__role_from(const char *name);      /* the reverse; 0 = unknown, also for "box" */
