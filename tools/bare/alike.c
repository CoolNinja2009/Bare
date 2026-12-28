#include "alike.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

/* What people and models write from other libraries. The left side is without _ and capitals. Every name on the right is looked for in
 * bare.h before it is said (real), so a change there makes a line silent and not wrong. */
static const struct { const char *words, *names, *kinds; } fields[] = {   /* kinds: only in these structs; else in any */
    { "fontsize textsize fontheight", "size", NULL },
    { "background backgroundcolor bg bgcolor fill fillcolor backcolor bgcolour", "color", "BareBox BareLook" },
    { "foreground fg fontcolor fgcolor textcolour foregroundcolor", "text_color color", NULL },
    { "borderradius cornerradius corner corners rounded rounding roundness", "radius", NULL },
    { "borderwidth outline stroke strokewidth borderthickness", "border", NULL },
    { "outlinecolor strokecolor", "border_color", NULL },
    { "fontweight bold", "weight", NULL },
    { "fontstyle", "italic", NULL },
    { "fontfamily fontname", "font", NULL },
    { "boxshadow elevation dropshadow", "shadow", NULL },
    { "spacing itemspacing rowgap columngap", "gap", NULL },
    { "alignitems valign verticalalign halign textalign alignment", "align", NULL },
    { "justifycontent", "justify", NULL },
    { "overflow scrollable", "scroll clip", NULL },
    { "alpha transparency", "opacity", NULL },
    { "enabled isenabled", "disabled", NULL },
    { "hint placeholdertext", "placeholder", NULL },
    { "ispassword secret", "password", NULL },
    { "readonly", "read_only", NULL },
    { "rows", "lines", NULL },
    { "linespacing", "line_height", NULL },
    { "underlined", "underline", NULL },
    { "strikethrough", "strike", NULL },
    { "src picture icon texture", "image", NULL },
    { "transition animation", "animate", NULL },
    { "w", "width", NULL },
    { "h", "height", NULL },
    { "red", "r", NULL }, { "green", "g", NULL }, { "blue", "b", NULL },
};

/* For what the name alone doesn't say enough. kind: only for this struct. */
static const struct { const char *words, *kind, *note; } field_notes[] = {
    { "margin margintop marginbottom marginleft marginright", NULL, "use .gap in the box around it, or .padding" },
    { "direction flexdirection orientation", "BareBox", "call bare_row or bare_column for that" },
    { "flex flexgrow expand fillwidth", "BareBox", "use .width = BARE_GROW or .height = BARE_GROW" },
    { "visible isvisible hidden display show", NULL, "leave the call out while it isn't shown: if (shown) bare_box(...);" },
    { "left top right bottom", "BareBox", "use .position = BARE_ABSOLUTE with .anchor, .x and .y" },
};

static const struct { const char *words, *note; } name_notes[] = {   /* whole words of the name */
    { "event events callback handler listener", "there are no events. In each frame ask what a call gives back, as in "
      "if (bare_button(...).clicked) { ... }" },
    { "click clicked", "ask what a call gives back, as in if (bare_button(...).clicked) { ... }" },
    { "update render present flush refresh begin end", "leave it out: while (bare_frame()) { ... } does it" },
    { "gray grey red green blue yellow orange purple pink brown cyan magenta", "use BARE_HEX(rgb) or BARE_RGB(r, g, b)" },
    { "transparent", "use BARE_CLEAR" },
    { "separator divider", "use bare_box(.width = BARE_GROW, .height = 1, .color = bare_theme()->border)" },
};

/* Read before a name is taken apart. */
static const struct { const char *words, *name; } calls[] = {
    { "label heading title paragraphtext", "bare_text" },
    { "textfield textbox textinput inputtext inputfield inputbox edit entry", "bare_input" },
    { "panel div container vbox group view", "bare_column" },
    { "hbox", "bare_row" },
    { "toggle switch", "bare_checkbox" },
    { "print printf", "bare_textf" },
    { "sprintf format", "bare_fmt" },
    { "clear clearbackground", "bare_background" },
    { "timer", "bare_every" },
};
static const char font_note[] = "each text has its own .size and .font. Without .font it is Inter";

