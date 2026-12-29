#include "source.h"
#include "names.h"
#include <ctype.h>
#include <string.h>

#define NEAR 3   /* lines: a compiler can name the first or the last line of a statement */

bool bare_source_open(BareSource *s, const char *path, char *const *args) {
    char *text = bare_read_text(path);
    /* Windows' compilers print a path in the computer's own code page. What follows the last such letter is the same. */
    const char *tail = path;
    for (const char *p = path; *p; p++) if ((unsigned char)*p > 127) tail = p + 1;
    for (int i = 0; !text && tail != path && *tail && args && args[i]; i++) {
        size_t n = strlen(args[i]), m = strlen(tail);
        if (n >= m && !strcmp(args[i] + n - m, tail)) text = bare_read_text(args[i]);
    }
    s->text = text ? bare_plain_code(text, true) : "";
    return text != NULL;
}

static const char *line_at(const BareSource *s, int line) {   /* NULL: there is no such line */
    const char *p = s->text;
    for (; line > 1 && *p; line--) {
        p += strcspn(p, "\n");
        if (*p) p++;
    }
    return line == 1 && *p ? p : NULL;
}

static int line_of(const BareSource *s, const char *at) {
    int line = 1;
    for (const char *p = s->text; p < at; p++) line += *p == '\n';
    return line;
}

static const char *skip(const char *p) { while (isspace((unsigned char)*p)) p++; return p; }

static const char *before(const BareSource *s, const char *p) {   /* the last letter before p that isn't a space. NULL: none */
    while (p > s->text) if (!isspace((unsigned char)*--p)) return p;
    return NULL;
}

/* The name that ends at `end`, or NULL. */
static const char *name_until(const BareSource *s, const char *end) {
    const char *p = end;
    while (p > s->text && bare_is_word(p[-1])) p--;
    return p < end && !isdigit((unsigned char)*p) ? p : NULL;
}

static const char *closing(const char *open) {   /* NULL: it isn't closed */
    int depth = 0;
    for (const char *p = open; *p; p++) {
        if (strchr("({[", *p)) depth++;
        else if (strchr(")}]", *p) && --depth == 0) return p;
    }
    return NULL;
}

static const char *opening(const BareSource *s, const char *close) {
    int depth = 0;
    for (const char *p = close;; p--) {
        if (strchr(")}]", *p)) depth++;
        else if (strchr("({[", *p) && --depth == 0) return p;
        if (p == s->text) return NULL;
    }
}

/* The name of the call around p: out of { } and of brackets that are no bare_ call, but not out of the statement. */
static const char *call_around(const BareSource *s, const char *p) {
    int depth = 0;
    while (p > s->text) {
        p--;
        if (strchr(")}]", *p)) { depth++; continue; }
        if (*p == ';' && !depth) return NULL;
        if (!strchr("({[", *p)) continue;
        if (depth) { depth--; continue; }
        if (*p != '(') continue;
        const char *end = before(s, p), *name = end ? name_until(s, end + 1) : NULL;
        if (name && !strncmp(name, "bare_", 5)) return bare_piece(name, end + 1);
    }
    return NULL;
}

static const char *in_line(const BareSource *s, const char *word, int line) {
    const char *from = line_at(s, line), *at = from ? bare_find_word(from, word) : NULL;
    return at && at < from + strcspn(from, "\n") ? at : NULL;
}

static bool takes(const char *call, const char *kind) {   /* in bare_row(.padding = 8) { bare_text("Hi", .padding = 4); } it is the second */
    bool text = !strncmp(call, "bare_text", 9) || !strcmp(call, "bare_paragraph") || !strcmp(call, "bare_span"), input = !strcmp(call, "bare_input");
    return !strcmp(kind, "BareTextStyle") ? text : !strcmp(kind, "BareInput") ? input : !strcmp(kind, "BareBox") ? !text && !input : true;
}

const char *bare_source_around(const BareSource *s, const char *member, const char *kind, int *line) {
    for (int back = 0; back <= NEAR; back++) {
        const char *from = line_at(s, *line - back), *to = from ? from + strcspn(from, "\n") : NULL;
        if (!from) continue;
        if (!back && !memchr(from, ';', (size_t)(to - from))) to += strcspn(to, ";");   /* Visual Studio names the first line of a call */
        for (const char *at = from; (at = bare_find_word(at, member)) != NULL && at < to; at++) {
            const char *dot = before(s, at);
            if (!dot || (*dot != '.' && *dot != '>')) continue;
            const char *call = call_around(s, dot);
            if (call && !takes(call, kind)) continue;
            *line = line_of(s, at);
            return call;
        }
    }
    return NULL;
}

