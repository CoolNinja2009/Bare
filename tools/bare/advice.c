#include "advice.h"
#include "alike.h"
#include "around.h"
#include "errors.h"
#include "mixup.h"
#include "names.h"
#include "source.h"
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#define HINTS 3
#define HEADERS 8   /* as many as alike.c knows */
#define ERRORS 200   /* what is behind more is not looked at: each can cost a search of the whole source */
#define READ 5000    /* with those that only repeat what has its hint, which cost nothing */
#define MOST 25      /* names in a list that isn't the whole struct */
#define WHOLE 30     /* a struct with no more than this is said whole */

typedef struct Hint { char text[1600]; } Hint;

typedef struct Advice {
    BareNames names;
    BareSource source;
    bool has_source;
    Hint said[HINTS];
    BareError about[HINTS];
    int count;
    const char *listed[HINTS];   /* the structs whose names stand in an earlier hint */
    int listed_count;
    const char *places[HINTS], *place;   /* the calls that a hint of a row around a text was about, and that of the hint in the making */
    const char *noted;           /* the last answer about a name: once is enough for all of BARE_EVENT_... */
    const char *headers[HEADERS], *header_users[HEADERS], *header_file;   /* the headers of C that are missing, and a name out of each */
    int header_count, header_line;
} Advice;

static void add(Hint *h, const char *format, ...) {
    size_t n = strlen(h->text);
    va_list args;
    va_start(args, format);
    vsnprintf(h->text + n, sizeof h->text - n, format, args);
    va_end(args);
}

/* "const struct BareBox *" is about BareBox. */
static const char *base(const char *type) {
    static const char *const words[] = { "const ", "volatile ", "struct " };
    for (int i = 0; i < 3; i++) if (!strncmp(type, words[i], strlen(words[i]))) type += strlen(words[i]), i = -1;
    return bare_piece(type, type + strcspn(type, "*["));
}

static bool is_block(const Advice *a, const char *call) {   /* bare_row and the like, which give nothing back */
    const BareName *n = call ? bare_names_find(&a->names, call) : NULL;
    return n && strstr(n->form, "{ }");
}

/* ---- a member that isn't there ---------------------------------------------- */

/* The list of a struct's names, `first` in front. */
static void add_list(Advice *a, Hint *h, const BareStruct *s, const char *const first[], int first_count) {
    for (int i = 0; i < a->listed_count; i++) {
        if (strcmp(a->listed[i], s->name)) continue;
        if (h->text[strlen(h->text) - 1] == '"') add(h, " either");
        return;
    }
    if (a->listed_count < HINTS) a->listed[a->listed_count++] = s->name;
    add(h, ". It has: ");
    if (!strcmp(s->name, "BareTheme")) {   /* what a name is good for depends on its type */
        static const char *const kinds[][2] = { { "BareColor", "colours: .color = bare_theme()->muted" }, { "BareBox", "box styles: .style of a box or a button" },
                                                { "BareTextStyle", "text styles: .style of bare_text" } };
        for (int k = 0; k < 3; k++) {
            for (int i = 0; i < s->count; i++) if (!strcmp(s->fields[i].type, kinds[k][0])) add(h, "%s ", s->fields[i].name);
            add(h, "(%s)%s", kinds[k][1], k < 2 ? "; " : "");
        }
        return;
    }
    /* BareBox has more than anyone reads. These are what most apps need, and each is only said if the struct has it. */
    static const char *const useful[] = { "style", "width", "height", "gap", "padding", "pad", "align", "justify", "scroll", "color", "text_color",
                                          "border", "border_color", "radius", "shadow", "opacity", "image", "hover", "press", "disabled",
                                          "label", "id", "max_width", "position", "cursor", "animate" };
    const char *names[WHOLE];
    int most = s->count <= WHOLE ? WHOLE : MOST;
    int count = 0;
    for (int from = 0; from < 3; from++) {
        int n = from == 0 ? first_count : from == 1 ? (int)(sizeof useful / sizeof useful[0]) : s->count;
        if (from == 1 && most == WHOLE) continue;
        if (from == 2 && most == MOST && count > MOST / 2) continue;
        for (int i = 0; i < n && count < most; i++) {
            const char *name = from == 0 ? first[i] : from == 1 ? useful[i] : s->fields[i].name;
            bool twice = !bare_names_field(s, name) || name[strlen(name) - 1] == '_';
            for (int k = 0; k < count; k++) twice = twice || !strcmp(names[k], name);
            if (!twice) names[count++] = name;
        }
    }
    for (int i = 0; i < count; i++) add(h, "%s%s", i ? " " : "", names[i]);
    if (count < s->count - 1) add(h, " ...");
}

