#include "alike.h"
#include "meanings.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

/* ---- words ------------------------------------------------------------------ */

#define WORD 32
#define WORDS 8

static bool in_list(const char *list, const char *word) { return bare_find_word(list, word) != NULL; }
static bool capitals(const char *name) { return !strncmp(name, "BARE_", 5); }
static const char *without_prefix(const char *name) { return !strncmp(name, "bare_", 5) || capitals(name) ? name + 5 : name; }

static void flat(const char *name, char *to, size_t cap) {   /* without _ and capitals */
    size_t n = 0;
    for (; *name && n + 1 < cap; name++) if (*name != '_') to[n++] = (char)tolower((unsigned char)*name);
    to[n] = 0;
}

/* The words of font_size, fontSize and BARE_FONT_SIZE, without bare, in small letters. */
static int split(const char *name, char to[WORDS][WORD]) {
    static const char *const spelt[][2] = { { "colour", "color" }, { "centre", "center" }, { "grey", "gray" } };
    int count = 0;
    bool all_capitals = capitals(name);
    for (name = without_prefix(name); *name && count < WORDS; count++) {
        size_t n = 0;
        while (*name == '_') name++;
        for (; *name && *name != '_' && n + 1 < WORD; name++) {
            if (n && !all_capitals && isupper((unsigned char)*name) && !isupper((unsigned char)name[-1])) break;
            to[count][n++] = (char)tolower((unsigned char)*name);
        }
        while (n + 1 == WORD && *name && *name != '_') name++;
        to[count][n] = 0;
        if (!n) break;
        for (int i = 0; i < 3; i++) if (!strcmp(to[count], spelt[i][0])) strcpy(to[count], spelt[i][1]);
    }
    return count;
}

/* All of its words are in the list, and one of them is in `must`. */
static bool only_of(char w[WORDS][WORD], int count, const char *list, const char *must) {
    bool one = false;
    for (int i = 0; i < count; i++) {
        if (in_list(must, w[i])) one = true;
        else if (!in_list(list, w[i])) return false;
    }
    return one;
}

/* How many letters must change (Levenshtein), where two that changed places are one. */
static int distance(const char *a, const char *b) {
    int rows[3][64], n = (int)strlen(b);   /* this row, the last, and the one before it */
    if (n > 63) return 64;
    int *last2 = rows[0], *last = rows[1], *row = rows[2];
    for (int k = 0; k <= n; k++) last[k] = last2[k] = k;
    for (int i = 1; a[i - 1]; i++) {
        row[0] = i;
        for (int k = 1; k <= n; k++) {
            int least = last[k - 1] + (a[i - 1] != b[k - 1]);
            if (last[k] + 1 < least) least = last[k] + 1;
            if (row[k - 1] + 1 < least) least = row[k - 1] + 1;
            if (i > 1 && k > 1 && a[i - 1] == b[k - 2] && a[i - 2] == b[k - 1] && last2[k - 2] + 1 < least) least = last2[k - 2] + 1;
            row[k] = least;
        }
        int *free_row = last2;
        last2 = last, last = row, row = free_row;
    }
    return last[n];
}

/* A slip of the fingers: `a` was typed for b. Nobody mistypes the first letter (zorder isn't border), another digit is another key, and another
 * last letter is another word: window_closed asks, and window_close does. */
static bool is_slip(const char *a, const char *b) {
    size_t n = strlen(a), m = strlen(b);
    return (n < m || strncmp(a, b, n - 1)) && *a == *b && n >= 5 && m >= 5 && !strpbrk(a, "0123456789") && !strpbrk(b, "0123456789") && distance(a, b) == 1;
}

static bool same_word(const char *a, const char *b) {   /* press and pressed, title and subtitle; not wrap and nowrap */
    size_t n = strlen(a), m = strlen(b), less = n < m ? n : m, more = n < m ? m : n;
    const char *small = n < m ? a : b, *large = n < m ? b : a;
    if (!strcmp(a, b)) return true;
    if (less < 4) return false;
    if (more - less > 1 && more - less <= 3 && !strcmp(large + more - less, small)) return strncmp(large, "no", 2) && strncmp(large, "un", 2) && strncmp(large, "dis", 3);
    return (!strncmp(a, b, less) && more - less <= 3) || is_slip(a, b);
}

/* How alike two names are, from 0 to 1, and a little more for a better spelling. `a` is what was asked for: a word of it that b hasn't got may
 * be the one that matters (delta_time isn't time), so then the rest has to fit well. */
