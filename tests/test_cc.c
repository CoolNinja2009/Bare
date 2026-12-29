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
                                     "raylib", "imgui", "condition", "to_bool", "assign", "own", "mixed", "mixed_color", "callback", "number", "brackets" };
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
    CHECK(says("BareBox", "font_size", ": only bare_text has .size."));
    CHECK(says("BareBox", "placeholder", ": only bare_input has .placeholder."));
    CHECK(says("BareTextStyle", "width", "bare_row(.width = ...) { bare_text(...); }"));
    CHECK(says("BareTextStyle", "onClick", "if (bare_button(...).clicked) { ... }"));
    CHECK(says("BareBox", "text", ": put a text in it: bare_row(...) { bare_text(...); } It has:"));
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
    CHECK(calls("bare_xylophone", "and nothing close to it"));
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
        else if (!*is || !strcmp(is, ", and nothing close to it")) is = "-";
        if (*is == ':' || *is == '.') is += 2;
        if (strcmp(is, want)) wrong++, printf("    %s | %s\n      and not: %s\n", line, is, want);
    }
    CHECK(count > 150);
    CHECK(!wrong);
}

/* The theme's colours, box styles and text styles in each other's place. A line: what stands where (T, B: a .style of a text, of a box; C: a colour;
 * then what was given, and & if a pointer; G: t->text_style.muted, a group that the theme hasn't) | the app's line | what is said about it, "-": nothing. */
TEST(mixed_up) {
    static const char *const forms[] = {   /* as GCC, Clang and Visual Studio say it: place, wanted type, given type */
        "%s:3:9: error: %s '%s' %s '%s%s' [-Wx]\n",
        "%s:3:9: error: %s '%s' (aka 'x') %s '%s%s' (aka 'const struct x')\n",
        "%s(3): error C2440: 'initializing': %s '%s%s' to '%s'\n" };
    char *all = read_file("mixed_table", "txt"), path[600];
    snprintf(path, sizeof path, "%s.c", scratch);
    int count = 0, wrong = 0;
    CHECK(all);
    for (char *line = all ? strtok(all, "\n") : NULL; line; line = strtok(NULL, "\n"), count++) {
        char *code = strstr(line, " | "), *want = code ? strstr(code + 3, " | ") : NULL;
        if (!want) { wrong++; continue; }
        *want = 0, want += 3, code += 3;
        FILE *f = bare_open(path, "wb");
        if (!f) { wrong++; break; }
        fprintf(f, "#include \"bare.h\"\n\n    %s\n", code);
        fclose(f);
        bool pointer = line[2] == '&';
        const char *star = pointer ? " *" : "", *given = line[1] == 'C' ? "const BareColor" : line[1] == 'B' ? "const BareBox" : "const BareTextStyle";
        for (int k = 0; k < (*line == 'G' ? 1 : 3); k++) {
            if (k == 2 && pointer && *line == 'C') continue;   /* there it is only a warning */
            const char *to = *line == 'T' ? "const struct BareTextStyle *" : *line == 'B' ? "const struct BareBox *" : k ? "uint8_t" : "unsigned char";
            char output[1200];
            if (*line == 'G') snprintf(output, sizeof output, "%s:3:9: error: 'BareTheme' has no member named 'text_style'\n", path);
            else if (k == 2) snprintf(output, sizeof output, forms[2], path, pointer && *line != 'C' ? "incompatible types - from" : "cannot convert from", given, star, to);
            else if (pointer && *line == 'C') snprintf(output, sizeof output, k ? "%s:3:9: error: incompatible pointer to integer conversion initializing '%s' (aka 'x') with an "
                                                       "expression of type '%s%s' (aka 'const struct x')\n" : "%s:3:9: error: initialization of '%s' from '%s%s' makes integer from "
                                                       "pointer without a cast [-Wint-conversion]\n", path, to, given, star);
            else if (pointer) snprintf(output, sizeof output, forms[k], path, k ? "incompatible pointer types initializing" : "initialization of", to,
                                       k ? "with an expression of type" : "from incompatible pointer type", given, star);
            else snprintf(output, sizeof output, forms[k], path, k ? "initializing" : "incompatible types when initializing type", to,
                          k ? "with an expression of incompatible type" : "using type", given, star);
            char *got = hints(output, HEADER), *is = strstr(got, ":3: ");
            got[strcspn(got, "\n")] = 0;
            is = !*got ? "-" : is ? is + 4 : got;
            if (strcmp(is, want)) wrong++, printf("    %s\n%s      %s\n      and not: %s\n", code, output, is, want);
        }
    }
    CHECK(count > 20);
    CHECK(!wrong);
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
        { "const char *a = bare_fmt(\"a\", .width = 40);", "expected expression", NULL },
        { "bare_input(n, sizeof n);", "passing argument 1 of 'bare_input_' makes pointer from integer without a cast", "and \"n\" is none" },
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

/* `card` may be the app's own style, whatever the theme has. */
TEST(own_style) {
    const char *output = "own_style.c:%d:9: error: incompatible types when initializing type 'const struct BareBox *' using type 'BareBox'\n";
    char line[300];
    static const char *const want[] = { ".style = &card\n", ".style = &app.card\n", ".style = &bare_theme()->card\n", "", "" };
    for (int i = 0; i < 5; i++) {
        snprintf(line, sizeof line, output, 10 + i * 10);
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
    RUN(syntax);
    RUN(own_style);
    RUN(which_call);
    RUN(names_of_windows);
    RUN(long_output);
    RUN(broken_output);
    return test_report();
}