/* on_click and clicked are no fields: a call gives the answer back. */
static bool add_answer(const Advice *a, Hint *h, const BareStruct *s, const char *call, const char *member) {
    const BareStruct *state = bare_names_struct(&a->names, "BareState");
    const char *answer = bare_names_field(state, member) ? member : bare_alike_answer(&a->names, member);
    if (!answer && !bare_alike_event(member)) return false;
    if (call && !strcmp(call, "bare_span")) return false;   /* it gives nothing back */
    if (!strcmp(s->name, "BareTextStyle") && bare_names_field(bare_names_struct(&a->names, "BareBox"), member)) return false;   /* .hover: a row's look */
    bool input = !strcmp(s->name, "BareInput");
    if (!answer) answer = input ? "changed" : "clicked";
    if (!call || !strcmp(s->name, "BareTextStyle")) call = input ? "bare_input" : "bare_button";
    const char *returns = bare_names_returns(&a->names, call);
    if (is_block(a, call) && bare_names_find(&a->names, "bare_this"))
        add(h, ": it is no field, but an answer. In its { }: if (bare_this().%s) { ... }", answer);
    else if (returns && !strcmp(returns, "bool"))
        add(h, ": it is no field, but what the call gives back: if (%s(...)) { ... }", call);
    else if (strstr("changed submitted", answer) && strcmp(call, "bare_input"))
        return false;
    else if (returns && !strcmp(returns, "BareState"))
        add(h, ": it is no field, but an answer that the call gives back: if (%s(...).%s) { ... }", call, answer);
    else return false;
    return true;
}

/* It has the name in another struct: a text has no padding, a button no font size. The rest of the call must outlive the repair. */
static bool add_other(const Advice *a, Hint *h, const BareStruct *s, const char *call, const char *member, const BareAround *around) {
    static const char *const others[][3] = { { "BareTextStyle", "BareBox", "" }, { "BareInput", "BareBox", "" }, { "BareBox", "BareTextStyle", "bare_text" },
                                             { "BareBox", "BareInput", "bare_input" } };
    for (int i = 0; i < 4; i++) {
        const BareStruct *other = strcmp(s->name, others[i][0]) ? NULL : bare_names_struct(&a->names, others[i][1]);
        const char *name = other ? bare_alike_field(other, member) : NULL;
        const char *note = other && !name ? bare_alike_field_note(&a->names, other, member) : NULL;
        if (note && i == 2 && !strncmp(note, "leave it out", 12)) continue;   /* a text can't have it either */
        bool inside = i == 2 && is_block(a, call);   /* there can be a text in its { } */
        if (!i && (note || name) && call && !strcmp(call, "bare_span")) {   /* a row would end the paragraph */
            add(h, ": leave it out, a span flows with its paragraph");
            return true;
        }
        if (note && !i) add(h, ": that is for a row around the text: %s", note);
        else if (note && inside) add(h, ": that is for the bare_text in its { }: %s", note);
        else if (note && i > 1) add(h, ": leave it out: only %s has that", others[i][2]);
        if (note && i != 1) return true;
        if (!name) continue;
        if (inside) add(h, ": take it out, and give the bare_text in its { } .%s", name);
        else if (i > 1) add(h, ": leave it out: only %s has .%s", others[i][2], name);
        else if (i && !strstr("color border border_color radius padding pad shadow opacity min_width max_width", name)) continue;
        else if (i) add(h, ": that is its box: .style = &(BareBox){ .style = &bare_theme()->input, .%s = ... }", name);
        else add(h, ": take %s out, and put bare_row(%s) { } around %s%s. Nothing else changes", around->out, around->fields, around->variable ? "the " : "this ",
                 around->variable ? "bare_text that uses it" : call);
        return true;
    }
    return false;
}

