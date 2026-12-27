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
int         bare__find(const BareSeenList *l, const BareTarget *t, int *out, int max);
/* One line, without a line break. indent: two spaces for each listed ancestor. A line that doesn't fit ends in "...". */
void        bare__seen_print(const BareSeenList *l, int i, bool indent, char *out, size_t size);
const char *bare__role_name(BareRole r);            /* "list-item"; "box" for 0 */
BareRole    bare__role_from(const char *name);      /* the reverse; 0 = unknown, also for "box" */