/* On one line. *value: what is behind the = if there is one. */
static const char *before_dot(const BareSource *s, const char **member, bool assigned, const char **value, int line) {
    for (const char *p = line_at(s, line); p && *p && *p != '\n'; p++) {
        const char *close = *p == '.' ? before(s, p) : NULL;
        if (!close || *close != ')') continue;
        const char *word = skip(p + 1), *end = word, *open = opening(s, close);
        while (bare_is_word(*end)) end++;
        const char *after = skip(end), *last = open ? before(s, open) : NULL, *name = last ? name_until(s, last + 1) : NULL;
        if (!name || strncmp(name, "bare_", 5) || end == word) continue;
        if (**member && (strlen(*member) != (size_t)(end - word) || strncmp(*member, word, (size_t)(end - word)))) continue;
        if (assigned && (*after != '=' || after[1] == '=')) continue;
        *member = bare_piece(word, end);
        *value = *after == '=' ? skip(after + 1) : after;
        return bare_piece(name, last + 1);
    }
    return NULL;
}

const char *bare_source_before_dot(const BareSource *s, const char **member, bool assigned, int *line) {
    static const int order[] = { 0, 1, -1, 2, -2, 3, -3 };
    for (int i = 0; i < (int)(sizeof order / sizeof order[0]); i++) {
        const char *value, *call = before_dot(s, member, assigned, &value, *line + order[i]);
        if (!call) continue;
        *line += order[i];
        return call;
    }
    return NULL;
}

const char *bare_source_put(const BareSource *s, const char **member, const char **value, int line) {
    *member = "";
    return before_dot(s, member, true, value, line);
}

const char *bare_source_number(const BareSource *s, const char *call, int line) {
    const char *at = in_line(s, call, line), *open = at ? skip(at + strlen(call)) : NULL;
    if (!open || *open != '(') return NULL;
    const char *name = skip(open + 1), *end = name;
    while (bare_is_word(*end)) end++;
    if (end == name || isdigit((unsigned char)*name) || *skip(end) != ',') return NULL;
    name = bare_piece(name, end);
    for (const char *p = s->text; (p = bare_find_word(p, name)) != NULL; p += strlen(name)) {
        const char *last = before(s, p), *type = last ? name_until(s, last + 1) : NULL;
        if ((last && *last == '*') || *skip(p + strlen(name)) == '[' || (type && last + 1 - type == 4 && !strncmp(type, "char", 4))) return NULL;
    }
    return name;
}

const char *bare_source_field(const BareSource *s, int line, int *at, const char **field, int *index, const char **outer) {
    const char *from = line_at(s, line);
    for (const char *p = from ? from + *at : NULL; p && *p && *p != '\n'; p++) {
        const char *last = *p == '.' ? before(s, p) : NULL, *word = last ? skip(p + 1) : NULL, *end = word;
        if (!last || !strchr(",(", *last)) continue;
        while (bare_is_word(*end)) end++;
        if (end == word || *skip(end) != '=') continue;
        int depth = 0;
        const char *q = last;
        for (*index = 0; q > s->text; q--) {
            if (strchr(")}]", *q)) depth++;
            else if (*q == ',' && !depth) ++*index;
            else if (strchr("({[", *q) && depth-- == 0) break;
        }
        last = *q == '(' ? before(s, q) : NULL;
        const char *name = last ? name_until(s, last + 1) : NULL;
        if (!name || strncmp(name, "bare_", 5)) continue;
        *field = bare_piece(word, end), *outer = call_around(s, name), *at = (int)(end - from);
        return bare_piece(name, last + 1);
    }
    return NULL;
}

static bool is_condition(const BareSource *s, const char *name, const char *after) {
    const char *last = before(s, name);
    if (!strncmp(after, "&&", 2) || !strncmp(after, "||", 2) || *after == '?') return true;
    if (!last || *last == '!' || *last == '?') return last != NULL;
    if (*last == '&' || *last == '|') return last > s->text && last[-1] == *last;
    const char *end = *last == '(' ? before(s, last) : NULL, *word = end ? name_until(s, end + 1) : NULL;
    return word && ((end + 1 - word == 2 && !strncmp(word, "if", 2)) || (end + 1 - word == 5 && !strncmp(word, "while", 5)));
}

