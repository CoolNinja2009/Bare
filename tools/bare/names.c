#include "names.h"
#include "spawn.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LARGEST (16 << 20)   /* bytes; what is longer is no source that a person wrote */

static int give_up = 2;
void bare_names_give_up(int exit_code) { give_up = exit_code; }

static void *more(void *old, size_t size) {
    void *p = realloc(old, size);
    if (!p) exit(give_up);
    return p;
}

bool bare_is_word(char c) { return isalnum((unsigned char)c) || c == '_'; }

char *bare_read_text(const char *path) {
    FILE *f = bare_is_file(path) ? bare_open(path, "rb") : NULL;
    if (!f) return NULL;
    size_t size = 0, room = 0, got;
    char *text = NULL;
    do {
        room = room ? room * 2 : 1 << 16;
        text = more(text, room + 1);
        got = fread(text + size, 1, room - size, f);
        size += got;
    } while (size == room && room < LARGEST);
    fclose(f);
    text[size] = 0;
    return text;
}

char *bare_plain_code(const char *text, bool strings) {
    size_t n = strlen(text);
    char *code = more(NULL, n + 1);
    memcpy(code, text, n + 1);
    for (size_t i = 0; i < n; i++) {
        if (code[i] == '/' && (code[i + 1] == '/' || code[i + 1] == '*')) {
            bool line = code[i + 1] == '/';
            size_t end = i + 2;
            while (end < n && (line ? text[end] != '\n' : text[end] != '*' || text[end + 1] != '/')) end++;
            if (!line && end < n) end += 2;
            for (; i < end; i++) if (code[i] != '\n') code[i] = ' ';
            i--;
        } else if (code[i] == '"' || code[i] == '\'') {
            char quote = code[i];
            for (i++; i < n && text[i] != quote && text[i] != '\n'; i++) {   /* a string that isn't closed ends with its line */
                bool escaped = text[i] == '\\' && i + 1 < n && text[i + 1] != '\n' && text[i + 1] != '\r';
                if (strings) code[i] = ' ';
                if (escaped && ++i && strings) code[i] = ' ';
            }
        }
    }
    return code;
}

char *bare_piece(const char *from, const char *to) {
    char *s = more(NULL, (size_t)(to - from) + 1);
    size_t n = 0;
    for (; from < to; from++) {
        if (*from == '\\' && from + 1 < to && (from[1] == '\n' || from[1] == '\r')) continue;   /* a macro goes on in the next line */
        if (!isspace((unsigned char)*from)) s[n++] = *from;
        else if (n && s[n - 1] != ' ') s[n++] = ' ';
    }
    while (n && s[n - 1] == ' ') n--;
    s[n] = 0;
    return s;
}

const char *bare_find_word(const char *text, const char *word) {
    size_t n = strlen(word);
    for (const char *at = text; n && (at = strstr(at, word)) != NULL; at++)
        if ((at == text || !bare_is_word(at[-1])) && !bare_is_word(at[n])) return at;
    return NULL;
}

/* ---- reading the header ----------------------------------------------------- */

typedef struct Reader {
    BareNames *n;
    const char *text, *code;    /* as it is, and without comments; the same places in both */
    const char *form;           /* the last comment that starts with a form, "(label, ...)", for the macro after it. NULL: none */
} Reader;

static const char *match(const char *open) {   /* the bracket that closes this one, or the end */
    int depth = 0;
    for (const char *p = open; *p; p++) {
        if (strchr("({[", *p)) depth++;
        else if (strchr(")}]", *p) && --depth == 0) return p;
    }
    return open + strlen(open);
}

static void add_name(Reader *r, const char *name, const char *form, const char *returns) {
    BareNames *n = r->n;
    if (bare_names_find(n, name)) return;   /* both sides of an #if */
    n->names = more(n->names, sizeof *n->names * (size_t)(n->name_count + 1));
    bool internal = strstr(name, "__") || name[strlen(name) - 1] == '_';
    n->names[n->name_count++] = (BareName){ name, form, returns, internal };
}