static float likeness(const char *a, const char *b) {
    char x[WORDS][WORD], y[WORDS][WORD], p[64], q[64];
    int n = split(a, x), m = split(b, y), common = 0;
    bool taken[WORDS] = { false };
    for (int i = 0; i < n; i++)
        for (int k = 0; k < m; k++) if (!taken[k] && same_word(x[i], y[k])) { taken[k] = true, common++; break; }
    flat(without_prefix(a), p, sizeof p), flat(without_prefix(b), q, sizeof q);
    size_t longest = strlen(p) > strlen(q) ? strlen(p) : strlen(q);
    float spelling = longest ? 1 - (float)distance(p, q) / (float)longest : 0, in_words = n + m ? 2.0f * (float)common / (float)(n + m) : 0;
    if (common < n && in_words < 0.75f) in_words = 0;
    if (is_slip(p, q)) in_words = 1;
    return in_words ? in_words + spelling * 0.01f : 0;
}

/* ---- answers ---------------------------------------------------------------- */

/* Every .field, bare_name and BARE_NAME in it is in bare.h. */
static bool real(const BareNames *n, const char *note) {
    for (const char *p = note; *p; p++) {
        const char *end = p + (*p == '.');
        bool name = !strncmp(p, "bare_", 5) || !strncmp(p, "BARE_", 5), field = *p == '.' && bare_is_word(p[1]);
        if ((!name && !field) || (p > note && bare_is_word(p[-1]))) continue;
        while (bare_is_word(*end)) end++;
        const char *word = bare_piece(p + field, end);
        bool there = name && bare_names_find(n, word);
        for (int i = 0; field && !there && i < n->struct_count; i++) there = bare_names_field(&n->structs[i], word) != NULL;
        if (!there) return false;
        p = end - 1;
    }
    return true;
}

static const char *if_real(const BareNames *n, const char *note) { return real(n, note) ? note : NULL; }

static const char *joined(const char *a, const char *b) {
    char all[400];
    snprintf(all, sizeof all, "%s%s", a, b);
    return bare_piece(all, all + strlen(all));
}

static const char *use(const BareName *c) { return c ? joined("use ", c->form) : NULL; }

/* ---- fields ----------------------------------------------------------------- */

static const char *same_field(const BareStruct *s, const char *key, bool slip) {
    const char *found = NULL;
    for (int i = 0; i < s->count; i++) {   /* fontSize for font_size */
        char own[64];
        flat(s->fields[i].name, own, sizeof own);
        if (slip ? !is_slip(key, own) : strcmp(own, key) != 0) continue;
        if (found) return NULL;            /* two are as near: which is it? */
        found = s->fields[i].name;
    }
    return found;
}

const char *bare_alike_field(const BareStruct *s, const char *field) {
    char key[64];
    flat(field, key, sizeof key);
    const char *same = same_field(s, key, false);
    for (size_t i = 0; !same && i < sizeof fields / sizeof fields[0]; i++)
        if (in_list(fields[i].kinds, s->name) && in_list(fields[i].words, key) && bare_names_field(s, fields[i].name)) same = fields[i].name;
    return same ? same : same_field(s, key, true);
}

const char *bare_alike_field_note(const BareNames *n, const BareStruct *s, const char *field) {
    char key[64];
    flat(field, key, sizeof key);
    if (same_field(s, key, false)) return NULL;
    for (size_t i = 0; i < sizeof field_notes / sizeof field_notes[0]; i++)
        if (in_list(field_notes[i].kinds, s->name) && in_list(field_notes[i].words, key)) return if_real(n, field_notes[i].note);
    return NULL;
}

int bare_alike_fields(const BareStruct *s, const char *field, const char *to[], int cap) {
    float score[8];
    int count = 0;
    if (cap > 8) cap = 8;
    for (int i = 0; i < s->count; i++) {
        const char *name = s->fields[i].name;
        float x = name[strlen(name) - 1] == '_' ? 0 : likeness(field, name);
        int at = count;
        if (x < 0.5f) continue;
        while (at && score[at - 1] < x) at--;
        if (at >= cap) continue;
        if (count < cap) count++;
        for (int k = count - 1; k > at; k--) score[k] = score[k - 1], to[k] = to[k - 1];
        score[at] = x, to[at] = name;
    }
    return count;
}

/* ---- names ------------------------------------------------------------------- */

typedef enum { FLAT, SAME_WORDS, SLIP } Way;

