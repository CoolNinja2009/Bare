#include "errors.h"
#include "names.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

/* @ is a name to remember, up to the next letter of the pattern; ~ skips anything on the line, as the "(aka 'struct X')" that some
 * versions add. The message may go on after the pattern. */
static const struct { BareErrorKind kind; bool swapped; const char *text; } known[] = {   /* swapped: b comes first */
    { BARE_ERR_MEMBER, true, "'@' has no member named '@'" },
    { BARE_ERR_MEMBER, true, "'@' {~} has no member named '@'" },
    { BARE_ERR_MEMBER, false, "field designator '@' does not refer to any field in type '@'" },
    { BARE_ERR_MEMBER, false, "no member named '@' in '@'" },
    { BARE_ERR_MEMBER, false, "'@': is not a member of '@'" },

    { BARE_ERR_CONVERT, true, "initialization of '@' from incompatible pointer type '@'" },
    { BARE_ERR_CONVERT, true, "initialization of '@' from '@' makes integer from pointer" },
    { BARE_ERR_CONVERT, true, "incompatible types when initializing type '@' using type '@'" },
    { BARE_ERR_CONVERT, true, "incompatible types when assigning to type '@' from type '@'" },
    { BARE_ERR_CONVERT, true, "incompatible pointer types initializing '@'~ with an expression of type '@'" },
    { BARE_ERR_CONVERT, true, "incompatible pointer to integer conversion initializing '@'~ with an expression of type '@'" },
    { BARE_ERR_CONVERT, true, "initializing '@'~ with an expression of incompatible type '@'" },
    { BARE_ERR_CONVERT, true, "assigning to '@'~ from incompatible type '@'" },
    { BARE_ERR_CONVERT, false, "'initializing': incompatible types - from '@' to '@'" },
    { BARE_ERR_CONVERT, false, "'initializing': cannot convert from '@' to '@'" },
    { BARE_ERR_CONVERT, false, "'=': cannot convert from '@' to '@'" },

    { BARE_ERR_NOT_STRUCT, false, "request for member '@' in something not a structure or union" },
    { BARE_ERR_NOT_STRUCT, false, "left of '.@' must have struct/union type" },
    { BARE_ERR_NOT_STRUCT, false, "member reference base type ~ is not a structure or union" },

    { BARE_ERR_CALL, false, "implicit declaration of function '@'" },
    { BARE_ERR_UNKNOWN, false, "'@' undeclared" },
    { BARE_ERR_CALL, false, "call to undeclared function '@'" },
    { BARE_ERR_UNKNOWN, false, "use of undeclared identifier '@'" },
    { BARE_ERR_CALL, false, "'@' undefined; assuming extern" },
    { BARE_ERR_CALL, false, "call to undeclared library function '@'" },
    { BARE_ERR_UNKNOWN, false, "'@': undeclared identifier" },

    { BARE_ERR_CONDITION, false, "used struct type value where scalar is required" },
    { BARE_ERR_CONDITION, false, "wrong type argument to unary exclamation mark" },
    { BARE_ERR_CONDITION, false, "invalid operands to binary ~'BareState'" },          /* Clang's too */
    { BARE_ERR_CONDITION, false, "statement requires expression of scalar type ('BareState'" },
    { BARE_ERR_CONDITION, false, "used type 'BareState'~ where " },
    { BARE_ERR_CONDITION, false, "invalid argument type 'BareState'" },
    { BARE_ERR_CONDITION, false, "struct comparison illegal" },
    { BARE_ERR_CONDITION, false, "'?': invalid left operand, expected arithmetic" },
    { BARE_ERR_CONDITION, false, "built-in operator '@' cannot be applied to an operand of type 'BareState'" },

    { BARE_ERR_ASSIGN, false, "lvalue required as left operand of assignment" },
    { BARE_ERR_ASSIGN, false, "expression is not assignable" },
    { BARE_ERR_ASSIGN, false, "'=': left operand must be l-value" },

    { BARE_ERR_ADDRESS, false, "lvalue required as unary '&' operand" },
    { BARE_ERR_ADDRESS, false, "cannot take the address of an rvalue" },
    { BARE_ERR_ADDRESS, false, "'&' requires l-value" },
    { BARE_ERR_SYNTAX, false, "expected expression" },             /* with "before '.' token" (GCC) or nothing more (Clang) */
    { BARE_ERR_SYNTAX, false, "syntax error: '.'" },
    { BARE_ERR_SYNTAX, false, "syntax error: '['" },

    { BARE_ERR_TEXT, false, "passing argument 1 of 'bare_input_' makes pointer from integer" },
    { BARE_ERR_TEXT, false, "incompatible type for argument 1 of 'bare_input_'" },
    { BARE_ERR_TEXT, false, "incompatible integer to pointer conversion passing '@'~ to parameter of type 'char *'" },
    { BARE_ERR_TEXT, false, "passing '@'~ to parameter of incompatible type 'char *'" },
    { BARE_ERR_TEXT, false, "'function': cannot convert from '@' to 'char *'" },
};

