/* The hints of bare cc, from what GCC, Clang and Visual Studio printed about the files in tests/cc/: NAME.c is the source, NAME.gcc.txt,
 * NAME.clang.txt and NAME.msvc.txt the output, NAME.hint what must follow, the same for all three. tests/cc.cmake does the same with the
 * compiler of this build. */
#include "bare_test.h"
#include "../tools/bare/advice.h"
#include "../tools/bare/names.h"
#include "../tools/bare/spawn.h"
#include <stdlib.h>
#include <string.h>
#include <time.h>

static const char *scratch;   /* a file to write to */

#define HEADER "../../include/bare.h"

static const char *const cases[] = { "theme", "fields", "other_kind", "input", "style", "no_address", "no_struct", "unknown", "constants", "events",
                                     "raylib", "imgui", "condition", "to_bool", "assign", "own", "mixed", "mixed_color", "callback", "number", "brackets", "label", "headers" };
static const char *const compilers[] = { "gcc", "clang", "msvc" };
enum { CASES = sizeof cases / sizeof cases[0] };

static char *read_file(const char *name, const char *end) {
    char path[200];
    snprintf(path, sizeof path, "%s.%s", name, end);
    char *text = bare_read_text(path), *to = text;
    for (const char *p = text; p && *p; p++) if (*p != '\r') *to++ = *p;
    if (text) *to = 0;
    return text;
}

static char *hints(const char *output, const char *header) {
    FILE *f = bare_open(scratch, "w+b");
    static char text[8192];
    size_t n = 0;
    if (f) {
        bare_advise(f, output, header, NULL);
        rewind(f);
        n = fread(text, 1, sizeof text - 1, f);
        fclose(f);
    }
    text[n] = 0;
    return text;
}

TEST(each_compiler) {
    int wrong = 0;
    for (int i = 0; i < CASES; i++)
        for (int k = 0; k < 3; k++) {
            char end[20];
            snprintf(end, sizeof end, "%s.txt", compilers[k]);
            char *output = read_file(cases[i], end), *want = read_file(cases[i], "hint");
            CHECK(output && *output && want);
            if (!output || !want) { printf("    no file %s.%s\n", cases[i], end); continue; }
            const char *got = hints(output, HEADER);
            wrong += strcmp(got, want) != 0;   /* all of them, before the check ends the test */
            if (strcmp(got, want)) printf("--- %s.%s\n%s--- and not\n%s---\n", cases[i], end, got, want);
        }
    CHECK(!wrong);
}

static char *replace(const char *text, const char *from, const char *to) {
    char *out = calloc(1, strlen(text) * 4 + 1), *at = out;
    while (out && *text) {
        if (!strncmp(text, from, strlen(from))) at += sprintf(at, "%s", to), text += strlen(from);
        else *at++ = *text++;
    }
    return out;
}

/* As a terminal gets it (CMAKE_COLOR_DIAGNOSTICS), with the quotes of a UTF-8 locale, and with the line ends of Windows. */
TEST(colours_and_quotes) {
    char *output = read_file("theme", "gcc.txt"), *want = read_file("theme", "hint");
    char *a = replace(output, "error: ", "\x1b[01;31m\x1b[Kerror: \x1b[m\x1b[K"), *b = replace(a, "'BareTheme'", "\xe2\x80\x98\x1b[01m\x1b[KBareTheme\x1b[m\x1b[K\xe2\x80\x99");
    char *c = replace(b, "[-W", "[\x1b]8;;https://gcc.gnu.org/x\x1b\\-W"), *d = replace(c, "\n", "\r\n");
    CHECK(!strcmp(hints(d, HEADER), want));
}

TEST(says_nothing) {
    char *output = read_file("theme", "gcc.txt");
    CHECK(!*hints(output, "no/such/bare.h"));
    CHECK(!*hints(output, "theme.c"));                      /* a header, but not bare.h */
    CHECK(!*hints("", HEADER));
    CHECK(!*hints("theme.c:6:51: Fehler: 'BareTheme' hat kein Element namens 'warning'\n", HEADER));
    CHECK(!*hints("error: 'BareTheme' has no member named 'warning'\n", HEADER));
    CHECK(!*hints("ld.exe: main.c:(.text+0x1): undefined reference to `bare_label'\n", HEADER));
    /* A ) is missing somewhere before it, and then a name that is there is unknown too. */
    CHECK(!*hints("theme.c:6:9: error: 'bare_text' undeclared (first use in this function)\n", HEADER));
    /* From bare/bare_core.h, which has to be included. */
    CHECK(!*hints("theme.c:6:9: error: implicit declaration of function 'bare_ctx_create'\n", HEADER));
}

/* Without the source there is still what the message itself says. */
TEST(source_is_gone) {
    CHECK(strstr(hints("gone.c:6:9: error: 'BareBox' has no member named 'on_click'\n", HEADER), "if (bare_button(...).clicked) { ... }"));
    CHECK(!*hints("gone.c:6:9: error: lvalue required as left operand of assignment\n", HEADER));
    CHECK(!*hints("gone.c:6:9: error: used struct type value where scalar is required\n", HEADER));
}

static bool says(const char *kind, const char *member, const char *what) {
    char line[300];
    snprintf(line, sizeof line, "gone.c:6:9: error: '%s' has no member named '%s'\n", kind, member);
    const char *got = hints(line, HEADER);
    if (strstr(got, what)) return true;
    printf("    %s", got);
    return false;
}

static bool calls(const char *name, const char *what) {
    char line[300];
    snprintf(line, sizeof line, "gone.c:6:9: error: '%s' undeclared (first use in this function)\n", name);
    const char *got = hints(line, HEADER);
    if (strstr(got, what) && !(what[0] == 0 && got[0])) return true;
    printf("    %s: %s\n", name, got);
    return false;
}