/* The comment that starts on this line, behind `at`. */
static const char *comment(const Reader *r, const char *at) {
    const char *p = r->text + (at - r->code), *line = p + strcspn(p, "\n"), *open = strstr(p, "/*");
    if (!open || open > line) return "";
    const char *close = strstr(open, "*/");
    return close ? bare_piece(open + 2, close) : "";
}

/* One declaration of a struct: `float x, y`, `const char *(*failed)(void *user)`. */
static void add_fields(const Reader *r, BareStruct *s, const char *from, const char *to) {
    const char *type = NULL, *about = comment(r, to);
    for (const char *p = from; p < to;) {
        const char *end = p, *name = NULL, *name_end = NULL;
        for (; end < to && *end != ','; end++) {
            if (*end == '(' && end[1] == '*') {          /* a function's address: its name is in the first brackets */
                name = end + 2;
                for (name_end = name; bare_is_word(*name_end); name_end++) {}
                end = to - 1;
            } else if (*end == '[') {
                end = match(end);
            } else if (bare_is_word(*end) && !name_end) {
                name = end;
                while (bare_is_word(end[1])) end++;
                const char *after = end + 1;
                while (isspace((unsigned char)*after)) after++;
                if (after >= to || *after == ',' || *after == '[' || *after == ':') name_end = end + 1;
            }
        }
        if (name && name_end) {
            if (!type) type = bare_piece(from, name);
            s->fields = more(s->fields, sizeof *s->fields * (size_t)(s->count + 1));
            s->fields[s->count++] = (BareField){ type, bare_piece(name, name_end), about };
        }
        p = end + 1;
    }
}

static void add_struct(Reader *r, const char *open, const char *close) {
    const char *name = close + 1, *end;
    while (isspace((unsigned char)*name)) name++;
    for (end = name; bare_is_word(*end); end++) {}
    BareStruct s = { bare_piece(name, end), NULL, 0 };
    for (const char *p = open + 1; p < close;) {
        const char *stop = p;
        while (stop < close && *stop != ';') stop++;
        if (stop < close) add_fields(r, &s, p, stop);
        p = stop + 1;
    }
    BareNames *n = r->n;
    n->structs = more(n->structs, sizeof *n->structs * (size_t)(n->struct_count + 1));
    n->structs[n->struct_count++] = s;
}

static void add_values(Reader *r, const char *open, const char *close) {
    for (const char *p = open + 1; p < close; p++) {
        while (p < close && !bare_is_word(*p)) p++;
        const char *end = p;
        while (bare_is_word(*end)) end++;
        if (end > p) { char *name = bare_piece(p, end); add_name(r, name, name, NULL); }
        while (end < close && *end != ',') end++;
        p = end;
    }
}

/* #define at `p`; returns its end. */
static const char *add_macro(Reader *r, const char *p) {
    const char *end = p;
    while (*end && !(*end == '\n' && end[-1] != '\\' && !(end[-1] == '\r' && end[-2] == '\\'))) end++;
    p = strstr(p, "define") + 6;
    while (*p == ' ') p++;
    const char *stop = p;
    while (bare_is_word(*stop)) stop++;
    if (strncmp(p, "bare_", 5) && strncmp(p, "BARE_", 5)) return end;
    char *name = bare_piece(p, stop), *body = bare_piece(stop, end);
    if (!*body) return end;                                    /* the header's own guard */
    const char *form = name;
    if (*stop == '(') {
        const char *close = match(stop);
        bool any = !strncmp(stop, "(...)", 5) && r->form;      /* its real arguments are in the comment before it */
        bool block = strstr(body, "BARE__CONTAINER") || strstr(body, "BARE__PARAGRAPH") || strstr(body, " for (") ||
                     strstr(body, "bare_stack(");
        char *args = any ? bare_piece(r->form, match(r->form) + 1) : bare_piece(stop, close + 1);
        char *s = more(NULL, strlen(name) + strlen(args) + 6);
        sprintf(s, "%s%s%s", name, args, block ? " { }" : "");
        form = s;
    }
    add_name(r, name, form, NULL);
    if (strncmp(name, "BARE__", 6)) r->form = NULL;
    return end;
}

