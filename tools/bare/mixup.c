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

static bool is_text(const char *call) {
    return call && (!strncmp(call, "bare_text", 9) || !strcmp(call, "bare_paragraph") || !strcmp(call, "bare_span"));
}

/* .field is a colour of something. */
static bool holds_colour(const BareNames *n, const char *field) {
    static const char *const kinds[] = { "BareBox", "BareTextStyle", "BareInput", "BareLook" };
    for (int i = 0; i < 4; i++) if (!strcmp(type_in(n, kinds[i], field), "BareColor")) return true;
    return false;
}

/* What to write for `value`, which is of type `type` and stands in .field of the call. text: a text's style is wanted. */
static const char *advice(const BareNames *n, const char *type, const char *value, const char *field, const char *call, bool style, bool text) {
    const char *name = last_name(value);
    bool look = !strcmp(type, "BareTextStyle");
    if (style && !strcmp(type, "BareColor")) {
        if (text) return joined("\"%s\" is a colour, not a style. Write .color = %s", name, value);
        if (call && !strcmp(call, "bare_input")) return joined("\"%s\" is a colour, not a style. Write .color = %s for its text", name, value);
        return joined("\"%s\" is a colour, not a style. Write .color = %s for the background, or .text_color = %s for what is in it", name, value, value);
    }
    if (style) return NULL;
    if (!strcmp(type, "BareColor")) return joined("a colour takes no &. Write .%s = %s", field, value);
    const char *start = joined(look ? "\"%s\" is a text style, not a colour." : "\"%s\" is a style for a box, not a colour.", name);
    if (call && !strcmp(field, "color") && is_text(call) == look) return joined("%s Write .style = &%s", start, value);
    return joined("%s The theme's colours: %s", start, bare_mixup_choice(n, "BareColor", field));
}

bool bare_mixup(const BareNames *n, const BareSource *s, const char *from, const char *to, int *line, char *out, size_t size) {
    static const int order[] = { 0, 1, -1, 2, -2, 3, -3 };
    const char *type = strstr(from, "BareColor") ? "BareColor" : strstr(from, "BareTextStyle") ? "BareTextStyle" : strstr(from, "BareBox") ? "BareBox" : NULL;
    bool style = strchr(to, '*') && (strstr(to, "BareTextStyle") || strstr(to, "BareBox")), pointer = strchr(from, '*') != NULL;
    /* A colour is four numbers, and the first of them gets the value. */
    if (!type || (!style && strcmp(to, "unsigned char") && strcmp(to, "uint8_t"))) return false;
    if (style && strcmp(type, "BareColor")) return false;
    for (int i = 0; i < 7; i++) {
        BareValue v, sure = { 0 }, own = { 0 };
        int at = 0, sures = 0, owns = 0;
        while (bare_source_value(s, *line + order[i], &at, &v)) {
            if (v.address != pointer || (style ? strcmp(v.field, "style") != 0 : !holds_colour(n, v.field))) continue;
            const char *has = type_in(n, "BareTheme", last_name(v.value));
            if (!strcmp(has, type)) sure = v, sures++;
            else if (!*has) own = v, owns++;
        }
        /* A name of the app's own could be of any type, so it has to be the only one, and on the very line. */
        if (!sures && owns == 1 && !i) sure = own, sures = 1;
        if (!sures) continue;
        *line += order[i];
        const char *said = advice(n, type, sure.value, sure.field, sure.call, style, strstr(to, "BareTextStyle") != NULL);
        if (said) snprintf(out, size, "%s", said);
        return said != NULL;
    }
    return false;
}

bool bare_mixup_group(const BareNames *n, const BareSource *s, const char *group, int *line, char *out, size_t size) {
    BareValue v;
    for (int at = 0; bare_source_value(s, *line, &at, &v);) {
        const char *name = last_name(v.value), *type = type_in(n, "BareTheme", name);
        size_t rest = strlen(name) + 1 + strlen(group), all = strlen(v.value);
        if (!*type || all < rest + 3 || name[-1] != '.' || strncmp(v.value + all - rest, group, strlen(group)) || v.value[all - rest - 1] != '>') continue;
        const char *value = joined("%.*s%s", (int)(all - rest), v.value, name);
        bool colour = !strcmp(type, "BareColor"), wants_colour = holds_colour(n, v.field), wants_style = !strcmp(v.field, "style");
        if (!wants_colour && !wants_style) continue;
        const char *said = NULL;
        if (wants_colour ? colour : !colour && is_text(v.call) == !strcmp(type, "BareTextStyle"))
            said = joined("Write .%s = %s%s", v.field, colour ? "" : "&", value);
        else if (v.call) said = advice(n, type, value, v.field, v.call, wants_style, is_text(v.call));
        if (!said) return false;
        snprintf(out, size, "%s", said);
        return true;
    }
    return false;
}