TEST(other_words_for_a_field) {
    CHECK(says("BareBox", "backgroundColor", ": use .color."));
    CHECK(says("BareBox", "border_radius", ": use .radius."));
    CHECK(says("BareBox", "fg", ": use .text_color."));
    CHECK(says("BareTextStyle", "fg", ": use .color."));
    CHECK(says("BareBox", "justify_content", ": use .justify."));
    CHECK(says("BareBox", "minWidth", ": use .min_width."));
    CHECK(says("BareBox", "colour", ": use .color."));
    CHECK(says("BareBox", "heigth", ": use .height."));
    CHECK(says("BareBox", "margin", "use .gap in the box around it"));
    CHECK(says("BareBox", "font_size", ": leave it out: only bare_text has .size."));
    CHECK(says("BareBox", "placeholder", ": leave it out: only bare_input has .placeholder."));
    CHECK(says("BareTextStyle", "width", "put bare_row(.width = ...) { } around this bare_text. Nothing else changes."));
    CHECK(says("BareTextStyle", "onClick", "if (bare_button(...).clicked) { ... }"));
    CHECK(says("BareBox", "text", ": take it out, and put a bare_text(...) with it in the { }. Nothing else changes. It has:"));
    CHECK(says("BareInput", "background", ".style = &bare_theme()->input, .color = ..."));   /* its own .color is the text's */
    CHECK(says("BareColor", "red", ": use .r. It has: r g b a"));
}

TEST(other_names_for_a_call) {
    CHECK(calls("bare_text_field", "use bare_input(buf, cap, ...)"));
    CHECK(calls("bare_check_box", "use bare_checkbox(label, bool *value, ...)"));
    CHECK(calls("bare_mouse_x", "use bare_mouse().x"));
    CHECK(calls("bare_panel", "use bare_column(...) { }"));
    CHECK(calls("bare_end", "leave it out"));
    CHECK(calls("bare_slider_value", "the value is in your own variable"));
    CHECK(calls("bare_xylophone", ""));   /* the compiler may know a better one: GCC says bare_text for bare_tex */
    CHECK(calls("BARE_XYLOPHONE", ""));
    CHECK(calls("bare_value", ". The closest: "));   /* no call's value: nothing stands before it */
    CHECK(calls("BARE_FONT_BOLD", "use BARE_BOLD"));
    CHECK(calls("BARE_KEY_ESC", "use BARE_KEY_ESCAPE"));
    CHECK(calls("BARE_COLOR_RED", "use BARE_HEX(rgb)"));
    CHECK(calls("BareButton", ""));
    CHECK(calls("DrawTextt", ""));       /* perhaps the app's own */
    CHECK(calls("draw", ""));
}

/* What people who come from CSS, React, raylib or Dear ImGui would guess, one a line: "asked | answer", as it stands behind the name. "-": no
 * word of help, "silent": no hint at all. An answer with "use" is obeyed, so each was checked by hand for its meaning, type, axis and sign. */
TEST(guesses) {
    char *all = read_file("guesses", "txt");
    int count = 0, wrong = 0;
    CHECK(all);
    for (char *line = all ? strtok(all, "\n") : NULL; line; line = strtok(NULL, "\n"), count++) {
        char output[300], *bar = strstr(line, " | ");
        if (!bar) { count--; continue; }
        *bar = 0;
        char *dot = strchr(line, '.'), *want = bar + 3;
        if (dot) snprintf(output, sizeof output, "gone.c:6:9: error: '%.*s' has no member named '%s'\n", (int)(dot - line), line, dot + 1);
        else snprintf(output, sizeof output, "gone.c:6:9: error: '%s' undeclared (first use in this function)\n", line);
        char *got = hints(output, HEADER), *name = strchr(got, '"'), *is = name ? strchr(name + 1, '"') + 1 : got, *end = strstr(is, "It has: ");
        if (end) *end = 0;
        end = is + strlen(is);
        while (end > is && strchr(" \n.", end[-1])) *--end = 0;
        if (!*got) is = "silent";
        else if (!*is) is = "-";
        if (*is == ':' || *is == '.') is += 2;
        if (strcmp(is, want)) wrong++, printf("    %s | %s\n      and not: %s\n", line, is, want);
    }
    CHECK(count > 150);
    CHECK(!wrong);
}

/* What the app has beside the theme: a struct with the theme's names for other things. */
static const char app_code[] = "#include \"bare.h\"\ntypedef struct App { BareColor title; BareTextStyle muted; BareBox accent; } App; static App my; static const BareTheme *t; "
                               "static const BareTextStyle *look; static BareColor warm;\n";

/* The messages of GCC, Clang and Visual Studio's compiler (compiler 0-2) for a `given` where a `wanted` must stand: T: a text's .style, B: a box's,
 * C: a colour. at: the column, 0: none. "": it is only a warning there. */
static void say_mixed(char *output, size_t size, int compiler, const char *path, int line, int at, char wanted, char given, bool pointer) {
    const char *star = pointer ? " *" : "", *from = given == 'C' ? "const BareColor" : given == 'B' ? "const BareBox" : "const BareTextStyle";
    const char *to = wanted == 'T' ? "const struct BareTextStyle *" : wanted == 'B' ? "const struct BareBox *" : compiler ? "uint8_t" : "unsigned char";
    bool number = pointer && wanted == 'C';
    *output = 0;
    if (compiler == 2 && number) return;
    if (compiler == 2) snprintf(output, size, "%s(%d): error C2440: 'initializing': %s '%s%s' to '%s'\n", path, line,
                                pointer ? "incompatible types - from" : "cannot convert from", from, star, to);
    else if (compiler) snprintf(output, size, "%s:%d:%d: error: %s '%s' (aka 'x') with an expression of %stype '%s%s' (aka 'const struct x')\n", path, line, at,
                                number ? "incompatible pointer to integer conversion initializing" : pointer ? "incompatible pointer types initializing" : "initializing",
                                to, pointer ? "" : "incompatible ", from, star);
    else if (number) snprintf(output, size, "%s:%d:%d: error: initialization of '%s' from '%s%s' makes integer from pointer without a cast [-Wint-conversion]\n",
                              path, line, at, to, from, star);
    else snprintf(output, size, "%s:%d:%d: error: %s '%s' %s '%s%s' [-Wx]\n", path, line, at,
                  pointer ? "initialization of" : "incompatible types when initializing type", to, pointer ? "from incompatible pointer type" : "using type", from, star);
}

