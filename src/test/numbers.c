#include "numbers.h"
#include "../backend/headless/headless.h"
#include "../core/internal.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define TEXTS 64     /* more of the same words are the rows of a list */
#define JUMP  20     /* so much more in the 5 seconds that a check lets pass: it goes by the time */

typedef struct Text {
    void  *window;
    BareId id;
    char   name[128];
    bool   early;             /* it changed before the script did anything */
    int    moved;             /* while the running check let virtual time pass: the frames in which it changed */
    double by;                /* and the last step */
    /* since the last command that acts */
    int    changed, unasked;  /* the frames in which it did; those of them that only the test wanted */
    double least, most;       /* the steps in frames without input */
    double pace;              /* the first of them, of the number that changed alone: least and most are of all digits together */
    bool   uneven;            /* another one was different */
} Text;

static struct {
    Text text[TEXTS];
    int  count;
    char word[24];            /* of the last command that acted, "": none did, or there was a wait since */
    bool acted;               /* there was one */
    bool woke;                /* since then the app has asked for a frame: bare_every, bare_wake_in, bare_wake */
    int  wakes;               /* bare__headless_wakes, as last seen */
    bool input, unasked, busy;   /* of the last frame. busy: it was due at once */
    double check_at;          /* the virtual time when the last check began */
    bool real;                /* it waits in real time now, and there time() goes on too */
    int  came;                /* the frames that the app asked for since then, when a clock would have moved */
} n;

static bool is_digit(char c) { return c >= '0' && c <= '9'; }

/* The start of a number: its first digit, or a minus before it that joins no two things, as the ones of 2026-12-29 do. */
static bool starts_number(const char *s, const char *at) {
    if (*at != '-') return is_digit(*at);
    char before = at > s ? at[-1] : ' ';
    return is_digit(at[1]) && !is_digit(before) && !(before >= 'a' && before <= 'z') && !(before >= 'A' && before <= 'Z') && (unsigned char)before < 0x80;
}

static const char *after_number(const char *at) {
    if (*at == '-') at++;
    while (is_digit(*at)) at++;
    return at;
}

bool bare__same_but_digits(const char *a, const char *b) {
    while (*a || *b) {
        if (is_digit(*a) && is_digit(*b)) a = after_number(a), b = after_number(b);
        else if (*a++ != *b++) return false;
    }
    return true;
}

bool bare__same_but_numbers(const char *a, const char *b) {
    const char *from_a = a, *from_b = b;
    while (*a || *b) {
        if (starts_number(from_a, a) && starts_number(from_b, b)) a = after_number(a), b = after_number(b);
        else if (*a++ != *b++) return false;
    }
    return true;
}

void bare__numbers_begin(const BareCommand *c) {
    BareCommandKind k = c->kind;
    n.check_at = bare__headless_clock();
    n.real = false;
    n.came = 0;
    for (int i = 0; i < n.count; i++) n.text[i].moved = 0;
    if (k == BARE_CMD_EXPECT || k == BARE_CMD_EXPECT_EXIT || k == BARE_CMD_SHOT || k == BARE_CMD_TREE || k == BARE_CMD_WINDOW || k == BARE_CMD_ANSWER) return;
    snprintf(n.word, sizeof n.word, "%.*s", k == BARE_CMD_WAIT ? 0 : (int)strcspn(c->source, " \t"), c->source);
    n.acted = n.acted || k != BARE_CMD_WAIT;
    n.woke = false;
    for (int i = 0; i < n.count; i++) n.text[i].changed = n.text[i].unasked = 0, n.text[i].least = n.text[i].most = 0;
}

/* All digits as one number: 0:09 and 0:10 are one step apart. Its sign is that of the first. */
static double number_of(const char *s) {
    const char *first = s;
    while (*first && !starts_number(s, first)) first++;
    double v = 0;
    for (const char *c = first; *c; c++) if (is_digit(*c)) v = v * 10 + (*c - '0');
    return *first == '-' ? -v : v;
}

/* How much more the first number is in a that isn't the same in b. */
static double beyond(const char *a, const char *b) {
    const char *from_a = a, *from_b = b;
    while (*a && *b) {
        if (!starts_number(from_a, a) || !starts_number(from_b, b)) { a++, b++; continue; }
        const char *end_a = after_number(a), *end_b = after_number(b);
        double x = 0, y = 0;
        for (const char *c = a; c < end_a; c++) if (is_digit(*c)) x = x * 10 + (*c - '0');
        for (const char *c = b; c < end_b; c++) if (is_digit(*c)) y = y * 10 + (*c - '0');
        double by = (*a == '-' ? -x : x) - (*b == '-' ? -y : y);
        if (by != 0) return by;
        a = end_a, b = end_b;
    }
    return 0;
}