static const struct { const char *from, *to; } words[] = {
    { "return", "enter" }, { "esc", "escape" }, { "control", "ctrl" }, { "command", "super" }, { "del", "delete" },
    { "colour", "color" }, { "centre", "center" }, { "middle", "center" }, { "fill", "grow" }, { "full", "grow" }, { "auto", "fit" },
    { "textfield", "input" }, { "textbox", "input" }, { "field", "input" }, { "toggle", "checkbox" }, { "switch", "checkbox" },
};

/* raylib's and raygui's names, and Dear ImGui's behind "ImGui::" (or ig, in C). Without a note: nothing here is close. */
static const struct { bool imgui; const char *words, *note; } foreign[] = {
    { false, "InitWindow", "use bare_window(width, height, title)" },
    { false, "WindowShouldClose", "the loop is while (bare_frame()) { ... }" },
    { false, "BeginDrawing EndDrawing", "leave it out: while (bare_frame()) { ... } does it" },
    { false, "SetTargetFPS", "leave it out: bare_frame waits by itself" },
    { false, "CloseWindow", "use bare_quit() after the loop" },
    { false, "ClearBackground", "use bare_background(color)" },
    { false, "DrawText DrawTextEx GuiLabel", "use bare_text(str, ...)" },
    { false, "DrawRectangle DrawRectangleRec DrawRectangleV DrawRectangleRounded DrawRectangleLines", "use bare_box(...)" },
    { false, "TextFormat", "use bare_fmt(fmt, ...)" },
    { false, "MeasureText", "use bare_text_width(str, style)" },
    { false, "LoadTexture LoadImage", "use bare_image_load(path) before the loop" },
    { false, "DrawTexture DrawTextureEx", "use bare_box(.image = image, .width = 96, .height = 96)" },
    { false, "IsKeyPressed", "use bare_key_pressed(BARE_KEY_ENTER)" },
    { false, "IsKeyDown", "use bare_key_down(BARE_KEY_SHIFT)" },
    { false, "IsMouseButtonPressed IsMouseButtonReleased CheckCollisionPointRec",
      "ask what a call gives back, as in if (bare_button(...).clicked) { ... }" },
    { false, "GetMousePosition GetMouseX GetMouseY", "use bare_mouse(), which has .x and .y" },
    { false, "GetFrameTime", "use bare_dt()" },
    { false, "LoadSound", "use bare_sound_load(path) before the loop" },
    { false, "PlaySound", "use bare_sound_play(sound, volume)" },
    { false, "GuiButton", "use if (bare_button(...).clicked) { ... }" },
    { false, "GuiSlider GuiSliderBar", "use bare_slider(&value, lo, hi, ...)" },
    { false, "GuiCheckBox", "use bare_checkbox(label, &value, ...)" },
    { false, "GuiTextBox", "use bare_input(buf, cap, ...)" },
    { false, "DrawCircle DrawLine DrawFPS BeginMode2D EndMode2D UnloadTexture UnloadFont GetScreenWidth GetScreenHeight", "" },
    { true, "Button SmallButton", "use if (bare_button(...).clicked) { ... }" },
    { true, "Text TextUnformatted TextWrapped", "use bare_text(str, ...)" },
    { true, "Checkbox", "use bare_checkbox(label, &value, ...)" },
    { true, "SliderFloat SliderInt", "use bare_slider(&value, lo, hi, ...)" },
    { true, "InputText InputTextWithHint", "use bare_input(buf, cap, ...)" },
    { true, "InputTextMultiline", "use bare_input(buf, cap, .multiline = true)" },
    { true, "Selectable", "use bare_list_item(label, selected, ...)" },
    { true, "SameLine", "put them in bare_row(...) { }" },
    { true, "Begin BeginChild BeginGroup", "use bare_column(...) { }" },
    { true, "End EndChild EndGroup", "leave it out: the } of bare_column(...) { } does it" },
    { true, "NewFrame Render", "leave it out: while (bare_frame()) { ... } does it" },
};