/* The theme's colours, box styles and text styles in each other's place. A line: what is wanted and what was given, as in say_mixed, & for a pointer,
 * ? if only a compiler that says the column can tell; G: t->text_style.muted, a group that the theme hasn't | the app's line, ^ before what is
 * wrong | what is said about it, "-": nothing. */
TEST(mixed_up) {
    char *all = read_file("mixed_table", "txt"), path[600];
    snprintf(path, sizeof path, "%s.c", scratch);
    int count = 0, wrong = 0;
    CHECK(all);
    for (char *line = all ? strtok(all, "\n") : NULL; line; line = strtok(NULL, "\n"), count++) {
        char *code = strstr(line, " | "), *want = code ? strstr(code + 3, " | ") : NULL;
        if (!want) { wrong++; continue; }
        *want = 0, want += 3, *code = 0, code += 3;
        char *mark = strchr(code, '^');
        if (mark) memmove(mark, mark + 1, strlen(mark));
        FILE *f = bare_open(path, "wb");
        if (!f) { wrong++; break; }
        fprintf(f, "%s    %s\n", app_code, code);
        fclose(f);
        for (int k = 0; k < (*line == 'G' ? 1 : 3); k++) {
            char output[1200];
            if (*line == 'G') snprintf(output, sizeof output, "%s:3:5: error: 'BareTheme' has no member named 'text_style'\n", path);
            else say_mixed(output, sizeof output, k, path, 3, mark ? (int)(mark - code) + 5 : 5, line[0], line[1], strchr(line, '&') != NULL);
            if (!*output) continue;
            const char *need = k == 2 && strchr(line, '?') ? "-" : want;
            char *got = hints(output, HEADER), *is = strstr(got, ":3: ");
            got[strcspn(got, "\n")] = 0;
            is = !*got ? "-" : is ? is + 4 : got;
            if (strcmp(is, need)) wrong++, printf("    %s\n%s      %s\n      and not: %s\n", code, output, is, need);
        }
    }
    CHECK(count > 40);
    CHECK(!wrong);
}

/* A wrong statement beside a right one, on its line or the next: whatever the compiler says about the first, no hint may name the second. */
TEST(right_beside_wrong) {
    static const struct { const char *kind, *code, *value; bool sure; } bad[] = {   /* sure: the source alone tells that it is wrong */
        { "TC&", "bare_text(\"a\", .style = &%s);", "t->muted", true },    { "TC", "bare_text(\"a\", .style = %s);", "bare_theme()->accent", true },
        { "TC&", "bare_text(\"a\", .style = &%s);", "warm", true },        { "TC&", "bare_text(\"a\", .style = &%s);", "my.title", false },
        { "TT", "bare_text(\"a\", .style = %s);", "t->body", true },       { "TT", "bare_text(\"a\", .style = %s);", "my.muted", false },
        { "BC&", "bare_row(.style = &%s) {}", "t->surface", true },        { "BC", "bare_row(.style = %s) {}", "my.title", false },
        { "BB", "bare_row(.style = %s) {}", "t->panel", true },            { "BB", "bare_row(.style = %s) {}", "my.accent", false },
        { "BC&", "BareBox q = { .style = &%s };", "t->border", true },     { "CT", "bare_text(\"a\", .color = %s);", "t->heading", true },
        { "CT", "bare_text(\"a\", .color = %s);", "my.muted", false },     { "CT&", "bare_text(\"a\", .color = &%s);", "t->heading", true },
        { "CB", "bare_row(.border_color = %s) {}", "t->panel", true },     { "CB", "bare_row(.color = %s) {}", "my.accent", false },
        { "CB", "bare_row(.hover = { .color = %s }) {}", "t->row", true }, { "CC&", "bare_row(.hover = { .color = &%s }) {}", "t->border", true },
        { "CC&", "bare_text(\"a\", .color = &%s);", "my.title", false },   { "CT", "bare_text(\"a\", .color = %s);", "pick()", false },
        { "TC&", "bare_text(\"a\", .style = %s);", "hue(1)", false },      { "TC&", "const BareTextStyle *p = &%s;", "t->muted", false } };
    static const struct { const char *code, *value; } good[] = {
        { "bare_text(\"b\", .style = &my.muted);", "my.muted" }, { "bare_text(\"b\", .color = my.title);", "my.title" }, { "bare_text(\"b\", .style = &t->title);", "t->title" },
        { "bare_text(\"b\", .style = look);", "look" },          { "bare_text(\"b\", .color = t->text);", "t->text" },   { "bare_text(\"b\", .color = warm);", "warm" },
        { "bare_row(.style = &my.accent) {}", "my.accent" },     { "bare_row(.color = my.title) {}", "my.title" },       { "bare_row(.style = &t->card) {}", "t->card" },
        { "bare_row(.hover = { .color = my.title }) {}", "my.title" }, { "BareTextStyle z = { .style = &my.muted };", "my.muted" },
        { "BareBox z = { .style = &my.accent };", "my.accent" }, { "bare_input(name, 20, .style = &my.accent, .color = my.title);", "my." } };
    char path[600], code[300], output[1200];
    int wrong = 0, silent = 0;
    snprintf(path, sizeof path, "%s.c", scratch);
    for (int i = 0; i < (int)(sizeof bad / sizeof bad[0]); i++)
        for (int g = 0; g < (int)(sizeof good / sizeof good[0]); g++)
            for (int place = 0; place < 4; place++) {   /* before or behind it, on the line or a line of its own */
                if (strstr(bad[i].value, good[g].value)) continue;
                bool first = place & 1, apart = place & 2;
                snprintf(code, sizeof code, bad[i].code, bad[i].value);
                FILE *f = bare_open(path, "wb");
                CHECK(f);
                if (!f) return;
                fprintf(f, "%s    %s%s%s\n", app_code, first ? code : good[g].code, apart ? "\n    " : " ", first ? good[g].code : code);
                fclose(f);
                int line = apart && !first ? 4 : 3, start = first || apart ? 5 : 6 + (int)strlen(good[g].code);
                int value = start + (int)(strstr(code, bad[i].value) - code) - (strchr(bad[i].kind, '&') && !strchr(bad[i].value, '('));
                for (int k = 0; k < 3; k++) {   /* Clang at the start of the call: what a macro does to its column */
                    say_mixed(output, sizeof output, k, path, line, k ? start : value, bad[i].kind[0], bad[i].kind[1], bad[i].kind[2] == '&');
                    if (!*output) continue;
                    const char *got = hints(output, HEADER);
                    char at[20];
                    snprintf(at, sizeof at, ".c:%d: ", line);
                    if (!*got && bad[i].sure) silent++, printf("    nothing about %s   beside   %s\n", code, good[g].code);
                    if (*got && (strstr(got, good[g].value) || !strstr(got, at))) wrong++, printf("    %s   beside   %s\n%s", code, good[g].code, got);
                }
            }
    CHECK(!wrong);
    CHECK(!silent);
}