/* "... if (shown) { ... }", with what the app gave: .hidden = done: if (!done) { ... } */
static void add_note(const Advice *a, Hint *h, const BareError *e, const char *note) {
    const char *test = strstr(note, "if (shown)");
    if (!test) {
        add(h, ": %s", note);
        return;
    }
    bool hidden = strstr(e->a, "idden") != NULL;
    const char *value = a->has_source ? bare_around_value(&a->source, e) : NULL;
    bool plain = !value || !value[strcspn(value, " &|<>=?+-*/!")];
    add(h, ": %.*sif (%s%s%s%s)%s", (int)(test - note), note, hidden ? "!" : "", hidden && !plain ? "(" : "", value ? value : hidden ? "hidden" : "shown",
        hidden && !plain ? ")" : "", test + 10);
}

static bool advise_member(Advice *a, const BareError *e, Hint *h, int *line) {
    const BareStruct *s = bare_names_struct(&a->names, base(e->b));
    if (!s || bare_names_field(s, e->a)) return false;
    bool answer = !strcmp(s->name, "BareState");
    const char *call = a->has_source ? bare_source_around(&a->source, e->a, s->name, line) : NULL, *first[4];
    const char *note = bare_alike_field_note(&a->names, s, e->a);
    const char *meant = note ? NULL : answer ? bare_alike_answer(&a->names, e->a) : bare_alike_field(s, e->a);
    if (!call) call = !strcmp(s->name, "BareTextStyle") ? "bare_text" : !strcmp(s->name, "BareInput") ? "bare_input" : NULL;
    const BareName *form = call ? bare_names_find(&a->names, call) : NULL;
    bool options = strstr("BareBox BareTextStyle BareInput", s->name) != NULL;
    int count = 0;
    char group[600];
    bool letters = meant && call && strcmp(call, "bare_span") && (!strcmp(meant, "color") || !strcmp(meant, "animate"));   /* they follow a .hover */
    const char *row = !strcmp(s->name, "BareTextStyle") && !note && (!meant || letters) ? bare_alike_field(bare_names_struct(&a->names, "BareBox"), e->a) : NULL;
    BareAround around = { "it", "", NULL, false, false };
    if (row) around = bare_around(&a->names, a->has_source ? &a->source : NULL, e, row);
    if (letters && around.look) meant = NULL;
    else if (letters) around.place = NULL;
    for (int i = 0; i < a->count; i++) {   /* the hint had all fields of the call, and what is in them */
        if (around.place && a->places[i] == around.place) return false;
        if (a->has_source && bare_around_inside(&a->source, e, a->places[i])) return false;
    }
    a->place = around.place;
    add(h, "%s has no \"%s\"", s->name, e->a);
    if (!strcmp(s->name, "BareTheme") && a->has_source && bare_mixup_group(&a->names, &a->source, e, group, sizeof group)) {
        add(h, ": %s", group);
        return true;
    }
    if (meant) {
        add(h, ": use .%s", meant);
        first[count++] = meant;
    } else if (note) {
        const char *rgb = a->has_source && !strcmp(s->name, "BareTheme") ? strstr(note, "Write BARE_RGB(") : NULL;
        const char *write = rgb ? bare_mixup_missing(&a->names, &a->source, e, rgb + 6) : NULL;
        if (write) add(h, ": %.*s%s", (int)(rgb - note), note, write);
        else if (call && !strcmp(call, "bare_span") && strstr(note, "around")) add(h, ": leave it out, a span flows with its paragraph");
        else add_note(a, h, e, note);
    } else if (options && bare_alike_argument(e->a)) {   /* no likeness here: .text isn't .text_color */
        if (form && !is_block(a, call) && strncmp(form->form + strlen(call), "(...", 4))
            add(h, ": what comes first in the call has no name: %s", form->form);
        else if (!strcmp(e->a, "text") && bare_names_find(&a->names, "bare_text"))
            add(h, call && !strcmp(call, "bare_box") ? ": bare_box has no { }. Make it a bare_row(...) { } with all its other fields, and put its text in a bare_text(...) in the { }"
                   : call ? ": take it out, and put a bare_text(...) with it in the { } of this %s. Nothing else changes"
                          : ": take it out, and put a bare_text(...) with it in the { }. Nothing else changes", call);
    } else if (!options || (!add_answer(a, h, s, call, e->a) && !add_other(a, h, s, call, e->a, &around))) {
        count = bare_alike_fields(s, e->a, first, 4);
        for (int i = 0; i < count; i++) add(h, "%s.%s", i ? " " : ". The closest: ", first[i]);
    }
    size_t end = strlen(h->text);
    add_list(a, h, s, first, count);
    if (end && h->text[end] == '.' && (h->text[end - 1] == '}' || h->text[end - 1] == ';'))
        memmove(h->text + end, h->text + end + 1, strlen(h->text + end));   /* no "}." */
    return true;
}