/* ---- words ------------------------------------------------------------------ */

#define WORD 32
#define WORDS 8

static bool in_list(const char *list, const char *word) { return bare_find_word(list, word) != NULL; }

static void flat(const char *name, char *to, size_t cap) {   /* without _ and capitals */
    size_t n = 0;
    for (; *name && n + 1 < cap; name++) if (*name != '_') to[n++] = (char)tolower((unsigned char)*name);
    to[n] = 0;
}

static const char *without_prefix(const char *name) {
    return !strncmp(name, "bare_", 5) || !strncmp(name, "BARE_", 5) ? name + 5 : name;
}

/* The words of font_size, fontSize and BARE_FONT_SIZE, without bare: small letters, and those of `words` replaced. */
static int split(const char *name, char to[WORDS][WORD]) {
    int count = 0;
    bool capitals = !strncmp(name, "BARE_", 5);
    for (name = without_prefix(name); *name && count < WORDS;) {
        size_t n = 0;
        while (*name == '_') name++;
        for (; *name && *name != '_' && n + 1 < WORD; name++) {
            if (n && !capitals && isupper((unsigned char)*name) && !isupper((unsigned char)name[-1])) break;
            to[count][n++] = (char)tolower((unsigned char)*name);
        }
        while (n + 1 == WORD && *name && *name != '_') name++;
        to[count][n] = 0;
        if (!n) break;
        /* text_field and check_box are one word */
        static const char *const second[] = { "field", "box", "input" };
        for (size_t i = 0; count && i < 3; i++)
            if (!strcmp(to[count], second[i]) && (!strcmp(to[count - 1], "text") || !strcmp(to[count - 1], "check"))) {
                strcat(to[count - 1], to[count]);
                to[count--][0] = 0;
                break;
            }
        count++;
    }
    for (int k = 0; k < count; k++)
        for (size_t i = 0; i < sizeof words / sizeof words[0]; i++) if (!strcmp(to[k], words[i].from)) { strcpy(to[k], words[i].to); break; }
    return count;
}

/* How many letters must change (Levenshtein), where two that changed places are one. */
static int distance(const char *a, const char *b) {
    int rows[3][64], n = (int)strlen(b);   /* this row, the last, and the one before it */
    if (n > 63) return 64;
    int *last2 = rows[0], *last = rows[1], *row = rows[2];
    for (int k = 0; k <= n; k++) last[k] = last2[k] = k;
    for (int i = 1; a[i - 1]; i++) {
        row[0] = i;
        for (int k = 1; k <= n; k++) {
            int least = last[k - 1] + (a[i - 1] != b[k - 1]);
            if (last[k] + 1 < least) least = last[k] + 1;
            if (row[k - 1] + 1 < least) least = row[k - 1] + 1;
            if (i > 1 && k > 1 && a[i - 1] == b[k - 2] && a[i - 2] == b[k - 1] && last2[k - 2] + 1 < least) least = last2[k - 2] + 1;
            row[k] = least;
        }
        int *free_row = last2;
        last2 = last, last = row, row = free_row;
    }
    return last[n];
}

static bool same_word(const char *a, const char *b) {   /* press and pressed, center and centre */
    size_t n = strlen(a), m = strlen(b), less = n < m ? n : m, more = n < m ? m : n;
    if (!strcmp(a, b)) return true;
    if (less < 4) return false;
    if (!strcmp(n < m ? b + more - less : a + more - less, n < m ? a : b)) return true;   /* title and subtitle */
    return (!strncmp(a, b, less) && more - less <= 3) || (less >= 5 && *a == *b && distance(a, b) == 1);
}