/* A message that says little: what the line shows decides. */
TEST(syntax) {
    static const struct { const char *code, *message, *want; } lines[] = {
        { "bare_button(\"a\").clicked = on_start;", "'on_start' undeclared (first use in this function)", ": .clicked is an answer" },
        { "bare_button(\"a\").clicked = bare_button_clicked;", "'bare_button_clicked' undeclared", ": .clicked is an answer" },
        { "bare_button(\"a\").clicked = bare_start_clicked; } void bare_start_clicked(void) {", "'bare_start_clicked' undeclared", ": .clicked is an answer" },
        { "if (bare_button(\"a\").clicked == bare_button_clicked) n++;", "'bare_button_clicked' undeclared", "use bare_button(...).clicked" },
        { "if (bare_button(\"a\").clicked) n = on_start;", "'on_start' undeclared", NULL },
        { "n = &n++;", "lvalue required as unary '&' operand", NULL },
        { "bare_button(\"a\").clicked = [&]() { n = 1; };", "expected expression", ": .clicked is an answer" },
        { "bare_button(\"a\").clicked = ;", "expected expression before ';' token", NULL },
        { "n = [1];", "expected expression before '[' token", NULL },
        { "bare_checkbox(\"a\", .width = 40);", "expected expression before '.' token", "\"bool *value\" is missing before .width: bare_checkbox(label, bool *value, ...)" },
        { "bare_slider(&n, 0, .width = 40);", "expected expression", "\"hi\" is missing before .width: bare_slider(float *value, lo, hi, ...)" },
        { "bare_slider(&n, .width = 40);", "expected expression", "\"lo, hi\" is missing before .width: bare_slider(float *value, lo, hi, ...)" },
        { "bare_slider(&n, 0, , .width = 40);", "expected expression", NULL },
        { "bare_checkbox(\"a\", &on, .width = );", "expected expression", NULL },
        { "bare_row(.width = 40, .pad = { .left = }) {", "expected expression", NULL },
        { "print(\"a\", .width = 40);", "expected expression", NULL },
        { "const char *a = bare_fmt(\"a\", .width = 40);", "expected expression", ": bare_fmt(...) takes no fields\n" },
        { "bare_button(bare_fmt(\"Add %d\", n, .size = 18));", "expected expression", ": bare_fmt(...) takes no fields\n" },
        { "bare_slider(&n, 0, 1, .label = bare_fmt(\"a\", .size = 18));", "expected expression", ": bare_fmt(...) takes no fields\n" },
        { "bare_text(bare_fmt(\"a\", .size = 18));", "expected expression", ": .size is for bare_text(...): it goes behind the ) of bare_fmt(...)\n" },
        { "bare_textf(\"%d\", n, .width = 90);", "expected expression", ": bare_textf(...) takes no fields\n" },
        { "bare_textf(\"%d\", n, .size = 90);", "expected expression", ": bare_textf(...) takes no fields. Write bare_text(bare_fmt(...), .size = ...)\n" },
        { "bare_list_item(\"a\", .selected = true);", "expected expression", ": write the value itself in its place, without .selected =: bare_list_item(label, bool selected, ...)\n" },
        { "bare_button(.label = \"x\");", "expected expression", ": write the value itself in its place, without .label =: bare_button(label, ...)\n" },
        { "bare_input(celsius, 20);", "passing argument 1 of 'bare_input_' makes pointer from integer without a cast", NULL },
        { "static Note draft; bare_input(draft, sizeof draft);", "incompatible type for argument 1 of 'bare_input_'", NULL },
        { "bool done; bare_input(done, sizeof done);", "passing argument 1 of 'bare_input_' makes pointer from integer without a cast", NULL },
        { "STR(name); set_name(5); bare_input(name, sizeof name);", "incompatible integer to pointer conversion passing 'int' to parameter of type 'char *'", NULL },
        { "int a = f(b, c), *d, total; bare_input(total, 20);", "passing 'int' to parameter of incompatible type 'char *'", "and \"total\" is none" },
        { "int a = 1, *total; bare_input(total, 20);", "passing 'int *' to parameter of incompatible type 'char *'", NULL },
        { "float x; } void g(char *x) { bare_input(x, 20);", "passing 'float' to parameter of incompatible type 'char *'", NULL },
        { "int n = 0; bare_input(n, sizeof n);", "passing argument 1 of 'bare_input_' makes pointer from integer without a cast", "and \"n\" is none" },
        { "bare_input(&n, sizeof n);", "passing argument 1 of 'bare_input_' makes pointer from integer without a cast", NULL },
        { "bare_input(list[n], 20);", "passing argument 1 of 'bare_input_' makes pointer from integer without a cast", NULL },
        { "char name[20]; bare_input(name, 20); strcpy(n, name);", "incompatible integer to pointer conversion passing 'int' to parameter of type 'char *'", NULL },
        { "strcpy(n, name);", "incompatible integer to pointer conversion passing 'int' to parameter of type 'char *'", NULL },
    };
    char path[600], output[900];
    int wrong = 0;
    snprintf(path, sizeof path, "%s.c", scratch);
    for (int i = 0; i < (int)(sizeof lines / sizeof lines[0]); i++) {
        FILE *f = bare_open(path, "wb");
        CHECK(f);
        if (!f) return;
        fprintf(f, "    %s\n", lines[i].code);
        fclose(f);
        snprintf(output, sizeof output, "%s:1:9: error: %s\n", path, lines[i].message);
        const char *got = hints(output, HEADER);
        bool right = lines[i].want ? strstr(got, lines[i].want) != NULL : !*got;
        if (!right) wrong++, printf("    %s\n      %s\n", lines[i].code, got);
    }
    CHECK(!wrong);
}