/* ---- the other mistakes ------------------------------------------------------ */

static bool advise_condition(Advice *a, bool assigned, Hint *h, int *line);

static bool advise_convert(Advice *a, const BareError *e, Hint *h, int *line) {
    const char *from = base(e->a), *to = base(e->b);
    if (!strcmp(from, "BareState")) return (!strcmp(to, "bool") || !strcmp(to, "_Bool") || !strcmp(to, "int")) && advise_condition(a, true, h, line);
    if (a->has_source && bare_mixup(&a->names, &a->source, e, line, h->text, sizeof h->text)) return true;
    bool box = !strcmp(to, "BareBox"), text = !strcmp(to, "BareTextStyle"), pointer = strchr(e->a, '*') != NULL;
    if ((!box && !text) || !strchr(e->b, '*')) return false;
    if (pointer && !strcmp(from, box ? "BareTextStyle" : "BareBox")) {
        add(h, box ? "this is a style for bare_text, and a box or a button can't have it. For those: "
                   : "this is a style for a box or a button, and bare_text can't have it. For a text: ");
    } else {
        return false;
    }
    const char *choice = bare_mixup_choice(&a->names, to, "style");
    add(h, "%s", choice);
    return *choice != 0;
}

static bool advise_no_struct(Advice *a, const BareError *e, Hint *h, int *line) {
    const char *member = e->a, *call = a->has_source ? bare_source_before_dot(&a->source, &member, false, line) : NULL;
    const char *returns = call ? bare_names_returns(&a->names, call) : NULL;
    if (!returns || strcmp(returns, "bool")) return false;
    add(h, "%s(...) is itself true or false, without any fields: leave out .%s", call, member);
    return true;
}

/* bare_button(...) where a bool is wanted. */
static bool advise_condition(Advice *a, bool assigned, Hint *h, int *line) {
    static const int order[] = { 0, 1, -1, 2, -2 };
    for (int i = 0; a->has_source && i < 5; i++) {
        int at = 0;
        for (const char *call; (call = bare_source_whole(&a->source, *line + order[i], assigned, &at)) != NULL;) {
            const char *returns = bare_names_returns(&a->names, call);
            if (!returns || strcmp(returns, "BareState")) continue;
            const BareStruct *s = bare_names_struct(&a->names, "BareState");
            const char *of_it[3];
            int count = 0;
            char mark[80];
            snprintf(mark, sizeof mark, "%s:", call);   /* the comment of .submitted starts with "bare_input:" */
            for (int k = 0; k < s->count && count < 3; k++) if (!strncmp(s->fields[k].about, mark, strlen(mark))) of_it[count++] = s->fields[k].name;
            if (!count) of_it[count++] = "clicked";
            add(h, "%s(...) gives back a %s: add ", call, s->name);
            for (int k = 0; k < count; k++) add(h, "%s.%s", k ? " or " : "", of_it[k]);
            add(h, ", as in %s(...).%s", call, of_it[count - 1]);
            *line += order[i];
            return true;
        }
    }
    return false;
}

