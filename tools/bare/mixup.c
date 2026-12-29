#include "mixup.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static const char *joined(const char *format, ...) {   /* never freed, like all names */
    char text[1200];
    va_list args;
    va_start(args, format);
    int n = vsnprintf(text, sizeof text, format, args);
    va_end(args);
    return bare_piece(text, text + (n < (int)sizeof text ? n : (int)sizeof text - 1));
}

static const char *type_in(const BareNames *n, const char *of, const char *field) {
    const BareStruct *s = bare_names_struct(n, of);
    const BareField *f = s ? bare_names_field(s, field) : NULL;
    return f ? f->type : "";
}

static const char *last_name(const char *value) {   /* t->muted: muted */
    const char *name = value;
    for (const char *p = value; *p; p++) if (*p == '.' || *p == '>') name = p + 1;
    return name;
}

const char *bare_mixup_choice(const BareNames *n, const char *type, const char *field) {
    const BareStruct *theme = bare_names_struct(n, "BareTheme");
    const char *all = "";
    int count = 0;
    for (int i = 0; theme && i < theme->count; i++) {
        if (strcmp(theme->fields[i].type, type)) continue;
        all = !count ? joined(".%s = %sbare_theme()->%s", field, strcmp(type, "BareColor") ? "&" : "", theme->fields[i].name)
                     : joined("%s%s%s", all, count == 1 ? " (or " : " ", theme->fields[i].name);
        count++;
    }
    return count > 1 ? joined("%s)", all) : all;
}

const char *bare_call_fields(const char *call) {
    static const char *const calls[][2] = {
        { "bare_text", "BareTextStyle" }, { "bare_paragraph", "BareTextStyle" }, { "bare_span", "BareTextStyle" }, { "bare_input", "BareInput" },
        { "bare_box", "BareBox" }, { "bare_row", "BareBox" }, { "bare_column", "BareBox" }, { "bare_stack", "BareBox" }, { "bare_glass_stack", "BareBox" },
        { "bare_glass_surface", "BareBox" }, { "bare_glass_layer", "BareBox" }, { "bare_button", "BareBox" }, { "bare_checkbox", "BareBox" },
        { "bare_slider", "BareBox" }, { "bare_list_item", "BareBox" } };
    for (size_t i = 0; call && i < sizeof calls / sizeof calls[0]; i++) if (!strcmp(call, calls[i][0])) return calls[i][1];
    return NULL;
}

/* The struct that .field is in: BareBox in bare_row(.color = ...), BareLook in .hover = { .color = ... }. "": unknown. */
static const char *owner_of(const BareNames *n, const BareValue *v) {
    const char *owner = v->root ? bare_call_fields(v->root) : NULL;
    if (!owner) owner = v->root && bare_names_struct(n, v->root) ? v->root : "";
    for (int i = v->depth - 1; i >= 0; i--) owner = type_in(n, owner, v->nest[i]);
    return owner;
}

/* t->muted: what the theme has for the rest behind bare_theme()-> or behind a variable that is a BareTheme. NULL: it is something else. */
static const char *in_theme(const BareSource *s, const char *value) {
    if (!strncmp(value, "bare_theme()->", 14)) return value + 14;
    size_t n = strcspn(value, ".-[");
    int stars = 0;
    const char *type = value[n] ? bare_source_declared(s, bare_piece(value, value + n), &stars) : NULL;
    if (!type || strcmp(type, "BareTheme") || stars != (value[n] == '-') || value[n] == '[') return NULL;
    return value + n + (stars ? 2 : 1);
}

/* "BareColor", or "" when nothing says it. */
static const char *type_of(const BareNames *n, const BareSource *s, const char *value) {
    const char *rest = in_theme(s, value);
    if (rest) return type_in(n, "BareTheme", rest);
    int stars = 0;
    const char *type = value[strcspn(value, ".-[")] ? NULL : bare_source_declared(s, value, &stars);
    return type && !stars && (!strcmp(type, "BareColor") || !strcmp(type, "BareBox") || !strcmp(type, "BareTextStyle")) ? type : "";
}

static bool is_style(const char *type, const char *of) { return strstr(type, of) && strchr(type, '*'); }

static const char *colour_for(const char *owner, const char *value) {   /* in place of a .style */
    if (!strcmp(owner, "BareTextStyle")) return joined("Write .color = %s", value);
    if (!strcmp(owner, "BareInput")) return joined("Write .color = %s for its text", value);
    if (!strcmp(owner, "BareBox")) return joined("Write .color = %s for the background, or .text_color = %s for what is in it", value, value);
    return NULL;
}