/* What the hint makes of the line itself. A model that obeys it to the letter must not lose a part of its program. */
TEST(nothing_is_lost) {
    static const char *const lines[][3] = {
        { "bare_text(\"a\", .padding = n * 2, .size = 9);", "BareTextStyle padding", ": take it out, and put bare_row(.padding = n * 2) { } around this bare_text. N" },
        { "bare_text(\"a\", .maxWidth = 90);", "BareTextStyle maxWidth", "put bare_row(.max_width = 90) { } around this bare_text. N" },
        { "bare_span(\"a\", .label = \"b\");", "BareTextStyle label", ": leave it out: a text is its own name." },
        { "bare_span(\"a\", .padding = 4);", "BareTextStyle padding", ": leave it out, a span flows with its paragraph." },
        { "bare_span(\"a\", .hover = { .color = t->accent });", "BareTextStyle hover", ": leave it out, a span flows with its paragraph." },
        { "bare_span(\"a\", .margin = 4);", "BareTextStyle margin", ": leave it out, a span flows with its paragraph." },
        { "bare_text(\"a\", .hover = { .color = t->accent });", "BareTextStyle hover", ": take it out, and put bare_row(.hover = { .text_color = t->accent }) { } around this bare_text. N" },
        { "bare_text(\"a\", .color = t->muted, .size = 9, .press = { .shadow = { .color = t->text }, .color = t->accent });", "BareTextStyle press",
          ": take .color and .press out, and put bare_row(.text_color = t->muted, .press = { .shadow = { .color = t->text }, .text_color = t->accent }) { } around this bare_text. N" },
        { "bare_text(\"a\", .border = 1, .size = 9,\n    .border_color = t->border);", "BareTextStyle border",
          ": take .border and .border_color out, and put bare_row(.border = 1, .border_color = t->border) { } around this bare_text. N" },
        { "BareTextStyle s = { .width = 90, .size = 9 };", "BareTextStyle width", ": take it out, and put bare_row(.width = 90) { } around the bare_text that uses it. N" },
        { "bare_text(\"a\", .hidden = done);", "BareTextStyle hidden", ": take it out, and put the whole call in an if: if (!done) { ... } It" },
        { "bare_row(.gap = 4, .hidden = n > 3) {}", "BareBox hidden", ": take it out, and put the whole call in an if: if (!(n > 3)) { ... } It" },
        { "bare_button(\"a\", .visible = open);", "BareBox visible", ": take it out, and put the whole call in an if: if (open) { ... } It" },
        { "bare_text(\"a\", .width = 90); bare_text(\"b\", .width = 80);", "BareTextStyle width", "put bare_row(.width = ...) { } around" },
        { "bare_text(\"a\", .image = load(\"b\"));", "BareTextStyle image", "put bare_row(.image = ...) { } around" },
        { "bare_row(.width = 90, .text = \"a\") {}", "BareBox text", "put a bare_text(...) with it in the { } of this bare_row. N" },
        { "bare_box(.width = 90, .text = \"a\");", "BareBox text", ": bare_box has no { }. Make it a bare_row(...) { } with all its other fields, and put its text in a bare_text(...) in the { } It" },
        { "bare_row(.font_size = 20) {}", "BareBox font_size", ": take it out, and give the bare_text in its { } .size. It" },
        { "bare_row(.bold = true) {}", "BareBox bold", ": that is for the bare_text in its { }: use .weight = BARE_BOLD. It" },
        { "bare_button(\"a\", .bold = true);", "BareBox bold", ": leave it out: only bare_text has that. It" } };
    char path[600], output[900], *obeyed = read_file("obeyed", "c");
    CHECK(obeyed);
    snprintf(path, sizeof path, "%s.c", scratch);
    for (int i = 0; i < (int)(sizeof lines / sizeof lines[0]); i++) {
        FILE *f = bare_open(path, "wb");
        CHECK(f);
        if (!f || !obeyed) return;
        fprintf(f, "    %s\n", lines[i][0]);
        fclose(f);
        const char *member = strchr(lines[i][1], ' ');
        snprintf(output, sizeof output, "%s:1:5: error: '%.*s' has no member named '%s'\n", path, (int)(member - lines[i][1]), lines[i][1], member + 1);
        const char *got = hints(output, HEADER);
        bool right = strstr(got, lines[i][2]) != NULL;
        if (!right) printf("    %s\n      %s\n", lines[i][0], got);
        CHECK(right);
        /* What it says to write is in obeyed.c, which the compiler reads. */
        const char *code = strstr(got, "bare_row(."), *end = code ? strstr(code, " { }") : NULL;
        if (!code && (code = strstr(got, "if (")) != NULL) end = strstr(code, " { ...");
        if (!code || !end || strstr(code, "= ...)") || !strncmp(code, "bare_row(...", 12)) continue;
        code = bare_piece(code, end);
        if (!strstr(obeyed, code)) printf("    obeyed.c hasn't got %s\n", code);
        CHECK(strstr(obeyed, code));
    }
}