static bool same_words(const char *a, const char *b) {   /* load_image and image_load */
    char x[WORDS][WORD], y[WORDS][WORD];
    int n = split(a, x), m = split(b, y), common = 0;
    for (int i = 0; n == m && i < n; i++)
        for (int k = 0; k < m; k++) if (!strcmp(x[i], y[k])) { y[k][0] = 0, common++; break; }
    return n > 1 && common == n;
}

/* bare_rgb is BARE_RGB, but BARE_TITLE may be meant as a constant, and bare_title is a call: there it is only alike. */
static const BareName *same_name(const BareNames *n, const char *name, Way way) {
    const BareName *found = NULL;
    char key[64], own[64];
    flat(name + 5, key, sizeof key);
    for (int small = 1; small >= 0 && !found; small--)
        for (int i = 0; i < n->name_count; i++) {
            const BareName *c = &n->names[i];
            if (c->internal || capitals(c->name) == (small == 1) || (small && capitals(name)) || (!small && way != FLAT && !capitals(name))) continue;
            if (!small && !capitals(name) && !strchr(c->form, '(')) continue;   /* bare_end() isn't BARE_END */
            flat(c->name + 5, own, sizeof own);
            if (way == FLAT ? strcmp(own, key) != 0 : way == SLIP ? !is_slip(key, own) : !same_words(name, c->name)) continue;
            if (found) return NULL;
            found = c;
        }
    return found;
}

static const char *say(const BareNames *n, const char *text) {
    return strchr(text, ' ') ? if_real(n, text) : use(bare_names_find(n, text));
}

static bool begins(const char *name, const char *with) { return !strncmp(name, with, strlen(with)); }

/* BARE_ALIGN_RIGHT is BARE_END, and never the anchor BARE_RIGHT. */
static const char *align_name(const BareNames *n, char w[WORDS][WORD], int count) {
    char rest[WORDS * WORD] = "";
    bool sure = false, text = false;
    for (int i = 0; i < count; i++) {
        sure = sure || in_list(align_sure, w[i]), text = text || !strcmp(w[i], "text");
        if (!in_list(align_about, w[i])) strcat(rest, w[i]);
    }
    if (!sure) return NULL;
    for (size_t i = 0; i < sizeof aligns / sizeof aligns[0]; i++)
        if (in_list(aligns[i].words, rest)) {
            const char *answer = joined("use ", aligns[i].name);
            return if_real(n, aligns[i].side && !text ? joined(answer, align_side) : answer);
        }
    return if_real(n, align_all);
}

/* bare_is_hovered, bare_clicked: the answer is in what a call gives back. */
static const char *answer_name(const BareNames *n, char w[WORDS][WORD], int count) {
    const char *answer = NULL;
    for (int i = 0; i < count; i++) {
        if (in_list(answer_words, w[i])) continue;
        if (answer || (answer = bare_alike_answer(n, w[i])) == NULL) return NULL;
    }
    if (!answer) return NULL;
    char note[200];
    snprintf(note, sizeof note, "ask what a call gives back, as in if (%s(...).%s) { ... }",
             in_list("changed submitted focused", answer) ? "bare_input" : "bare_button", answer);
    return if_real(n, bare_piece(note, note + strlen(note)));
}

const char *bare_alike_name(const BareNames *n, const char *name) {
    char w[WORDS][WORD], key[64];
    int count = split(name, w);
    bool constant = capitals(name);
    const BareName *same = same_name(n, name, FLAT);
    const char *found = NULL;
    if (same) return use(same);
    flat(name + 5, key, sizeof key);
    for (size_t i = 0; !constant && i < sizeof calls / sizeof calls[0]; i++) if (in_list(calls[i].words, key)) return say(n, calls[i].say);
    for (size_t i = 0; constant && i < sizeof constants / sizeof constants[0]; i++)
        if (in_list(constants[i].words, key)) return say(n, constants[i].say);
    for (int i = 0; i < count; i++) if (in_list(events, w[i])) return if_real(n, event_note);
    if (constant && (found = align_name(n, w, count)) != NULL) return found;
    if (only_of(w, count, colour_words, colours)) return if_real(n, colour_note);
    if ((same = same_name(n, name, SAME_WORDS)) != NULL) return use(same);
    if (constant) return NULL;   /* a slip isn't sure here: one letter off, KEY_EIGHT is KEY_RIGHT */
    if ((same = same_name(n, name, SLIP)) != NULL) return use(same);
    if (only_of(w, count, frame_words, frame_does)) return if_real(n, frame_note);
    for (size_t i = 0; count == 2 && i < sizeof brackets / sizeof brackets[0]; i++)
        if ((in_list(bracket_words, w[0]) && in_list(brackets[i].words, w[1])) || (in_list(bracket_words, w[1]) && in_list(brackets[i].words, w[0])))
            return if_real(n, brackets[i].note);
    if ((found = answer_name(n, w, count)) != NULL) return found;
    const char *field = same_field(bare_names_struct(n, "BareBox"), key, false);   /* bare_padding(16) */
    if (!field || in_list("id x y label style", field)) return NULL;
    return joined("it is a field: bare_box(.", joined(field, " = ...)"));
}