static const char *add_function(Reader *r, const char *name, const char *stop) {
    const char *close = match(stop), *line = name;
    while (line > r->code && line[-1] != '\n' && line[-1] != ';' && line[-1] != '{') line--;
    char *returns = bare_piece(line, name), *word = bare_piece(name, stop);
    char *form = bare_piece(name, close + 1), *none = strstr(form, "(void)");
    if (none) strcpy(none, "()");
    if (*returns && !strchr(returns, '(')) add_name(r, word, form, returns);
    return close;
}

static void read_header(Reader *r) {
    for (const char *p = r->code; *p; p++) {
        const char *was = r->text + (p - r->code);
        if (!strncmp(was, "/* (", 4)) {                        /* "(label, ...)", and not any remark in brackets */
            const char *close = match(was + 3);
            if (*close && !strncmp(close - 3, "...", 3)) r->form = was + 3;
        }
        if (*p == '#') {
            const char *word = p + 1;
            while (*word == ' ') word++;
            if (!strncmp(word, "define ", 7)) p = add_macro(r, p);
            else p += strcspn(p, "\n");
            if (!*p) break;
        } else if (!strncmp(p, "typedef struct ", 15) || !strncmp(p, "typedef enum ", 13) || !strncmp(p, "enum ", 5)) {
            const char *open = p + strcspn(p, "{;");
            if (*open == '{') {
                const char *close = match(open);
                if (!*close) break;
                if (p[8] == 's' && *p == 't') add_struct(r, open, close);
                else add_values(r, open, close);
                p = close;
            } else {
                p = open - 1;
            }
        } else if (!strncmp(p, "bare_", 5) && (p == r->code || !bare_is_word(p[-1]))) {
            const char *stop = p;
            while (bare_is_word(*stop)) stop++;
            p = *stop == '(' ? add_function(r, p, stop) : stop - 1;
            if (!*p) break;
        }
    }
}

/* bare/bare_core.h and bare/bare_backend.h: a name from there needs that include and no other name. */
static const char *read_inner(const char *header) {
    static const char *const files[] = { "bare/bare_core.h", "bare/bare_backend.h" };
    char *all = more(NULL, 1);
    size_t size = 0, folder = strlen(header);
    *all = 0;
    while (folder && header[folder - 1] != '/' && header[folder - 1] != '\\') folder--;
    for (int i = 0; i < 2; i++) {
        char *path = more(NULL, folder + strlen(files[i]) + 1);
        memcpy(path, header, folder);
        strcpy(path + folder, files[i]);
        char *text = bare_read_text(path);
        if (!text) continue;
        size_t n = strlen(text);
        all = more(all, size + n + 1);
        memcpy(all + size, text, n + 1);
        size += n;
    }
    return all;
}

bool bare_names_load(BareNames *n, const char *header) {
    *n = (BareNames){ 0 };
    char *text = header ? bare_read_text(header) : NULL;
    if (!text) return false;
    Reader r = { n, text, bare_plain_code(text, false), NULL };
    read_header(&r);
    n->inner = read_inner(header);
    return bare_names_struct(n, "BareBox") && bare_names_struct(n, "BareState");
}

/* ---- questions -------------------------------------------------------------- */

const BareStruct *bare_names_struct(const BareNames *n, const char *name) {
    for (int i = 0; i < n->struct_count; i++) if (!strcmp(n->structs[i].name, name)) return &n->structs[i];
    return NULL;
}

const BareField *bare_names_field(const BareStruct *s, const char *name) {
    for (int i = 0; s && i < s->count; i++) if (!strcmp(s->fields[i].name, name)) return &s->fields[i];
    return NULL;
}

const BareName *bare_names_find(const BareNames *n, const char *name) {
    for (int i = 0; i < n->name_count; i++) if (!strcmp(n->names[i].name, name)) return &n->names[i];
    return NULL;
}

const char *bare_names_returns(const BareNames *n, const char *call) {
    char around[128];
    const BareName *f = bare_names_find(n, call);
    if (f && f->returns) return f->returns;
    snprintf(around, sizeof around, "%s_", call);
    f = bare_names_find(n, around);
    return f ? f->returns : NULL;
}

bool bare_names_inner(const BareNames *n, const char *word) { return bare_find_word(n->inner, word) != NULL; }