/* bool save = bare_button("Save"), and not BareState save = ... */
static bool is_assigned(const BareSource *s, const char *name) {
    const char *last = before(s, name), *start = last;
    if (!last || *last != '=') return false;
    while (start > s->text && !strchr(";{}", start[-1])) start--;
    const char *state = bare_find_word(start, "BareState");
    return !state || state > last;
}

const char *bare_source_whole(const BareSource *s, int line, bool assigned, int *at) {
    const char *from = line_at(s, line);
    if (!from) return NULL;
    for (const char *p = from + *at; *p && *p != '\n'; p++) {
        if (strncmp(p, "bare_", 5) || (p > s->text && bare_is_word(p[-1]))) continue;
        const char *end = p;
        while (bare_is_word(*end)) end++;
        const char *open = skip(end), *close = *open == '(' ? closing(open) : NULL;
        bool used = close && *skip(close + 1) != '.' && (assigned ? is_assigned(s, p) : is_condition(s, p, skip(close + 1)));
        if (!used) { p = end - 1; continue; }
        *at = (int)(end - from);
        return bare_piece(p, end);
    }
    return NULL;
}

bool bare_source_value(const BareSource *s, int line, int *at, BareValue *v) {
    const char *from = line_at(s, line), *stop = from ? from + strcspn(from, "\n") : NULL;
    for (const char *p = from ? from + *at : NULL; p && p < stop; p++) {
        const char *field = *p == '.' ? skip(p + 1) : NULL, *end = field;
        if (!field || (p > s->text && (bare_is_word(p[-1]) || strchr(")]", p[-1])))) continue;   /* t.style = is no field of a call */
        while (bare_is_word(*end)) end++;
        const char *value = skip(end), *last;
        if (end == field || *value != '=' || value[1] == '=') continue;
        value = skip(value + 1);
        v->address = *value == '&';
        if (v->address) value = skip(value + 1);
        /* card, t->card, bare_theme()->card, styles[i]; not make_style(), which has no address, and not a ? b : c */
        for (last = value; bare_is_word(*last) || *last == '.' || *last == '[' || *last == ']' || !strncmp(last, "->", 2) || !strncmp(last, "()", 2);)
            last += *last == '-' || *last == '(' ? 2 : 1;
        if (last == value || last[-1] == ')' || !strchr(",)}", *skip(last))) continue;
        v->field = bare_piece(field, end), v->value = bare_piece(value, last), v->call = call_around(s, p);
        *at = (int)(end - from);
        return true;
    }
    return false;
}

const char *bare_source_style(const BareSource *s, int *line) {
    static const int order[] = { 0, 1, -1, 2, -2, 3, -3 };
    for (int i = 0; i < 7; i++) {
        BareValue v;
        for (int at = 0; bare_source_value(s, *line + order[i], &at, &v);) {
            if (v.address || strcmp(v.field, "style")) continue;
            *line += order[i];
            return v.value;
        }
    }
    return NULL;
}

const char *bare_source_after_colons(const BareSource *s, const char *word, int line) {
    const char *at = in_line(s, word, line);
    if (!at) return NULL;
    at = skip(at + strlen(word));
    if (at[0] != ':' || at[1] != ':') return NULL;
    const char *end = at = skip(at + 2);
    while (bare_is_word(*end)) end++;
    return end > at ? bare_piece(at, end) : NULL;
}

bool bare_source_makes(const BareSource *s, const char *name) {
    static const char *const no_type[] = { "return", "else", "do", "case", "goto", "sizeof" };
    for (const char *at = s->text; (at = bare_find_word(at, name)) != NULL; at++) {
        const char *open = skip(at + strlen(name)), *close = *open == '(' ? closing(open) : NULL, *last = before(s, at);
        if (!close || !last || (*last != '*' && !bare_is_word(*last))) continue;
        const char *after = skip(close + 1), *type = name_until(s, last + 1);
        bool is_type = *after == '{' || *after == ';';
        for (size_t i = 0; type && i < sizeof no_type / sizeof no_type[0]; i++) {
            size_t n = strlen(no_type[i]);
            if ((size_t)(last + 1 - type) == n && !strncmp(type, no_type[i], n)) is_type = false;
        }
        if (is_type) return true;
    }
    return false;
}