static bool advise_assign(Advice *a, Hint *h, int *line) {
    const char *member = "", *call = a->has_source ? bare_source_before_dot(&a->source, &member, true, line) : NULL;
    const char *returns = call ? bare_names_returns(&a->names, call) : NULL;
    if (!returns || strcmp(returns, "BareState") || !bare_names_field(bare_names_struct(&a->names, returns), member)) return false;
    add(h, ".%s is an answer, and nobody can set it. Keep the call, and ask for it: if (%s(...).%s) { ... }, with what it does in the { }",
        member, call, member);
    return true;
}

/* .clicked = on_start, = [&]() { ... } or = (bool)&n++: what must be repaired is that it is set, not what is on the right. */
static bool advise_put(Advice *a, const char *name, const char *start, Hint *h, int line) {
    const char *member = "", *value = "", *call = a->has_source ? bare_source_put(&a->source, &member, &value, line) : NULL;
    size_t n = name ? strlen(name) : 0;
    if (!call || (name && (strncmp(value, name, n) || bare_is_word(value[n]))) || (start && strncmp(value, start, strlen(start)))) return false;
    return advise_assign(a, h, &line);
}

/* .field = where no field can stand. The compiler says only that it expected an expression. */
static bool advise_syntax(Advice *a, const BareError *e, Hint *h) {
    if (!a->has_source) return false;
    const char *call, *field, *outer;
    for (int at = 0, index; (call = bare_source_field(&a->source, e->line, &at, &field, &index, &outer)) != NULL;) {
        const BareName *form = bare_names_find(&a->names, call);
        if (form && !strcmp(call, "bare_textf")) {
            add(h, "bare_textf(...) takes no fields");
            if (bare_names_field(bare_names_struct(&a->names, "BareTextStyle"), field)) add(h, ". Write bare_text(bare_fmt(...), .%s = ...)", field);
            return true;
        }
        if (form && !strcmp(call, "bare_fmt")) {
            const char *fields = bare_call_fields(outer);
            if (fields && bare_names_field(bare_names_struct(&a->names, fields), field)) add(h, ".%s is for %s(...): it goes behind the ) of bare_fmt(...)", field, outer);
            else add(h, "bare_fmt(...) takes no fields");
            return true;
        }
        /* bare_list_item(label, bool selected, ...): .id = can't be the second */
        const char *p = form ? strchr(form->form, '(') : NULL, *fields = p ? strstr(p, ", ...") : NULL, *first = NULL;
        for (int i = 0; fields && p < fields; i++, p += strcspn(p, ",")) if (++p, i == index) first = p;
        if (!first) continue;
        const char *missing = bare_piece(first, fields), *its = bare_piece(first, first + strcspn(first, ",")), *name = its + strlen(its);
        while (name > its && bare_is_word(name[-1])) name--;
        if (!strcmp(name, field)) {   /* bare_button(.label = "Save") */
            add(h, "write the value itself in its place, without .%s =: %s", field, form->form);
            return true;
        }
        add(h, "\"%s\" is missing before .%s: %s", missing, field, form->form);
        return true;
    }
    return advise_put(a, NULL, "[", h, e->line);
}

static bool advise_text(Advice *a, const BareError *e, Hint *h) {
    bool in_if = false;
    const char *name = a->has_source ? bare_source_number(&a->source, "bare_input", e->line, &in_if) : NULL;
    if (!name) return false;
    add(h, "bare_input edits a text, and \"%s\" is none. Before the loop: char %s_text[64] = \"\"; Then: ", name, name);
    if (in_if) add(h, "bare_input(%s_text, sizeof %s_text, ...) in the if, and in its { }: %s = atof(%s_text);", name, name, name, name);   /* what is there stays */
    else add(h, "if (bare_input(%s_text, sizeof %s_text, ...).changed) %s = atof(%s_text);", name, name, name, name);
    return true;
}