static bool of_family(const BareName *c, const char *first) {   /* first: "key" for BARE_KEY_... */
    char w[WORDS][WORD];
    return !c->internal && capitals(c->name) && split(c->name, w) && !strcmp(w[0], first);
}

int bare_alike_names(const BareNames *n, const char *name, const BareName *to[], int cap) {
    float score[16];
    char w[WORDS][WORD];
    int count = 0, family = 0, asked = split(name, w);
    if (cap > 16) cap = 16;
    for (int i = 0; asked && capitals(name) && i < n->name_count; i++) family += of_family(&n->names[i], w[0]);
    for (int i = 0; i < n->name_count; i++) {
        const BareName *c = &n->names[i];
        bool other = capitals(name) && (family ? !of_family(c, w[0]) : (of_family(c, "key") && !strstr(name, "KEY")) || of_family(c, "edit") || of_family(c, "role") || of_family(c, "max"));
        /* A document's own calls are for who asks for them. */
        other = other || strstr(c->name, "_NONE") || (begins(c->name, "bare_doc_") && !strstr(name, "doc")) || (begins(c->name, "bare_edit") && !strstr(name, "edit"));
        float x = c->internal || other || capitals(c->name) != capitals(name) ? 0 : likeness(name, c->name);
        if (family && family <= 12 && !other) x += 1;   /* so few that all of them are the choice */
        int at = count;
        if (x < 0.5f) continue;
        while (at && score[at - 1] < x) at--;
        if (at >= cap) continue;
        if (count < cap) count++;
        for (int k = count - 1; k > at; k--) score[k] = score[k - 1], to[k] = to[k - 1];
        score[at] = x, to[at] = c;
    }
    return count;
}

const char *bare_alike_foreign(const BareNames *n, const char *name, bool imgui, bool *unsure) {
    *unsure = false;
    for (size_t i = 0; i < sizeof foreign / sizeof foreign[0]; i++) {
        if ((foreign[i].of == IMGUI) != imgui || !in_list(foreign[i].words, name)) continue;
        *unsure = foreign[i].of == WINDOWS_TOO;
        return real(n, foreign[i].note) ? foreign[i].note : "";
    }
    return imgui ? "" : NULL;   /* whatever follows ImGui:: is ImGui's */
}

/* ---- calls and answers -------------------------------------------------------- */

bool bare_alike_event(const char *field) {
    char key[64];
    flat(field, key, sizeof key);
    return in_list("callback handler action command func function onclick onpress ontap onactivate", key);
}

bool bare_alike_argument(const char *field) {
    char key[64];
    flat(field, key, sizeof key);
    return in_list("text title content caption value min max low high lo hi checked ischecked buffer buf selected isselected maxlength capacity", key);
}

const char *bare_alike_answer(const BareNames *n, const char *word) {
    char key[64], own[64];
    const BareStruct *s = bare_names_struct(n, "BareState");
    flat(word, key, sizeof key);
    bool on = !strncmp(key, "on", 2);
    const char *stem = on || !strncmp(key, "is", 2) ? key + 2 : key;
    if (on && in_list("press tap", stem)) stem = "click";   /* React Native's onPress comes once; .pressed is true as long as it is held */
    for (int i = 0; s && *stem && i < s->count; i++) {
        flat(s->fields[i].name, own, sizeof own);
        size_t m = strlen(stem);
        if (!strncmp(own, stem, m) && !strcmp(s->fields[i].type, "bool") && (!own[m] || !strcmp(own + m, "ed") || !strcmp(own + m, "d") ||
                                                                             !strcmp(own + m, "ted")))
            return s->fields[i].name;
    }
    return NULL;
}

const char *bare_alike_header(const char *name, bool call) {
    for (size_t i = 0; i < sizeof standard / sizeof standard[0]; i++)
        if (in_list(call ? standard[i].functions : standard[i].values, name)) return standard[i].header;
    return NULL;
}