/* 0 to 1, and a little more for a better spelling: 0.5 is half of the words. Nobody mistypes the first letter: zorder isn't border. */
static float likeness(const char *a, const char *b) {
    char x[WORDS][WORD], y[WORDS][WORD], p[64], q[64];
    int n = split(a, x), m = split(b, y), common = 0;
    bool taken[WORDS] = { false };
    for (int i = 0; i < n; i++)
        for (int k = 0; k < m; k++) if (!taken[k] && same_word(x[i], y[k])) { taken[k] = true, common++; break; }
    flat(without_prefix(a), p, sizeof p), flat(without_prefix(b), q, sizeof q);
    size_t longest = strlen(p) > strlen(q) ? strlen(p) : strlen(q);
    float spelling = longest ? 1 - (float)distance(p, q) / (float)longest : 0, in_words = n + m ? 2.0f * (float)common / (float)(n + m) : 0;
    if (longest >= 4 && *p == *q && spelling >= 0.75f && spelling > in_words) in_words = spelling;
    return in_words ? in_words + spelling * 0.01f : 0;
}

/* ---- answers ---------------------------------------------------------------- */

/* Every .field, bare_name and BARE_NAME in it is in bare.h. */
static bool real(const BareNames *n, const char *note) {
    for (const char *p = note; *p; p++) {
        const char *end = p + (*p == '.');
        bool name = !strncmp(p, "bare_", 5) || !strncmp(p, "BARE_", 5), field = *p == '.' && bare_is_word(p[1]);
        if ((!name && !field) || (p > note && bare_is_word(p[-1]))) continue;
        while (bare_is_word(*end)) end++;
        const char *word = bare_piece(p + field, end);
        bool there = name && bare_names_find(n, word);
        for (int i = 0; field && !there && i < n->struct_count; i++) there = bare_names_field(&n->structs[i], word) != NULL;
        if (!there) return false;
        p = end - 1;
    }
    return true;
}

const char *bare_alike_meant(const BareStruct *s, const char *field) {
    char key[64];
    flat(field, key, sizeof key);
    for (int i = 0; i < s->count; i++) {   /* fontSize for font_size */
        char own[64];
        flat(s->fields[i].name, own, sizeof own);
        if (!strcmp(own, key)) return s->fields[i].name;
    }
    for (size_t i = 0; i < sizeof fields / sizeof fields[0]; i++) {
        if (!in_list(fields[i].words, key) || (fields[i].kinds && !in_list(fields[i].kinds, s->name))) continue;
        for (const char *p = fields[i].names; *p; p += strspn(p, " ")) {
            const char *end = p + strcspn(p, " ");
            const BareField *f = bare_names_field(s, bare_piece(p, end));
            if (f) return f->name;   /* the first that this struct has */
            p = end;
        }
    }
    return NULL;
}

int bare_alike_fields(const BareStruct *s, const char *field, const char *to[], int cap) {
    float score[8];
    int count = 0;
    if (cap > 8) cap = 8;
    for (int i = 0; i < s->count; i++) {
        const char *name = s->fields[i].name;
        float x = name[strlen(name) - 1] == '_' ? 0 : likeness(field, name);
        int at = count;
        if (x < 0.5f) continue;
        while (at && score[at - 1] < x) at--;
        if (at >= cap) continue;
        if (count < cap) count++;
        for (int k = count - 1; k > at; k--) score[k] = score[k - 1], to[k] = to[k - 1];
        score[at] = x, to[at] = name;
    }
    return count;
}