/* A header of C is missing. They share one line at the end, and never take the place of a hint about Bare. */
static bool note_header(Advice *a, const BareError *e) {
    const char *header = bare_alike_header(e->a, e->kind == BARE_ERR_CALL);
    if (!header || (a->has_source && (bare_source_includes(&a->source, header) || bare_source_makes(&a->source, e->a)))) return false;
    for (int i = 0; i < a->header_count; i++) if (!strcmp(a->headers[i], header)) return true;
    if (a->header_count == HEADERS || (a->header_count && strcmp(a->header_file, e->file))) return true;
    if (!a->header_count) a->header_file = e->file, a->header_line = e->line;
    a->header_users[a->header_count] = e->a;
    a->headers[a->header_count++] = header;
    return true;
}

static bool has_header(const Advice *a, const BareError *e) {
    for (int i = 0; i < a->header_count; i++) if (!strcmp(a->header_users[i], e->a) && !strcmp(a->header_file, e->file)) return true;
    return false;
}

static void say_headers(const Advice *a, FILE *out) {
    int n = a->header_count;
    if (!n) return;
    const char *file = bare_file_name(a->header_file);
    fprintf(out, "hint     %s:%d: ", file, a->header_line);
    for (int i = 0; i < n; i++) fprintf(out, "%s%s", !i ? "" : i == n - 1 ? " and " : ", ", a->header_users[i]);
    fprintf(out, n > 1 ? " are C's own. Put these lines at the top of %s: " : " is C's own. Put this line at the top of %s: ", file);
    for (int i = 0; i < n; i++) fprintf(out, "%s#include <%s>", i ? " and " : "", a->headers[i]);
    fprintf(out, "\n");
}

static bool advise_unknown(Advice *a, const BareError *e, Hint *h) {
    const char *name = e->a, *note, *imgui = !strcmp(name, "ImGui") && a->has_source ? bare_source_after_colons(&a->source, name, e->line) : NULL;
    if (advise_put(a, name, NULL, h, e->line)) return true;
    if (a->has_source && bare_source_makes(&a->source, name)) return false;
    bool unsure = false;
    if ((note = bare_alike_foreign(&a->names, imgui ? imgui : name, imgui != NULL, &unsure)) != NULL) {
        if (unsure) add(h, "if you mean raylib's %s, it isn't in Bare: %s", name, note);
        else add(h, "%s%s isn't in Bare%s%s", imgui ? "ImGui::" : "", imgui ? imgui : name, *note ? ": " : "", note);
        return true;
    }
    if ((strncmp(name, "bare_", 5) && strncmp(name, "BARE_", 5)) || strstr(name, "__")) return false;
    /* What is there is unknown only because of something before it, as a ) that is missing. */
    if (bare_names_find(&a->names, name) || bare_names_inner(&a->names, name)) return false;
    add(h, "Bare has no \"%s\"", name);
    for (size_t n = strlen(name); n > 5; n--) {   /* bare_button_clicked: a call and its answer in one */
        if (name[n] != '_') continue;
        const char *call = bare_piece(name, name + n), *returns = bare_names_returns(&a->names, call);
        const BareField *part = returns ? bare_names_field(bare_names_struct(&a->names, returns), name + n + 1) : NULL;   /* bare_mouse_x */
        const char *answer = part ? part->name : returns && !strcmp(returns, "BareState") ? bare_alike_answer(&a->names, name + n + 1) : NULL;
        const BareName *function = answer ? bare_names_find(&a->names, call) : NULL;
        if (!function) continue;
        add(h, ": use %s%s.%s", call, strstr(function->form, "()") ? "()" : "(...)", answer);
        return true;
    }
    if ((note = bare_alike_name(&a->names, name)) != NULL) {
        if (a->noted && !strcmp(note, a->noted)) return false;
        add(h, ": %s", a->noted = note);
        return true;
    }
    const char *value = strstr(name, "_value"), *owner = value > name + 5 && !value[6] ? bare_piece(name, value) : NULL;   /* bare_slider_value */
    const BareName *holds = owner ? bare_names_find(&a->names, owner) : NULL;
    if (!holds && owner && (note = bare_alike_name(&a->names, owner)) != NULL && !strncmp(note, "use bare_input(", 15))
        holds = bare_names_find(&a->names, "bare_input");
    if (holds && (strstr(holds->form, "*value") || strstr(holds->form, "(buf"))) {
        add(h, ": the value is in your own variable, the one in %s", holds->form);
        return true;
    }
    const BareName *close[12];
    int count = bare_alike_names(&a->names, name, close, strncmp(name, "BARE_", 5) ? 5 : 12);
    for (int i = 0; i < count; i++) add(h, "%s%s", i ? "; " : ". The closest: ", close[i]->form);
    return count > 0;   /* the compiler may know one: GCC says "did you mean 'bare_text'?" for bare_tex */
}