/* What to write for `value`, which is of type `type` and stands in .field of an `owner`. */
static const char *advice(const BareNames *n, const char *type, const char *value, const char *field, const char *owner) {
    const char *name = last_name(value), *wants = type_in(n, owner, field);
    if (is_style(wants, type)) return joined("a style needs an & before it: .style = &%s", value);
    if (!strcmp(type, "BareColor")) {
        if (!strcmp(wants, "BareColor")) return joined("a colour takes no &. Write .%s = %s", field, value);
        const char *write = !strcmp(field, "style") ? colour_for(owner, value) : NULL;
        return write ? joined("\"%s\" is a colour, not a style. %s", name, write) : NULL;
    }
    if (strcmp(wants, "BareColor")) return NULL;
    const char *start = joined(!strcmp(type, "BareTextStyle") ? "\"%s\" is a text style, not a colour." : "\"%s\" is a style for a box, not a colour.", name);
    if (!strcmp(field, "color") && is_style(type_in(n, owner, "style"), type)) return joined("%s Write .style = &%s", start, value);
    return joined("%s The theme's colours: %s", start, bare_mixup_choice(n, "BareColor", field));
}

bool bare_mixup(const BareNames *n, const BareSource *s, const BareError *e, int *line, char *out, size_t size) {
    static const char *const types[] = { "BareColor", "BareTextStyle", "BareBox" };
    const char *type = NULL, *wants = NULL, *from, *to, *point = bare_source_point(s, *line, e->column);
    for (int i = 0; i < 3; i++) {
        if (strstr(e->a, types[i])) type = types[i];
        if (is_style(e->b, types[i])) wants = types[i];
    }
    /* A colour is four numbers, and the first of them gets the value. */
    if (!wants && (!strcmp(e->b, "unsigned char") || !strcmp(e->b, "uint8_t"))) wants = "BareColor";
    if (!type || !wants || !bare_source_region(s, *line, &from, &to)) return false;
    BareValue v, wrong = { 0 };
    int wrong_line = 0;
    bool pointed = false;
    for (const char *at = from; bare_source_value(s, &at, to, &v);) {
        const char *has = type_in(n, owner_of(n, &v), v.field);
        bool fits = v.value && v.address == (strchr(e->a, '*') != NULL) && (!strcmp(wants, "BareColor") ? !strcmp(has, wants) : is_style(has, wants));
        if (point && point >= v.from && point < v.to) {   /* the last one is the innermost */
            pointed = true, wrong.value = NULL;
            if (fits) wrong = v, wrong_line = *line;
        } else if (fits && !pointed && !strcmp(type_of(n, s, v.value), type)) {
            int its = bare_source_line(s, v.from);
            if (!wrong.value || (wrong_line != *line && its == *line)) wrong = v, wrong_line = its;
        }
    }
    const char *said = wrong.value ? advice(n, type, wrong.value, wrong.field, owner_of(n, &wrong)) : NULL;
    if (!said) return false;
    *line = wrong_line;
    snprintf(out, size, "%s", said);
    return true;
}

bool bare_mixup_group(const BareNames *n, const BareSource *s, const BareError *e, char *out, size_t size) {
    const char *from, *to;
    BareValue v;
    if (!bare_source_region(s, e->line, &from, &to)) return false;
    for (const char *at = from; bare_source_value(s, &at, to, &v);) {
        const char *rest = v.value ? in_theme(s, v.value) : NULL;
        size_t group = strlen(e->a);
        if (!rest || strncmp(rest, e->a, group) || rest[group] != '.') continue;
        const char *type = type_in(n, "BareTheme", rest + group + 1), *owner = owner_of(n, &v), *wants = type_in(n, owner, v.field);
        const char *value = joined("%.*s%s", (int)(rest - v.value), v.value, rest + group + 1), *said = NULL;
        if (!*type || !*wants) return false;
        if (is_style(wants, type) || (!strcmp(type, "BareColor") && !strcmp(wants, type)))
            said = joined("Write .%s = %s%s", v.field, strchr(wants, '*') ? "&" : "", value);
        else said = advice(n, type, value, v.field, owner);
        if (!said) return false;
        snprintf(out, size, "%s", said);
        return true;
    }
    return false;
}

const char *bare_mixup_missing(const BareNames *n, const BareSource *s, const BareError *e, const char *value) {
    const char *from, *to, *write = NULL;
    BareValue v;
    if (!bare_source_region(s, e->line, &from, &to)) return NULL;
    for (const char *at = from; bare_source_value(s, &at, to, &v);) {
        const char *rest = v.value ? in_theme(s, v.value) : NULL, *owner = owner_of(n, &v);
        if (!rest || strcmp(rest, e->a)) continue;
        const char *this_one = !strcmp(type_in(n, owner, v.field), "BareColor") ? joined("Write .%s = %s", v.field, value) :
                               !strcmp(v.field, "style") ? colour_for(owner, value) : NULL;
        if (!this_one || (write && strcmp(write, this_one))) return NULL;   /* used twice, each time for something else */
        write = this_one;
    }
    return write;
}