/* Two names at most, which are only copied for a message that fits. */
static bool fits(const char *s, const char *pattern, const char *from[2], const char *to[2]) {
    int names = 0;
    for (; *pattern; pattern++) {
        if (*pattern == '~') {
            size_t n = strcspn(pattern + 1, "@~");
            while (*s && *s != '\n' && strncmp(s, pattern + 1, n)) s++;
            if (!*s || *s == '\n') return false;
        } else if (*pattern == '@') {
            const char *end = s;
            while (*end && *end != '\n' && *end != pattern[1]) end++;
            if (end == s || *end != pattern[1] || names == 2) return false;
            from[names] = s, to[names++] = end;
            s = end;
        } else if (*pattern != *s++) {
            return false;
        }
    }
    return true;
}

const char *bare_file_name(const char *path) {
    const char *name = path;
    for (const char *p = path; *p; p++) if (*p == '/' || *p == '\\') name = p + 1;
    return name;
}

char *bare_plain_output(const char *text) {
    char *s = malloc(strlen(text) + 1), *to = s;
    if (!s) return NULL;
    for (const char *p = text; *p;) {
        if (p[0] == '\x1b' && p[1] == '[') {
            for (p += 2; *p && !(*p >= '@' && *p <= '~'); p++) {}
            if (*p) p++;
        } else if (p[0] == '\x1b' && p[1] == ']') {   /* a link: ends with BEL or ESC \ */
            for (p += 2; *p && *p != '\a' && *p != '\x1b' && *p != '\n'; p++) {}
            if (*p == '\a') p++;
            else if (p[0] == '\x1b' && p[1] == '\\') p += 2;
        } else if (!strncmp(p, "\xe2\x80\x98", 3) || !strncmp(p, "\xe2\x80\x99", 3)) {
            *to++ = '\'', p += 3;
        } else if (*p == '\r') {
            p++;
        } else {
            *to++ = *p++;
        }
    }
    *to = 0;
    return s;
}

/* The file and the line before `end`: "main.c:12:5" (GCC, Clang), "main.c(12)" and "main.c(12,5)" (Visual Studio). */
static bool read_place(const char *line, const char *end, BareError *e) {
    while (end > line && end[-1] == ' ') end--;
    bool msvc = end > line && end[-1] == ')';
    const char *p = msvc ? end - 1 : end;
    long number[2] = { 0, 0 };
    int n = 0;
    for (; n < 2; n++) {
        const char *digits = p;
        while (digits > line && isdigit((unsigned char)digits[-1])) digits--;
        if (digits == p || digits == line) break;
        number[n] = strtol(digits, NULL, 10);
        p = digits - 1;
        if (*p == '(' && msvc) { n++; break; }
        if (*p != (msvc ? ',' : ':')) return false;
    }
    if (!n || p <= line) return false;
    e->file = bare_piece(line, p);
    e->line = (int)number[n - 1];
    e->column = n > 1 ? (int)number[0] : 0;
    return true;
}

static const char *in_line(const char *line, const char *stop, const char *what) {   /* strstr would read on to the end of the output */
    size_t n = strlen(what);
    for (; line + n <= stop; line++) if (*line == *what && !strncmp(line, what, n)) return line;
    return NULL;
}

/* GCC: what is wrong inside of a macro is in bare.h, and the notes below say who used the macro. */
static void leave_header(const char *after, const char *header, BareError *e) {
    if (strcmp(bare_file_name(e->file), bare_file_name(header))) return;
    for (const char *line = after; *line; line += strcspn(line, "\n"), line += *line == '\n') {
        const char *stop = line + strcspn(line, "\n"), *note = in_line(line, stop, ": note: in expansion of macro ");
        if (in_line(line, stop, ": error: ")) return;
        BareError at;
        if (!note || !read_place(line, note, &at) || !strcmp(bare_file_name(at.file), bare_file_name(header))) continue;
        e->file = at.file, e->line = at.line, e->column = at.column;
        return;
    }
}

int bare_next_error(const char **text, const char *header, BareError *e) {
    while (**text) {
        const char *line = *text, *stop = line + strcspn(line, "\n"), *at = in_line(line, stop, ": error");
        const char *crash = in_line(line, stop, ": fatal error C1001: ");
        *text = *stop ? stop + 1 : stop;
        /* Visual Studio's compiler crashes over bool save = bare_button("Save"). Whether it was that is for the source to say. */
        if (crash && read_place(line, crash, e)) {
            e->kind = BARE_ERR_CONVERT, e->a = "BareState", e->b = "bool";
            return 1;
        }
        if (!at) continue;
        const char *said = at + 7;
        if (*said == ' ') said += strcspn(said, ":\n");   /* C2039 */
        if (said[0] != ':' || said[1] != ' ' || !read_place(line, at, e)) continue;
        said += 2;
        for (size_t i = 0; i < sizeof known / sizeof known[0]; i++) {
            const char *from[2] = { "", "" }, *to[2] = { from[0], from[1] };
            if (!fits(said, known[i].text, from, to)) continue;
            bool swapped = known[i].swapped;
            e->kind = known[i].kind;
            e->a = bare_piece(from[swapped], to[swapped]);
            e->b = bare_piece(from[!swapped], to[!swapped]);
            leave_header(*text, header, e);
            return 1;
        }
    }
    return 0;
}