/* Each field of a call is an error of its own, and the first hint has them all. */
TEST(one_row_for_all) {
    char path[600], output[2400];
    snprintf(path, sizeof path, "%s.c", scratch);
    FILE *f = bare_open(path, "wb");
    CHECK(f);
    if (!f) return;
    fprintf(f, "bare_text(\"a\", .border = 1, .border_color = red, .radius = 4); bare_text(\"b\", .gap = 2);\n");
    fclose(f);
    static const struct { const char *name; int column; } fields[] = { { "border", 17 }, { "border_color", 30 }, { "radius", 51 }, { "gap", 80 } };
    *output = 0;
    for (int i = 0; i < 4; i++)
        snprintf(output + strlen(output), sizeof output - strlen(output), "%s:1:%d: error: 'BareTextStyle' has no member named '%s'\n", path, fields[i].column, fields[i].name);
    const char *got = hints(output, HEADER), *second = strchr(got, '\n');
    CHECK(strstr(got, "take .border, .border_color and .radius out, and put bare_row(.border = 1, .border_color = red, .radius = 4) { } around"));
    CHECK(second && strstr(second, "take it out, and put bare_row(.gap = 2) { } around"));
    CHECK(second && !strchr(second + 1, '\n')[1]);
}

/* The letters' colour is told once, wherever it stands: the row has it, or its look could not change it. */
TEST(letters_in_a_look) {
    static const char *const lines[][3] = {   /* the fields that the compiler is about, in its order; what the only hint says */
        { "bare_text(\"a\", .text_color = t->muted, .hover = { .color = t->accent });", "text_color hover",
          ": take .text_color and .hover out, and put bare_row(.text_color = t->muted, .hover = { .text_color = t->accent }) { } around this bare_text. N" },
        { "bare_text(\"a\", .hover = { .color = t->accent }, .animate = BARE_EASE(0.3f, BARE_EASE_OUT));", "hover",
          ": take .hover and .animate out, and put bare_row(.hover = { .text_color = t->accent }, .animate = BARE_EASE(0.3f, BARE_EASE_OUT)) { } around this bare_text. N" },
        { "bare_text(\"a\", .color = t->muted, .hover = { .color = t->accent });", "hover *color",
          ": take .color and .hover out, and put bare_row(.text_color = t->muted, .hover = { .text_color = t->accent }) { } around this bare_text. N" },
        { "bare_text(\"a\", .border = 1, .animate = BARE_EASE(0.3f, BARE_EASE_OUT));", "border", ": take it out, and put bare_row(.border = 1) { } around this bare_text. N" },
        { "bare_text(\"a\", .text_color = t->muted);", "text_color", ": use .color." },
        { "bare_span(\"a\", .text_color = t->muted, .hover = { .color = t->accent });", "text_color", ": use .color." } };
    char path[600], output[1600], *obeyed = read_file("obeyed", "c");
    CHECK(obeyed);
    snprintf(path, sizeof path, "%s.c", scratch);
    for (int i = 0; i < (int)(sizeof lines / sizeof lines[0]); i++) {
        FILE *f = bare_open(path, "wb");
        CHECK(f);
        if (!f || !obeyed) return;
        fprintf(f, "    %s\n", lines[i][0]);
        fclose(f);
        *output = 0;
        for (const char *name = lines[i][1]; *name; name += strcspn(name, " "), name += *name == ' ') {   /* *: of the BareColor that a compiler takes it for */
            bool inner = *name == '*';
            name += inner;
            snprintf(output + strlen(output), sizeof output - strlen(output), "%s:1:5: error: '%s' has no member named '%.*s'\n", path,
                     inner ? "BareColor" : "BareTextStyle", (int)strcspn(name, " "), name);
        }
        const char *got = hints(output, HEADER), *end = strchr(got, '\n');
        bool right = strstr(got, lines[i][2]) && end && !end[1];
        if (!right) printf("    %s\n      %s\n", lines[i][0], got);
        CHECK(right);
        const char *code = strstr(got, "bare_row(."), *stop = code ? strstr(code, " { } around") : NULL;
        if (stop) CHECK(strstr(obeyed, bare_piece(code, stop)));
    }
}

