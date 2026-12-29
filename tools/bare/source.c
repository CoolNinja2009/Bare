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

static bool is_one_of(const char *word, size_t n, const char *words) {
    for (const char *p = words; *p; p += strcspn(p, " "), p += *p == ' ') if (strcspn(p, " ") == n && !strncmp(p, word, n)) return true;
    return false;
}

static const char no_types[] = "return else do case goto sizeof define typedef";

/* The type in front of a name in its declaration, and NULL if it isn't one: in BareColor a, *b; too. */
static const char *type_before(const BareSource *s, const char *name, int *stars) {
    const char *last = before(s, name), *word, *end;
    for (*stars = 0; last && *last == '*'; last = before(s, last)) ++*stars;
    if (last && *last == ',') {   /* the first word of the statement is the type */
        int depth = 0;
        const char *p = last;
        for (; p > s->text; p--) {
            if (strchr(")]}", *p)) depth++;
            else if (strchr("([{", *p) && depth-- == 0) break;
            else if (*p == ';' && !depth) break;
        }
        if (p > s->text) p++;
        do {
            for (word = p = skip(p); bare_is_word(*p); p++) {}
        } while (p > word && is_one_of(word, (size_t)(p - word), "const static struct"));
        end = p, p = skip(p);
        if (*p != '*' && !bare_is_word(*p)) return NULL;
    } else {
        while (last && (word = name_until(s, last + 1)) != NULL && is_one_of(word, (size_t)(last + 1 - word), "const")) last = before(s, word);
        for (; last && *last == '*'; last = before(s, last)) ++*stars;
        word = last ? name_until(s, last + 1) : NULL, end = last ? last + 1 : NULL;
    }
    if (!word || end == word || isdigit((unsigned char)*word) || is_one_of(word, (size_t)(end - word), no_types)) return NULL;
    return bare_piece(word, end);
}

const char *bare_source_declared(const BareSource *s, const char *name, int *stars) {
    const char *type = NULL;
    for (const char *p = s->text; (p = bare_find_word(p, name)) != NULL; p += strlen(name)) {
        const char *last = before(s, p), *after = skip(p + strlen(name));
        int n;
        if (!last || *last == '.' || (*last == '>' && last > s->text && last[-1] == '-') || !*after || !strchr("=;,)[:", *after)) continue;
        const char *found = type_before(s, p, &n);
        if (!found) continue;
        n += *after == '[';
        if (type && (strcmp(type, found) || n != *stars)) return NULL;
        type = found, *stars = n;
    }
    return type;
}

static bool in_if(const BareSource *s, const char *at) {
    int depth = 0;
    for (const char *p = at; p > s->text && !strchr(";{}", p[-1]); p--) {
        if (p[-1] == ')') depth++;
        if (p[-1] != '(' || depth-- > 0) continue;
        depth = 0;
        const char *last = before(s, p - 1), *word = last ? name_until(s, last + 1) : NULL;
        if (word && last + 1 - word == 2 && !strncmp(word, "if", 2)) return true;
    }
    return false;
}

