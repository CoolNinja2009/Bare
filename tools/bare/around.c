#include "around.h"
#include "alike.h"
#include <stdio.h>
#include <string.h>

/* The field that the compiler is about. False: none, or two that it could be. */
static bool find_field(const BareSource *s, const BareError *e, BareValue *found) {
    const char *from, *to, *point = bare_source_point(s, e->line, e->column);
    int count = 0;
    BareValue v;
    if (!bare_source_region(s, e->line, &from, &to)) return false;
    for (const char *at = from; bare_source_value(s, &at, to, &v);) {
        if (v.depth || strcmp(v.field, e->a)) continue;
        *found = v, count++;
        if (point && point >= v.from && point < v.to) return true;
    }
    return count == 1;
}

/* A text in it is blank in the source here, so it can't be said again. */
static const char *value_of(const BareValue *v) {
    const char *start = strchr(v->from, '=') + 1;
    const char *value = v->to - start > 200 || memchr(start, '"', (size_t)(v->to - start)) || memchr(start, '\'', (size_t)(v->to - start)) ? "" : bare_piece(start, v->to);
    return *value ? value : NULL;
}

const char *bare_around_value(const BareSource *s, const BareError *e) {
    BareValue v;
    return find_field(s, e, &v) ? value_of(&v) : NULL;
}

/* { .color = red } of a text's .hover colours the letters, and of a row's what is behind them. */
static const char *for_letters(const char *look) {
    int depth = 0;
    if (*look != '{' || strstr(look, ".text_color")) return look;
    for (const char *p = look; *p; p++) {
        if (strchr("({[", *p)) depth++;
        else if (strchr(")}]", *p)) depth--;
        if (depth != 1 || strncmp(p, ".color", 6) || bare_is_word(p[6]) || !strchr("{, ", p[-1])) continue;
        char text[400];
        snprintf(text, sizeof text, "%.*s.text_color%s", (int)(p - look), look, p + 6);
        return bare_piece(text, text + strlen(text));
    }
    return look;
}

bool bare_around_inside(const BareSource *s, const BareError *e, const char *place) {
    const char *from, *to, *end = place, *point = bare_source_point(s, e->line, e->column);
    int depth = 0, inside = 0;
    if (!place || !bare_source_region(s, e->line, &from, &to)) return false;
    for (; *end; end++) if ((depth += strchr("({[", *end) ? 1 : strchr(")}]", *end) ? -1 : 0) == 0) break;
    BareValue v;
    for (const char *at = from; bare_source_value(s, &at, to, &v);) {
        if (strcmp(v.field, e->a) || v.open == place) continue;   /* what stands right in it is known already */
        bool in = v.from > place && v.from < end;
        if (point && point >= v.from && point < v.to) return in;
        if (!in) return false;   /* it can be this one */
        inside++;
    }
    return inside > 0;
}

static bool is_look(const char *name) { return !strcmp(name, "hover") || !strcmp(name, "press") || !strcmp(name, "focus"); }

BareAround bare_around(const BareNames *n, const BareSource *s, const BareError *e, const char *name) {
    BareAround r = { "it", "", NULL, false, false };
    const BareStruct *box = bare_names_struct(n, "BareBox"), *text = bare_names_struct(n, "BareTextStyle");
    char fields[1000], out[300];
    const char *from, *to, *names[12];
    int count = 0;
    BareValue v, first;
    snprintf(fields, sizeof fields, ".%s = ...", name);
    r.fields = bare_piece(fields, fields + strlen(fields));
    if (!s || !find_field(s, e, &first) || !bare_source_region(s, e->line, &from, &to)) return r;
    r.place = first.open;
    r.variable = first.root && !strcmp(first.root, "BareTextStyle");
    for (const char *at = from; bare_source_value(s, &at, to, &v);) {
        const char *its = v.open == first.open && !v.depth && !bare_names_field(text, v.field) ? bare_alike_field(box, v.field) : NULL;
        r.look = r.look || (its && is_look(its));
    }
    *fields = 0;
    for (const char *at = from; count < 12 && bare_source_value(s, &at, to, &v);) {
        if (v.open != first.open || v.depth) continue;
        const char *own = bare_names_field(text, v.field) ? v.field : bare_alike_field(text, v.field);
        /* The letters' own .color would win against the one of the row's look. */
        bool letters = r.look && own && !strcmp(own, "color"), moves = r.look && own && !strcmp(own, "animate");
        if (!letters && !moves && (own || bare_alike_field_note(n, text, v.field))) continue;
        const char *its = letters ? "text_color" : moves ? own : bare_alike_field(box, v.field), *value = value_of(&v);
        if (!its) continue;
        size_t used = strlen(fields);
        snprintf(fields + used, sizeof fields - used, "%s.%s = %s", count ? ", " : "", its, !value ? "..." : is_look(its) ? for_letters(value) : value);
        names[count++] = v.field;
    }
    *out = 0;
    for (int i = 0; i < count; i++) {
        size_t used = strlen(out);
        snprintf(out + used, sizeof out - used, "%s.%s", !i ? "" : i == count - 1 ? " and " : ", ", names[i]);
    }
    if (count > 1) r.out = bare_piece(out, out + strlen(out));
    if (count) r.fields = bare_piece(fields, fields + strlen(fields));
    return r;
}