/* A field of another call on the same line still gets its hint. */
TEST(a_look_hides_no_other_call) {
    char path[600], output[1600];
    snprintf(path, sizeof path, "%s.c", scratch);
    FILE *f = bare_open(path, "wb");
    CHECK(f);
    if (!f) return;
    fprintf(f, "bare_text(\"a\", .hover = { .color = red }); use((BareColor){ .color = 1 });\n");
    fclose(f);
    snprintf(output, sizeof output, "%s:1:17: error: 'BareTextStyle' has no member named 'hover'\n%s:1:62: error: 'BareColor' has no member named 'color'\n", path, path);
    CHECK(strstr(hints(output, HEADER), "BareColor has no \"color\""));
}

/* What the app does with a new text isn't lost: its { } stay. */
TEST(a_number_in_an_if) {
    static const char *const lines[][2] = {
        { "if (bare_input(v, 20).changed) { n++; }", "Then: bare_input(v_text, sizeof v_text, ...) in the if, and in its { }: v = atof(v_text);\n" },
        { "if (open && bare_input(v, 20).submitted) { n++; }", "Then: bare_input(v_text, sizeof v_text, ...) in the if, and in its { }: v = atof(v_text);\n" },
        { "if (open) bare_input(v, 20);", "Then: if (bare_input(v_text, sizeof v_text, ...).changed) v = atof(v_text);\n" },
        { "bare_input(v, 20);", "Then: if (bare_input(v_text, sizeof v_text, ...).changed) v = atof(v_text);\n" } };
    char path[600], output[900];
    snprintf(path, sizeof path, "%s.c", scratch);
    for (int i = 0; i < 4; i++) {
        FILE *f = bare_open(path, "wb");
        CHECK(f);
        if (!f) return;
        fprintf(f, "float v = 1;\n    %s\n", lines[i][0]);
        fclose(f);
        snprintf(output, sizeof output, "%s:2:9: error: incompatible type for argument 1 of 'bare_input_'\n", path);
        const char *got = hints(output, HEADER);
        if (!strstr(got, lines[i][1])) printf("    %s\n      %s\n", lines[i][0], got);
        CHECK(strstr(got, lines[i][1]));
    }
}

/* A function of C whose header isn't there. */
TEST(headers) {
    static const char *const lines[][3] = {
        { "n = atoi(s);", "implicit declaration of function 'atoi'", ": atoi is C's own. Put this line at the top of cc_messages.txt.c: #include <stdlib.h>\n" },
        { "n = strlen(s);", "call to undeclared library function 'strlen' with type 'unsigned long (const char *)'", "#include <string.h>\n" },
        { "n = isdigit(*s);", "call to undeclared function 'isdigit'", "#include <ctype.h>\n" },
        { "n = floor(x);", "implicit declaration of function 'floor'", "#include <math.h>\n" },
        { "n = strcmp(a, b);", "implicit declaration of function 'atof'\ncc.c:1:2: error: implicit declaration of function 'strcmp'", "atof is C's own. Put this line" },
        { "n = RAND_MAX;", "'RAND_MAX' undeclared", "#include <stdlib.h>\n" },
        { "n = remove(s);", "implicit declaration of function 'remove'", NULL },          /* a word that apps use themselves */
        { "time = 3;", "'time' undeclared", NULL },                                     /* a variable is missing */
        { "n = round(x); } static int round(int x) {", "implicit declaration of function 'round'", NULL },
        { "\n#include <math.h>\n floor(x);", "implicit declaration of function 'floor'", NULL } };
    char path[600], output[900];
    snprintf(path, sizeof path, "%s.c", scratch);
    for (int i = 0; i < (int)(sizeof lines / sizeof lines[0]); i++) {
        FILE *f = bare_open(path, "wb");
        CHECK(f);
        if (!f) return;
        fprintf(f, "    %s\n", lines[i][0]);
        fclose(f);
        snprintf(output, sizeof output, "%s:1:9: error: %s\n", path, lines[i][1]);
        const char *got = hints(output, HEADER);
        bool right = lines[i][2] ? strstr(got, lines[i][2]) != NULL : !*got;
        if (!right) printf("    %s\n      %s\n", lines[i][0], got);
        CHECK(right);
    }
}

/* t->danger: with the field that it was for, and without one if that isn't clear. */
TEST(missing_colours) {
    static const char *const lines[][2] = {
        { "bare_row(.border_color = t->danger) {}", "Write .border_color = BARE_RGB(220, 60, 60). It" },
        { "bare_button(\"a\", .text_color = bare_theme()->danger);", "Write .text_color = BARE_RGB(220, 60, 60). It" },
        { "bare_row(.hover = { .color = t->danger }) {}", "Write .color = BARE_RGB(220, 60, 60). It" },
        { "bare_text(\"a\", .style = &t->danger);", "Write .color = BARE_RGB(220, 60, 60). It" },
        { "bare_button(\"a\", .style = &t->danger);", "Write .color = BARE_RGB(220, 60, 60) for the background, or .text_color = BARE_RGB(220, 60, 60) for what is in it. It" },
        { "BareColor c = t->danger;", "no such colour. Write BARE_RGB(220, 60, 60). It" },
        { "bare_text(\"a\", .color = bad ? t->danger : t->text);", "no such colour. Write BARE_RGB(220, 60, 60). It" },
        { "bare_row(.color = t->danger, .border_color = t->danger) {}", "no such colour. Write BARE_RGB(220, 60, 60). It" },
        { "bare_row(.color = my.danger, .border_color = t->danger) {}", "Write .border_color = BARE_RGB(220, 60, 60). It" } };
    char path[600], output[900];
    snprintf(path, sizeof path, "%s.c", scratch);
    for (int i = 0; i < (int)(sizeof lines / sizeof lines[0]); i++) {
        FILE *f = bare_open(path, "wb");
        CHECK(f);
        if (!f) return;
        fprintf(f, "%s    %s\n", app_code, lines[i][0]);
        fclose(f);
        snprintf(output, sizeof output, "%s:3:9: error: 'BareTheme' has no member named 'danger'\n", path);
        const char *got = hints(output, HEADER);
        bool right = strstr(got, lines[i][1]) != NULL;
        if (!right) printf("    %s\n      %s\n", lines[i][0], got);
        CHECK(right);
    }
}