const char *bare_source_number(const BareSource *s, const char *call, int line, bool *inside) {
    static const char numbers[] = "int float double long short unsigned signed size_t int8_t int16_t int32_t int64_t uint8_t uint16_t uint32_t uint64_t";
    const char *from = line_at(s, line), *stop = from ? from + strcspn(from, "\n") : NULL;
    for (const char *at = from; at && (at = bare_find_word(at, call)) != NULL && at < stop; at++) {
        const char *open = skip(at + strlen(call)), *name = *open == '(' ? skip(open + 1) : open, *end = name;
        while (bare_is_word(*end)) end++;
        if (*open != '(' || end == name || *skip(end) != ',') continue;
        name = bare_piece(name, end);
        int stars;
        const char *type = bare_source_declared(s, name, &stars);
        if (type && !stars && is_one_of(type, strlen(type), numbers)) {
            *inside = in_if(s, at);
            return name;
        }
    }
    return NULL;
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

/* `open` is the { of (BareBox){ ... }: where its type is. NULL: it is another {. */
static const char *cast_before(const BareSource *s, const char *open) {
    const char *close = before(s, open), *start = close && *close == ')' ? opening(s, close) : NULL, *type = start ? skip(start + 1) : NULL, *end = type;
    while (end && bare_is_word(*end)) end++;
    return end > type && skip(end) == close ? type : NULL;
}

/* Fills root and nest: what the brackets around p are. */
static void find_root(const BareSource *s, const char *p, BareValue *v) {
    v->root = v->open = NULL, v->depth = 0;
    for (;;) {
        int depth = 0;
        for (;; p--) {
            if (p == s->text) return;
            char c = p[-1];
            if (strchr(")]}", c)) depth++;
            else if (strchr("([{", c) && depth-- == 0) break;
        }
        if (!v->open) v->open = p - 1;
        const char *open = p - 1, *last = before(s, open), *name = last ? name_until(s, last + 1) : NULL;
        if (*open == '(') {
            if (name) v->root = bare_piece(name, last + 1);
            return;
        }
        if (*open != '{' || !last) return;
        const char *type = cast_before(s, open), *end = type;
        if (type) {
            while (bare_is_word(*end)) end++;
            v->root = bare_piece(type, end);
            return;
        }
        last = *last == '=' ? before(s, last) : NULL, name = last ? name_until(s, last + 1) : NULL;
        const char *dot = name ? before(s, name) : NULL;
        if (!dot) return;
        if (*dot != '.') {
            int stars;
            const char *declared = type_before(s, name, &stars);
            if (declared && !stars) v->root = declared;
            return;
        }
        if (v->depth == 3) return;
        v->nest[v->depth++] = bare_piece(name, last + 1);
        p = dot;
    }
}

bool bare_source_region(const BareSource *s, int line, const char **from, const char **to) {
    const char *start = line_at(s, line), *stop = start ? start + strcspn(start, "\n") : NULL;
    if (!start) return false;
    int depth = 0;
    *from = start;
    for (const char *p = start; p > s->text; p--) {   /* a call that began further up */
        char c = p[-1];
        if (strchr(")]}", c)) depth++;
        else if (c == ';' && !depth) break;
        else if (strchr("([{", c) && depth-- == 0) {
            depth = 0;
            const char *last = before(s, p - 1);
            if (c == '{' && !(last && *last == '=') && !cast_before(s, p - 1)) break;
            if (c == '(') *from = p - 1;
        }
    }
    *to = stop;
    for (const char *p = *from; p < stop; p++) {
        const char *close = *p == '(' ? closing(p) : NULL;
        if (close && close > *to) *to = close;
    }
    return true;
}

bool bare_source_value(const BareSource *s, const char **at, const char *to, BareValue *v) {
    for (const char *p = *at; p < to; p++) {
        const char *field = *p == '.' ? skip(p + 1) : NULL, *end = field, *last = field ? before(s, p) : NULL;
        if (!last || !strchr("({,", *last)) continue;   /* t.style = is no field of a call */
        while (bare_is_word(*end)) end++;
        const char *value = skip(end);
        if (end == field || *value != '=' || value[1] == '=') continue;
        value = skip(value + 1);
        v->address = *value == '&';
        const char *name = v->address ? skip(value + 1) : value;
        for (last = name; bare_is_word(*last) || *last == '.' || *last == '[' || *last == ']' || !strncmp(last, "->", 2) || !strncmp(last, "()", 2);)
            last += *last == '-' || *last == '(' ? 2 : 1;
        /* make_style() has no address, and in a ? b : c anything can be meant */
        bool plain = last > name && last[-1] != ')' && *skip(last) && strchr(",)}", *skip(last));
        v->value = plain ? bare_piece(name, last) : NULL;
        int depth = 0;
        for (last = value; *last && (depth || !strchr(",)}", *last)); last++) depth += strchr("({[", *last) ? 1 : strchr(")}]", *last) ? -1 : 0;
        v->field = bare_piece(field, end), v->from = p, v->to = last;
        find_root(s, p, v);
        *at = end;
        return true;
    }
    return false;
}

const char *bare_source_point(const BareSource *s, int line, int column) {
    const char *from = line_at(s, line);
    if (!from || column < 1 || (size_t)column > strcspn(from, "\n")) return NULL;
    for (int i = 0; i < column; i++) if (from[i] == '\t' || (unsigned char)from[i] > 127) return NULL;
    return from + column - 1;
}

int bare_source_line(const BareSource *s, const char *at) { return line_of(s, at); }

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

bool bare_source_includes(const BareSource *s, const char *header) {
    for (const char *p = s->text; (p = strstr(p, header)) != NULL; p++) if (p > s->text && p[-1] == '<' && p[strlen(header)] == '>') return true;
    return false;
}