int bare_alike_names(const BareNames *n, const char *name, const BareName *to[], int cap) {
    float score[8];
    int count = 0;
    char key[64];
    if (cap > 8) cap = 8;
    flat(without_prefix(name), key, sizeof key);
    for (size_t i = 0; !strncmp(name, "bare_", 5) && i < sizeof calls / sizeof calls[0]; i++)
        if (in_list(calls[i].words, key) && (to[0] = bare_names_find(n, calls[i].name)) != NULL) return 1;
    for (int i = 0; i < n->name_count; i++) {
        const BareName *c = &n->names[i];
        float x = c->internal || strncmp(c->name, name, 5) ? 0 : likeness(name, c->name);
        int at = count;
        if (x < 0.5f) continue;
        while (at && score[at - 1] < x) at--;
        if (at >= cap) continue;
        if (count < cap) count++;
        for (int k = count - 1; k > at; k--) score[k] = score[k - 1], to[k] = to[k - 1];
        score[at] = x, to[at] = c;
    }
    /* BARE_FONT_BOLD and BARE_ALIGN_CENTER: a constant of one word, which is the last one asked for, is it. */
    char asked[WORDS][WORD], own[WORD];
    int words_asked = split(name, asked);
    for (int i = 0; i < count && words_asked > 1 && !strncmp(name, "BARE_", 5); i++) {
        flat(to[i]->name + 5, own, sizeof own);
        if (strcmp(own, asked[words_asked - 1])) continue;
        to[0] = to[i];
        return 1;
    }
    while (count && score[count - 1] < score[0] * 0.8f) count--;   /* beside a good one, a poor one only leads astray */
    return count;
}

const char *bare_alike_field_note(const BareNames *n, const BareStruct *s, const char *field) {
    char key[64];
    flat(field, key, sizeof key);
    for (size_t i = 0; i < sizeof field_notes / sizeof field_notes[0]; i++)
        if (in_list(field_notes[i].words, key) && (!field_notes[i].kind || !strcmp(field_notes[i].kind, s->name)) &&
            in_list("BareBox BareTextStyle BareInput", s->name))
            return real(n, field_notes[i].note) ? field_notes[i].note : NULL;
    return NULL;
}

const char *bare_alike_name_note(const BareNames *n, const char *name) {
    char w[WORDS][WORD];
    int count = split(name, w);
    if (!strcmp(name, "bare_font") || !strcmp(name, "bare_set_font")) return real(n, font_note) ? font_note : NULL;
    for (size_t i = 0; i < sizeof name_notes / sizeof name_notes[0]; i++)
        for (int k = 0; k < count; k++)
            if (in_list(name_notes[i].words, w[k])) return real(n, name_notes[i].note) ? name_notes[i].note : NULL;
    return NULL;
}

const char *bare_alike_foreign(const BareNames *n, const char *name, bool imgui) {
    for (size_t i = 0; i < sizeof foreign / sizeof foreign[0]; i++)
        if (foreign[i].imgui == imgui && in_list(foreign[i].words, name)) return real(n, foreign[i].note) ? foreign[i].note : "";
    return imgui ? "" : NULL;   /* whatever follows ImGui:: is ImGui's */
}

bool bare_alike_event(const char *field) {
    char key[64];
    flat(field, key, sizeof key);
    return (key[0] == 'o' && key[1] == 'n' && (field[2] == '_' || isupper((unsigned char)field[2]) || in_list("onclick onchange onpress", key))) ||
           in_list("callback handler action command func function click", key);
}

bool bare_alike_argument(const char *field) {
    char key[64];
    flat(field, key, sizeof key);
    return in_list("text title content caption value min max low high lo hi checked ischecked buffer buf selected isselected maxlength capacity", key);
}

const char *bare_alike_answer(const BareNames *n, const char *word) {
    char key[64], own[64];
    const BareStruct *s = bare_names_struct(n, "BareState");
    flat(word, key, sizeof key);
    const char *stem = !strncmp(key, "on", 2) ? key + 2 : key;
    for (int i = 0; s && *stem && i < s->count; i++) {
        flat(s->fields[i].name, own, sizeof own);
        size_t m = strlen(stem);
        if (!strncmp(own, stem, m) && !strcmp(s->fields[i].type, "bool") && (!own[m] || !strcmp(own + m, "ed") || !strcmp(own + m, "d") ||
                                                                             !strcmp(own + m, "ted")))
            return s->fields[i].name;
    }
    return NULL;
}