static void see(void *window, const BareSeen *s) {
    Text *t = n.text, *end = n.text + n.count;
    while (t < end && (t->window != window || t->id != s->id)) t++;
    char name[sizeof t->name];
    snprintf(name, sizeof name, "%s", s->name);
    if (t == end) {
        if (n.count == TEXTS) return;
        *t = (Text){ .window = window, .id = s->id };
        n.count++;
    } else if (strcmp(t->name, name) && bare__same_but_numbers(t->name, name)) {
        double step = number_of(name) - number_of(t->name);
        t->changed++;
        if (!n.real) t->moved++, t->by = step;
        if (!n.input && !n.acted) t->early = true;
        if (!n.input) {
            double pace = beyond(name, t->name);
            t->unasked += n.unasked;
            if (t->pace == 0) t->pace = pace;
            t->uneven = t->uneven || pace != t->pace;
            if (t->least == 0 || fabs(step) < fabs(t->least)) t->least = step;
            if (fabs(step) > fabs(t->most)) t->most = step;
        }
    }
    memcpy(t->name, name, sizeof name);
}

/* A check from `from` on asks for this text, or for one with another number. */
static bool is_asked(const BareScript *s, int from, const char *name) {
    for (int i = from; i < s->count; i++) {
        const BareTarget *t = &s->at[i].target;
        if (s->at[i].kind == BARE_CMD_EXPECT && t->role == BARE_ROLE_TEXT && t->has_name && bare__same_but_numbers(t->name, name)) return true;
    }
    return false;
}

static bool has_digit(const char *s) { return strcspn(s, "0123456789") < strlen(s); }

void bare__numbers_look(const BareScript *s, int from) {
    bool any = false;
    for (int i = from; i < s->count; i++) any = any || (s->at[i].kind == BARE_CMD_EXPECT && s->at[i].target.role == BARE_ROLE_TEXT && has_digit(s->at[i].target.name));
    if (!any) return;
    void *w;
    for (int i = 0; (w = bare__headless_window(i)) != NULL; i++) {
        BareContext *ctx = bare__window_ctx(w);
        if (!ctx || !bare__headless_shown(w)) continue;
        n.woke = n.woke || ctx->app_waits;
        ctx->app_waits = false;
        BareSeenList l = bare__inspect(ctx, false);
        for (int j = 0; j < l.count; j++) {
            const BareSeen *e = &l.at[j];
            if (e->role == BARE_ROLE_TEXT && e->name && has_digit(e->name) && is_asked(s, from, e->name)) see(w, e);
        }
    }
    int wakes = bare__headless_wakes();
    n.woke = n.woke || wakes != n.wakes;
    n.wakes = wakes;
    if (!n.real && !n.input && !n.unasked && (n.woke || n.busy) && bare__headless_clock() >= n.check_at + 1) n.came++;
}

void bare__numbers_real(void) { n.real = true; }

void bare__numbers_drew(double wait, double passed, bool input) {
    n.input = input;
    n.busy = wait == 0;
    n.unasked = !input && (wait < 0 || passed < wait - 1e-6);   /* or before the time that the app asked for */
}

/* What was clicked once is counted in every frame: also in those that nobody but the test wanted, and when the app has long come to rest. Or
 * it was so from the start, before the script did anything.
 * A clock does that too, but goes by the time, and in an app that wakes itself it may be anything. From the start on it can also be a progress
 * that has yet to get there, or dice: a count takes equal steps, and has gone past the wanted number. */
static bool ran_away(const Text *t, const char *wanted) {
    if (n.woke || t->unasked < 2 || (n.acted ? !n.word[0] || t->early : !t->early || t->changed < 3)) return false;
    if (!n.acted && (t->uneven || beyond(t->name, wanted) * t->pace <= 0)) return false;
    bool by_time = (t->least > 0) == (t->most > 0) && fabs(t->most) >= JUMP * fabs(t->least);
    return !by_time;
}

const char *bare__numbers_ran_away(void *window, const BareSeen *s, const char *wanted) {
    static char line[BARE_SEEN_LINE + 300], name[BARE_SEEN_LINE];
    const Text *t = n.text, *end = n.text + n.count;
    while (t < end && (t->window != window || t->id != s->id)) t++;
    if (t == end || !ran_away(t, wanted)) return NULL;
    bare__quote(s->name, name, sizeof name);
    if (n.acted)
        snprintf(line, sizeof line, "%s changed in %d frames after one %s: what happens once belongs in the if (...clicked), not in the loop", name,
                 t->changed, n.word);
    else
        snprintf(line, sizeof line, "%s changed in %d frames without any input: what is counted in the loop is counted again in every frame, so give "
                 "it its first value inside the loop, before the counting, as in count = 0;", name, t->changed);
    return line;
}

const char *bare__numbers_hint(void *window, const BareSeen *s, bool slept) {
    const Text *t = n.text, *end = n.text + n.count;
    while (t < end && (t->window != window || t->id != s->id)) t++;
    if (slept)
        return "only the numbers differ. The number may be worked out wrong; if time should change it, call bare_every(1) in each frame, as the "
               "app slept while this waited";
    /* The real second may have ended just then: one step, where a clock would have made several. */
    if (n.came && t < end && (!t->moved || (t->moved == 1 && fabs(t->by) == 1 && n.came >= 4)))
        return "only the numbers differ, and frames came. The number may be worked out wrong; if it is a clock, time() and clock() stand still in a "
               "test: use bare_time()";
    return NULL;
}