/* `card` may be the app's own style, whatever the theme has. */
TEST(own_style) {
    const char *output = "own_style.c:%d:%d: error: incompatible types when initializing type 'const struct BareBox *' using type 'BareBox'\n";
    char line[300];
    static const char *const want[] = { ".style = &card\n", ".style = &app.card\n", ".style = &bare_theme()->card\n", "", "" };
    for (int i = 0; i < 5; i++) {
        snprintf(line, sizeof line, output, 10 + i * 10, i == 1 ? 36 : 23);   /* the column of what is behind .style = */
        const char *got = hints(line, HEADER);
        CHECK(*want[i] ? strstr(got, want[i]) != NULL : !*got);
    }
}

/* Two calls on a line, and what comes before them. */
TEST(which_call) {
    CHECK(strstr(hints("own_style.c:60:9: error: 'BareInput' has no member named 'on_submit'\n", HEADER), "if (bare_input(...).submitted)"));
    CHECK(strstr(hints("own_style.c:61:9: error: 'BareTextStyle' has no member named 'on_click'\n", HEADER), "if (bare_button(...).clicked)"));
}

/* windows.h has these too, and the app may call its own. */
TEST(names_of_windows) {
    CHECK(calls("PlaySound", "if you mean raylib's PlaySound, it isn't in Bare: use bare_sound_play(sound, volume)"));
    CHECK(calls("CloseWindow", "if you mean raylib's"));
}

/* Several megabytes of warnings before the first error. */
TEST(long_output) {
    static const char warning[] = "main.c:7:1: warning: unused variable 'x' [-Wunused-variable]\n";
    size_t n = sizeof warning - 1, count = 60000;
    char *all = malloc(n * count + 200);
    if (!all) return;
    for (size_t i = 0; i < count; i++) memcpy(all + i * n, warning, n);
    strcpy(all + n * count, "gone.c:6:9: error: 'bare_label' undeclared (first use in this function)\n");
    clock_t from = clock();
    CHECK(strstr(hints(all, HEADER), "use bare_text(str, ...)"));
    CHECK((double)(clock() - from) / CLOCKS_PER_SEC < 3);   /* it was 15 s */
    free(all);
}

/* Thousands of errors, as one missing brace makes them. Each would be looked up in the whole source, so only the first 200 count. */
TEST(many_errors) {
    char *all = malloc(202 * 100);
    if (!all) return;
    for (int own = 199; own < 201; own++) {
        size_t n = 0;
        for (int i = 0; i < own; i++) n += (size_t)sprintf(all + n, "gone.c:%d:9: error: 'mine_%d' undeclared (first use in this function)\n", i + 1, i);
        strcpy(all + n, "gone.c:300:9: error: 'bare_label' undeclared (first use in this function)\n");
        const char *got = hints(all, HEADER);
        CHECK(own < 200 ? strstr(got, "use bare_text(str, ...)") != NULL : !*got);
    }
    free(all);
}

/* One mistake in a loop's worth of lines: what has its hint already costs nothing, so it takes no place of another's. Up to a limit. */
TEST(many_repeats) {
    static const struct { const char *what; int times; bool found; } rows[] = {
        { "'bare_label' undeclared", 300, true }, { "implicit declaration of function 'printf'", 300, true },
        { "'bare_label' undeclared", 4990, true }, { "'bare_label' undeclared", 5000, false } };
    char *all = malloc(5001 * 100);
    if (!all) return;
    for (int r = 0; r < 4; r++) {
        size_t n = 0;
        for (int i = 0; i < rows[r].times; i++)
            n += (size_t)sprintf(all + n, "gone.c:%d:9: error: %s (first use in this function)\n", i + 1, rows[r].what);
        strcpy(all + n, "gone.c:9000:9: error: 'bare_buton' undeclared (first use in this function)\n");
        CHECK((strstr(hints(all, HEADER), "Bare has no \"bare_buton\"") != NULL) == rows[r].found);
    }
    free(all);
}

/* Whatever a compiler prints: it may be cut anywhere, and be about a line that isn't there. */
TEST(broken_output) {
    char *all = read_file("style", "gcc.txt");
    size_t n = strlen(all);
    for (size_t cut = 0; cut < n; cut += n / 23 + 1) {
        char *part = bare_piece(all, all + n);
        memcpy(part, all, cut);
        part[cut] = 0;
        hints(part, HEADER);
        free(part);
    }
    hints("assign.c:99999:1: error: lvalue required as left operand of assignment\nassign.c:0:0: error: expression is not assignable\n"
          "assign.c:-3: error: '' has no member named ''\nassign.c(1,: error C2039: ''\n: error: \n(: error C1: x\n", HEADER);
    CHECK(true);
}

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    scratch = argv[1];
    RUN(each_compiler);
    RUN(colours_and_quotes);
    RUN(says_nothing);
    RUN(source_is_gone);
    RUN(other_words_for_a_field);
    RUN(other_names_for_a_call);
    RUN(guesses);
    RUN(mixed_up);
    RUN(right_beside_wrong);
    RUN(missing_colours);
    RUN(nothing_is_lost);
    RUN(one_row_for_all);
    RUN(letters_in_a_look);
    RUN(a_look_hides_no_other_call);
    RUN(a_number_in_an_if);
    RUN(headers);
    RUN(syntax);
    RUN(own_style);
    RUN(which_call);
    RUN(names_of_windows);
    RUN(long_output);
    RUN(many_errors);
    RUN(many_repeats);
    RUN(broken_output);
    return test_report();
}