/* ---- all of them ------------------------------------------------------------- */

void bare_advise(FILE *out, const char *output, const char *header, char *const *args) {
    Advice *a = calloc(1, sizeof *a);
    char *text = bare_plain_output(output);
    if (!a || !text || !bare_names_load(&a->names, header)) return;
    const char *at = text, *file = "";
    BareError e;
    for (int n = 0, read = 0; n < ERRORS && read < READ && (a->count < HINTS || a->header_count < HEADERS) && bare_next_error(&at, header, &e); read++) {
        Hint h = { "" };
        bool again = false;
        for (int i = 0; i < a->count; i++)
            again = again || (*e.a && e.kind == a->about[i].kind && !strcmp(e.a, a->about[i].a) && !strcmp(e.b, a->about[i].b));
        if (again && e.kind != BARE_ERR_NOT_STRUCT && e.kind != BARE_ERR_CONVERT && e.kind != BARE_ERR_TEXT) continue;   /* behind two calls */
        if ((e.kind == BARE_ERR_CALL || e.kind == BARE_ERR_UNKNOWN) && has_header(a, &e)) continue;
        n++;
        int line = e.line;
        a->place = NULL;
        if (strcmp(file, e.file)) a->has_source = bare_source_open(&a->source, file = e.file, args);
        if (((e.kind == BARE_ERR_CALL || e.kind == BARE_ERR_UNKNOWN) && note_header(a, &e)) || a->count == HINTS) continue;
        bool sure = e.kind == BARE_ERR_MEMBER ? advise_member(a, &e, &h, &line) : e.kind == BARE_ERR_CONVERT ? advise_convert(a, &e, &h, &line) :
                    e.kind == BARE_ERR_NOT_STRUCT ? advise_no_struct(a, &e, &h, &line) : e.kind == BARE_ERR_UNKNOWN || e.kind == BARE_ERR_CALL ? advise_unknown(a, &e, &h) :
                    e.kind == BARE_ERR_SYNTAX ? advise_syntax(a, &e, &h) : e.kind == BARE_ERR_TEXT ? advise_text(a, &e, &h) :
                    e.kind == BARE_ERR_ADDRESS ? advise_put(a, NULL, NULL, &h, line) :
                    e.kind == BARE_ERR_CONDITION ? advise_condition(a, false, &h, &line) : advise_assign(a, &h, &line);
        for (int i = 0; i < a->count; i++) sure = sure && strcmp(a->said[i].text, h.text);
        if (!sure) continue;
        a->about[a->count] = e;
        a->places[a->count] = a->place;
        a->said[a->count++] = h;
        fprintf(out, "hint     %s:%d: %s\n", bare_file_name(e.file), line, h.text);
    }
    say_headers(a, out);
}
