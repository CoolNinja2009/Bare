/* What bare test suggests instead of a wrong line (src/test/suggest.c). A weak model copies a suggestion as it is, so one that lost a
 * word would make a test that passes for the wrong reason. The second half has its own idea of what may be left out: it shares no
 * code and no list with the parser. */
#include "bare_test.h"
#include "test/script.h"
#include <stdlib.h>
#include <string.h>

static BareScript s;

static bool parse(const char *text) {
    bare__script_free(&s);
    return bare__script_parse(text, strlen(text), false, &s);
}
/* What follows the message: "Did you mean: MEANT?", or for NULL only a general example. */
static bool means(const char *text, const char *meant) {
    char want[600];
    snprintf(want, sizeof want, ". Did you mean: %s?", meant ? meant : "");
    bool ok = !parse(text) && s.error[0];
    size_t e = strlen(s.error), n = strlen(want);
    ok = ok && (meant ? e > n && !strcmp(s.error + e - n, want) : !strstr(s.error, "Did you mean") && strstr(s.error, ". For example: "));
    if (!ok) printf("       %s\n       -> %s\n       want %s\n", text, s.error, meant ? want : "only an example");
    return ok;
}

TEST(exact_suggestions) {
#define TWO "expect checkbox \"x\" checked; expect checkbox \"x\" enabled"
#define SAVE "expect button \"Save\" "
    int wrong_lines = 0;
    static const struct { const char *wrong, *meant; } all[] = {
        { "expect checkbox \"x\" to be checked and enabled", TWO },
        { "verify checkbox \"x\" checked and enabled", TWO },
        { "Expect checkbox \"x\" checked enabled", TWO },
        { "expect text \"Error\" to be absent and enabled", "expect text \"Error\" absent; expect text \"Error\" enabled" },
        { "expect button \"x\" to be gone and #b checked", "expect button \"x\" gone; expect #b checked" },
        { "expect button gone \"Save\"", SAVE "gone" },
        { "expect #a value \"x\" \"y\"", "expect #a value \"x\"; expect #a value \"y\"" },
        { "type \"Ada\" #name", "type \"Ada\" in #name" },
        { "expect button \"Save\" #save #x gone", NULL },
        { "expect edit \"Name\" value \"Ada\" #name", "expect edit \"Name\" #name value \"Ada\"" },
        { "click \"Save\" button", "click button \"Save\"" },
        { "click Save button", "click button \"Save\"" },
        { "expect gone button \"Save\"", SAVE "gone" },
        { "expect not button \"Save\"", SAVE "gone, or " SAVE "absent" },
        { "expect enabled button \"Save\"", SAVE "enabled" },
        { "expect button \"Save\" is enabled and button \"Open\" is disabled", SAVE "is enabled; expect button \"Open\" is disabled" },
        { "expect list \"x\" has list-item \"y\"", "expect list-item \"y\" in list \"x\"" },
        { "expect list \"x\" with text \"y\"", "expect text \"y\" in list \"x\"" },
        { "expect checkbox \"x\" \"checked\"", "expect checkbox \"x\" checked" },
        { "expect button \"Save\" enabled in #a", SAVE "in #a enabled" },
        { "click button \"Save; expect #b gone", "click button \"Save\"; expect #b gone" },
        /* two mistakes, or what else could be lost */
        { "verify checkbox \"x\" to be checked and enabled", TWO },
        { "Expect Checkbox \"x\" checked and enabled", TWO },
        { "expect checkbox 'x' checked, enabled", TWO },
        { "expect checkbox 'x' is checked and is enabled", "expect checkbox \"x\" is checked; expect checkbox \"x\" is enabled" },
        { "expect checkbox x checked and enabled", TWO },
        { "expect checkbox \"x\" chekced and enabeld", TWO },
        { "expect checkbox \"x\" checked and not enabled", "expect checkbox \"x\" checked; expect checkbox \"x\" disabled" },
        { "assert enabled button Save", SAVE "enabled" },
        { "verify not button 'Save'", SAVE "gone, or " SAVE "absent" },
        { "check \"Save\" button is enabled", SAVE "is enabled" },
        { "tap Save button in #a", "click button \"Save\" in #a" },
        { "expect button Save to be enabled in #a", SAVE "in #a enabled" },
        { "expect button \"Save\" is gone in #a and #b checked", SAVE "in #a is gone; expect #b checked" },
        { "expect \"Save\" button gone", SAVE "gone" },
        { "expect list \"x\" to have list-item \"y\" selected", "expect list-item \"y\" in list \"x\" selected" },
        { "expect list \"x\" contains list-item \"y\"", "expect list-item \"y\" in list \"x\"" },
        { "expect value \"Ada\" in edit \"Name\"", "expect edit \"Name\" value \"Ada\"" },
        { "expect hidden button \"Save\"", SAVE "gone, or " SAVE "absent" },
        { "expect not checked checkbox \"x\"", "expect checkbox \"x\" unchecked" },
        { "expect visible button \"Save\"", "expect button \"Save\"" },
        { "expect #a visible and #b gone", "expect #a; expect #b gone" },
        { "expect button \"Save\" visible and enabled", "expect button \"Save\"; " SAVE "enabled" },
        { "expect #a and #b", "expect #a; expect #b" },
        { "expect slider \"V\" 40", "expect slider \"V\" value \"40\"" },
        { "expect slider \"V\" 40 (0..100) focused [1,2 3x4]", "expect slider \"V\" value \"40\"; expect slider \"V\" focused" },
        { "verify slider V 40", "expect slider \"V\" value \"40\"" },
        { "fill \"Ada\" #name", "type \"Ada\" in #name" },
        { "Type 'Ada' edit 'Name'", "type \"Ada\" in edit \"Name\"" },
        { "expect 3 list-item", "expect list-item count 3" },
        { "expect 3 list-item in list \"x\"", "expect list-item in list \"x\" count 3" },
        { "expect button Save not enabled", SAVE "disabled" },
        { "click box#a \"b\"", NULL }, { "expect #a is -checked", NULL },
        { "scroll list \"x\" up 3", "scroll list \"x\" -3" },
        { "expect edit \"Name\" contains \"Ada\" and \"Bob\"", "expect edit \"Name\" contains \"Ada\"; expect edit \"Name\" contains \"Bob\"" },
        { "expect value \"Ada\" of edit \"Name\"", "expect edit \"Name\" value \"Ada\"" },
        { "expect edit \"Name\" has value \"Ada\"", "expect edit \"Name\" value \"Ada\"" },
        { "expect slider \"V\" value 40", "expect slider \"V\" value \"40\"" },
        { "expect value 40 in slider \"V\"", "expect slider \"V\" value \"40\"" },
        { "type hello world in #name", "type \"hello world\" in #name" },
        { "expect list \"x\" has no list-item", NULL }, { "expect list \"x\" has 3 list-item", NULL },
        { "expect button \"a\" and \"b\" enabled", NULL },
        { "click #todo [3]", "click #todo[3]" },
        { "click button \"Delete\" in #todo [3]", "click button \"Delete\" in #todo[3]" },
        { "expect #room [1] gone", "expect #room[1] gone" },
        { "tree; clik #a; tap #b # both", "tree; click #a; click #b" },     /* all of the line */
        { "expect slider \"V\" 40 (0..100)", "expect slider \"V\" value \"40\"" },
        { "check checkbox \"x\"", "click checkbox \"x\", or expect checkbox \"x\" checked" },
        { "check radio \"x\"", "click radio \"x\", or expect radio \"x\" checked" },
        { "Check the checkbox x", "click checkbox \"x\", or expect checkbox \"x\" checked" },
        { "check \"x\" checkbox", "click checkbox \"x\", or expect checkbox \"x\" checked" },
        { "check #dark", "click #dark, or expect #dark checked" },            /* it may be one */
        { "check on checkbox \"x\"", "click checkbox \"x\", or expect checkbox \"x\" checked" },
        { "check checkbox \"x\" is enabled", "expect checkbox \"x\" is enabled" },
        { "check button \"x\"", "expect button \"x\"" },
        { "verify checkbox \"x\"", "expect checkbox \"x\"" },
        { "assert radio \"x\"", "expect radio \"x\"" },
        /* an ID is never made a comment: it may be a second check */
        { "click button \"a\" #save #why we do it", NULL }, { "expect button \"Save\" is disabled, #open too", NULL },
        { "expect button \"Save\" disabled, #open", NULL }, { "expect button \"Save\" absent #open", NULL }, { "expect #a is gone, #b too", NULL },
        { "expect checkbox \"x\" checked, #y also", NULL }, { "expect #save disabled, #open clickable", NULL },
        { "expect #save visible #open invisible", NULL }, { "expect #a #b missing", NULL },
        /* a name or a role that is guessed wrong is never there, so gone and absent would say nothing */
        { "expect any button absent", NULL }, { "expect text containing error absent", NULL }, { "expect any error absent", NULL },
        { "expect button Save, Open absent", NULL }, { "expect button Save, Open enabled", NULL }, { "click button Save, Open", NULL },
        { "expect button Save gone", NULL }, { "expect hidden button Save", NULL }, { "expect button Save not visible", NULL },
        { "expect no button Save", NULL }, { "expect button Save \"absent\"", NULL }, { "expect \"Error\" absent", NULL },
        { "expect #save, absent", NULL }, { "expect button absent \"Save", NULL },
        { "expect 'Error' text absent", "expect text \"Error\" absent" }, { "expect button Save disabled", SAVE "disabled" },
        { "expect count 1 in list \"x\"", NULL }, { "expect count list \"x\" 1", NULL }, { "expect count list-item 3", NULL },
        { "expect count 3 list-item", "expect list-item count 3" },
        /* count 0 says that nothing is there as well, however the 0 or the count is written */
        { "expect any button count 0", NULL }, { "expect button any count 0", NULL }, { "expect text containing error count 0", NULL },
        { "expect any error count 0", NULL }, { "expect any list-item count 0", NULL }, { "expect \"Error\" count 0", NULL },
        { "expect button Save count 00", NULL }, { "expect button Save count -0", NULL }, { "expect button Save count \"0\"", NULL },
        { "expect button Save count '0'", NULL }, { "expect button Save cuont 0", NULL }, { "expect button Save Count 0", NULL },
        { "expect count 0 button Save", NULL }, { "expect #save, count 0", NULL }, { "expect button count 0 \"Save", NULL },
        { "expect list-item Milk count 0 in list \"x\"", NULL }, { "expect list-item \"Milk\" in list Food count 0", NULL },
        { "expect 0 list-item", "expect list-item count 0" }, { "expect 'Error' text count 0", "expect text \"Error\" count 0" },
        { "expect button Save count 3", SAVE "count 3" }, { "expect button Save count 10", SAVE "count 10" },
        { "expect button Save in 0 list", NULL }, { SAVE "in 0 list", NULL }, { SAVE "in 3 list", NULL },     /* not the count of the button */
        /* a word that the parser doesn't know is never lost */
        { "verify dialog # settings gone", NULL }, { "Expect button # save gone", NULL }, { "expect dialog to be # settings gone", NULL },
        { "tap button # save", NULL }, { "expect button \"Save\" [disabled]", NULL }, { "expect button \"Save\" [enabled] gone", NULL },
        { "expect slider \"V\" 40 (gone)", NULL },
        { "expect button \"Save\" ! no role gone", SAVE "gone" },
        { "expect button \"Save\" ! no idea", NULL }, { "expect button \"Save\" gone [1,2 3x4", NULL },
        { "expect button \"Save\" gone [1,2 3x4] {now}", NULL }, { "click #a #b in dialog", NULL }, { "expect #a value \"x\" #b in dialog", NULL },
        { "click #a #then click", NULL }, { "expect list \"x\" has list-item \"y\" and list-item \"z\"", NULL }, { "expect not #a visible", NULL },
        { "expect not button 'Save' visible", NULL }, { "expect value of edit \"Name\" \"Ada\"", NULL }, { "expect no more button \"Save\"", NULL },
        { "expect button Save or Open", NULL }, { "expect gizmo \"Save\" gone", NULL }, { "expect button \"Save gone", NULL },
        { "clik #a; frobnicate", NULL }, { "type 'Ada into \" the edit 'Name' #nam\" # a comment", NULL },
        { "expect #a visible # not yet", "expect #a" },
        /* it isn't clear what was meant */
        { "expect button Save isnt enabled", NULL }, { "expect button Save doesn't exist", NULL }, { "expect button Save never enabled", NULL },
        { "expect Save no longer enabled", NULL }, { "expect #a visible #b gone", NULL },
        { "expect #a and #b gone", NULL },                    /* both? */
        { "expect #a gone and #b", NULL }, { "expect #a gone #b", NULL }, { "expect #a absent #b checked", NULL },
        { "expect not button \"Save\" enabled", NULL }, { "expect button \"Save\" not gone", NULL }, { "expect button \"Save\" never visible", NULL },
        { "click button \"Save\" gone", NULL }, { "click button \"Save\" disabled [384,467 73x41]", NULL },
        { "click list \"x\" list-item \"y\"", NULL }, { "click #a #b", NULL }, { "click #a to #b", NULL },
        { "expect button \"Old\" disabled?", NULL },
    };
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) if (!means(all[i].wrong, all[i].meant)) wrong_lines++;
    CHECK(!wrong_lines);
}

/* ---- the words of a line ------------------------------------------------------ */

typedef enum Kind { TEXT, ID, WORD, COMMENT } Kind;
typedef struct Tok { Kind kind; bool used, bare; char at[300]; } Tok;     /* bare: after a " that is never closed */
typedef struct Toks { int n; Tok at[200]; } Toks;

static bool blank(char c) { return c == ' ' || c == '\t'; }
static int mark_at(const char *c) {     /* ' ` and the curly ones */
    if (*c == '\'' || *c == '`') return 1;
    if (!strncmp(c, "\xC2\xAB", 2) || !strncmp(c, "\xC2\xBB", 2)) return 2;
    return !strncmp(c, "\xE2\x80", 2) && (unsigned char)c[2] >= 0x98 && (unsigned char)c[2] <= 0x9F ? 3 : 0;
}

/* What bare tree prints behind an element: its bytes, 0: none */
static int printed(const char *c) {
    static const char *const remarks[] = { "! no name: give it .a11y.label", "! no name: give it .label", "! no role",
        "! .a11y.disabled doesn't stop clicks: use .disabled", "clickable?" };
    if (*c == '[') {                                                 /* [12,-5 300x20] */
        size_t k = 1;
        for (const char *after = ", x]"; *after; after++) {
            size_t digits = strspn(c + k + (c[k] == '-'), "0123456789");
            k += (c[k] == '-') + digits;
            if (!digits || c[k] != *after) return 0;
            k++;
        }
        return (int)k;
    }
    if (*c == '(' && c[1] != '.') {
        size_t k = 1 + strspn(c + 1, "-0123456789");                 /* (0..1.5) */
        if (c[k] == '.' && c[k + 1] != '.') k += 1 + strspn(c + k + 1, "0123456789");
        if (!strncmp(c + k, "..", 2)) {
            k += 2 + strspn(c + k + 2, "-0123456789");
            if (c[k] == '.') k += 1 + strspn(c + k + 1, "0123456789");
            if (c[k] == ')' && c[k - 1] != '.') return (int)k + 1;
        }
    }
    for (size_t i = 0; i < sizeof remarks / sizeof remarks[0]; i++) {
        size_t k = strlen(remarks[i]);
        if (!strncmp(c, remarks[i], k) && (!c[k] || blank(c[k]) || c[k] == ';')) return (int)k;
    }
    return 0;
}

/* Without the printed things, and without the backslashes of texts: a repair may double them. */
static void split(const char *c, Toks *out) {
    out->n = 0;
    bool bare = false;
    while (*c && out->n < 200) {
        int k = printed(c);
        if (k || blank(*c)) { c += k ? k : 1; continue; }
        Tok *t = &out->at[out->n++];
        size_t n = 0;
        memset(t, 0, sizeof *t);
        t->kind = WORD;
        t->bare = bare;
#define PUT(ch) do { if (n < sizeof t->at - 1) t->at[n++] = (ch); } while (0)
        if (*c == ';') { PUT(*c++); continue; }
        if (*c == '#' && (!c[1] || blank(c[1]))) {
            t->kind = COMMENT;
            for (c++; blank(*c); c++) {}
            for (; *c; c++) if (!blank(*c) || !blank(c[1])) PUT(*c);
            return;
        }
        if (*c == '#') t->kind = ID, c++;
        const char *close = NULL;
        int mark = t->kind == ID ? 0 : mark_at(c);
        if (*c == '"') {
            for (close = c + 1; *close && *close != '"'; close++) if (*close == '\\' && close[1]) close++;
            if (!*close) { close = NULL; bare = true; out->n--; c++; continue; }
        } else if (mark) {
            for (close = c + mark; *close && !(mark_at(close) && (!close[mark_at(close)] || strchr(" \t;", close[mark_at(close)]))); close++) {}
            if (!*close) close = NULL;
        }
        if (close) {
            if (t->kind == WORD) t->kind = TEXT;
            c += mark ? mark : 1;
            bool any = c < close;
            for (; c < close; c++) if (*c != '\\') PUT(*c);
            if (any && !n) PUT('\\');
            c += mark ? mark_at(close) : 1;
            continue;
        }
        for (; *c && !blank(*c) && *c != ';' && *c != '"' && !(*c == '#' && n && t->kind == WORD); c++) if (*c != '\\' || t->kind == WORD) PUT(*c);
        if (!n) PUT('\\');
    }
}

/* ---- what each of them has to become ------------------------------------------- */

static bool among(const char *w, const char *list) {      /* list: " a b c " */
    char key[320];
    snprintf(key, sizeof key, " %s ", w);
    for (char *c = key; *c; c++) if (*c >= 'A' && *c <= 'Z') *c = (char)(*c + 32);
    return !strchr(w, ' ') && strstr(list, key);
}
static const char STATES[] = " gone absent checked unchecked selected focused enabled disabled value contains count ";
static const char ROLES[] = " box button split-button link checkbox radio edit combo-box slider progress text image list list-item table row "
    "header header-item tree tree-item tab-list tab menu-bar menu menu-item toolbar status-bar tooltip group pane dialog separator cell ";
static const char COMMANDS[] = " click double-click right-click hover type key scroll drag wait resize drop answer-dialog close window expect "
    "shot tree ";
static const char TURNS[] = " not no never without neither cannot isn't isnt doesn't doesnt don't dont in and or of but more with has have to by if then ";

static bool zero(const char *w) { w += *w == '-'; return *w && strspn(w, "0") == strlen(w); }      /* 0, 00, -0 */
static bool take(Toks *l, Kind kind, const char *w) {
    for (int i = 0; i < l->n; i++)
        if (!l->at[i].used && l->at[i].kind == kind && !strcmp(l->at[i].at, w)) return l->at[i].used = true;
    return false;
}

/* What people write, and all that has to be there instead. */
static const struct { const char *was[2], *now[2]; } means_table[] = {
    { { "double", "click" }, { "double-click" } }, { { "right", "click" }, { "right-click" } },
    { { "press" }, { "key" } }, { { "press" }, { "click" } }, { { "tap" }, { "click" } }, { { "select" }, { "click" } },
    { { "check" }, { "expect" } }, { { "check" }, { "click" } }, { { "assert" }, { "expect" } }, { { "verify" }, { "expect" } },
    { { "fill" }, { "type" } }, { { "enter" }, { "type" } }, { { "enter" }, { "key", "enter" } }, { { "sleep" }, { "wait" } },
    { { "input" }, { "edit" } }, { { "field" }, { "edit" } }, { { "textbox" }, { "edit" } }, { { "label" }, { "text" } },
    { { "dropdown" }, { "combo-box" } }, { { "switch" }, { "checkbox" } }, { { "toggle" }, { "checkbox" } }, { { "item" }, { "list-item" } },
    { { "hidden" }, { "gone" } }, { { "hidden" }, { "absent" } }, { { "equals" }, { "value" } },
    { { "not", "visible" }, { "gone" } }, { { "not", "visible" }, { "absent" } },
    { { "not", "present" }, { "gone" } }, { { "not", "present" }, { "absent" } },
    { { "into" }, { "in" } }, { { "inside" }, { "in" } }, { { "within" }, { "in" } }, { { "of" }, { "in" } }, { { "from" }, { "in" } },
    { { "on" }, { "in" } }, { { "has" }, { "in" } }, { { "have" }, { "in" } }, { { "with" }, { "in" } }, { { "contains" }, { "in" } },
    { { "and" }, { ";" } },
};

static bool close_to(const char *w, const char *right) {    /* at most 2 letters wrong; only letters, and a . or , after them */
    char a[32];
    size_t n = strlen(w), m = strlen(right);
    while (n && strchr(".,:;?!", w[n - 1])) n--;
    if (n < 2 || n >= sizeof a || m >= 30) return false;
    int d[32][32];
    for (size_t i = 0; i < n; i++) {
        a[i] = w[i] >= 'A' && w[i] <= 'Z' ? (char)(w[i] + 32) : w[i];
        if (!((a[i] >= 'a' && a[i] <= 'z') || a[i] == '-' || a[i] == '_')) return false;
    }
    for (size_t i = 0; i <= n; i++)
        for (size_t j = 0; j <= m; j++) {
            if (!i || !j) { d[i][j] = (int)(i + j); continue; }
            int best = d[i - 1][j - 1] + (a[i - 1] != right[j - 1]);
            if (d[i - 1][j] + 1 < best) best = d[i - 1][j] + 1;
            if (d[i][j - 1] + 1 < best) best = d[i][j - 1] + 1;
            d[i][j] = best;
        }
    return d[n][m] <= 2;
}

/* Default deny: the first word of the line that isn't accounted for, NULL: none. */
static const char *lost(const char *line, const char *meant) {
    static Toks was, now;
    static char clean[4096];
    size_t n = 0;
    bool quoted = false;
    for (const char *c = line; *c && n < sizeof clean - 1;) {     /* with plain spaces */
        if (*c == '\\' && quoted && c[1] && n < sizeof clean - 2) { clean[n++] = *c++; clean[n++] = *c++; continue; }
        if (*c == '"') quoted = !quoted;
        if (!strncmp(c, "\xC2\xA0", 2)) { clean[n++] = ' '; c += 2; continue; }
        if (*c == '#' && !quoted && (c == line || blank(c[-1])) && (!c[1] || blank(c[1])))
            while (*c && n < sizeof clean - 1) clean[n++] = *c++;
        else clean[n++] = *c++;
    }
    clean[n] = 0;
    split(clean, &was);
    split(meant, &now);
    if (was.n && was.at[was.n - 1].kind == COMMENT &&
        !(now.n && now.at[now.n - 1].kind == COMMENT && !strcmp(now.at[now.n - 1].at, was.at[was.n - 1].at))) {
        char with[700];                                           /* it's still a comment behind the new line */
        snprintf(with, sizeof with, "%s # x", meant);
        BareScript again;
        bool ok = bare__script_parse(with, strlen(with), false, &again);
        bare__script_free(&again);
        if (!ok) return "the comment hides something";
        was.n--;
    }
    bool turned = false;
    for (int i = 0; i < was.n; i++) turned = turned || (was.at[i].kind == WORD && among(was.at[i].at, " not no never isn't isnt doesn't doesnt without "));
    for (int i = 0; i + 1 < was.n; i++) {                         /* not checked: two words that are one */
        static const char *const of[][2] = { { " checked ", "unchecked" }, { " enabled ", "disabled" }, { " disabled ", "enabled" } };
        if (was.at[i].kind != WORD || !among(was.at[i].at, " not ") || was.at[i + 1].kind != WORD) continue;
        for (int k = 0; k < 3; k++)
            if (among(was.at[i + 1].at, of[k][0]) && take(&now, WORD, of[k][1])) was.at[i].used = was.at[i + 1].used = true;
    }
    for (int i = 0; i + 1 < was.n; i++) {                         /* #todo [3] */
        char joined[620];
        snprintf(joined, sizeof joined, "%s%s", was.at[i].at, was.at[i + 1].at);
        if (was.at[i].kind == ID && was.at[i + 1].kind == WORD && was.at[i + 1].at[0] == '[' && take(&now, ID, joined))
            was.at[i].used = was.at[i + 1].used = true;
    }
    for (int i = 0; i + 2 < was.n; i++)                           /* expect value "Ada" of edit "Name" */
        if (was.at[i].kind == WORD && among(was.at[i].at, " value contains count ") && was.at[i + 2].kind == WORD &&
            among(was.at[i + 2].at, " in of for ")) {
            int k = i;                                            /* no element comes before it */
            while (k && was.at[k - 1].kind == WORD && !among(was.at[k - 1].at, ROLES) && strcmp(was.at[k - 1].at, ";")) k--;
            if (!k || !strcmp(was.at[k - 1].at, ";")) was.at[i + 2].used = true;
        }
    for (int i = 0; i + 1 < was.n; i++) {                         /* count 1 in list "x", count list "x" 1: how many are in it? */
        const Tok *t = &was.at[i];
        if (t->kind != WORD || !among(t->at, " count ") || (i && !among(t[-1].at, " expect verify assert check "))) continue;
        bool number = t[1].kind != ID && t[1].at[0] >= '0' && t[1].at[0] <= '9';
        if (!number || (i + 2 < was.n && t[2].kind == WORD && among(t[2].at, " in of for "))) return "count";
    }
    for (int i = 1; i < was.n; i++)                               /* in 0 list: the number isn't the count of another element */
        for (int k = 0; k + 1 < now.n && among(was.at[i - 1].at, " in ") && was.at[i].kind == WORD && was.at[i].at[0] >= '0' && was.at[i].at[0] <= '9'; k++)
            if (among(now.at[k].at, " count ") && !strcmp(now.at[k + 1].at, was.at[i].at)) return "count";
    if (was.n && among(was.at[0].at, " check ") && now.n > 1 && among(now.at[0].at, " expect ") && among(now.at[1].at, " checkbox radio ")) {
        bool state = false;
        for (int i = 2; i < now.n; i++) state = state || (now.at[i].kind == WORD && among(now.at[i].at, STATES));
        for (int i = 1; i < was.n; i++) state = state || among(was.at[i].at, " visible exists shown present ");
        if (!state) return "check: it passes whether it's ticked or not";
    }
    for (int i = 0; i < was.n; i++) if (!was.at[i].used && take(&now, was.at[i].kind, was.at[i].at)) was.at[i].used = true;
    for (int i = 0; i < was.n; i++) {
        const Tok *t = &was.at[i], *next = i + 1 < was.n ? t + 1 : NULL, *before = i ? t - 1 : NULL;
        const char *w = t->at;
        if (t->used) continue;
        if (t->kind == TEXT && !among(w, ROLES) && take(&now, WORD, w)) continue;            /* "3", "checked" */
        if (t->kind != ID && among(w, " cancel ") && take(&now, WORD, "cancel")) continue;
        if (t->kind != WORD) return w;                             /* an #id that is in a comment now, too */
        bool done = false;
        /* a name that had no quotes */
        for (int k = 0; k < now.n && !done; k++) {
            Tok *q = &now.at[k];
            if (q->used || q->kind != TEXT) continue;
            bool absent = false;                                   /* a guessed name that must not be there says nothing */
            for (int m = k + 1; m < now.n && strcmp(now.at[m].at, ";"); m++)
                absent = absent || (now.at[m].kind == WORD && (among(now.at[m].at, " gone absent ") ||
                                                               (among(now.at[m].at, " count ") && m + 1 < now.n && zero(now.at[m + 1].at))));
            if (absent) continue;
            const char *in = q->at;
            int j = i;
            for (; j < was.n && was.at[j].kind == WORD; j++) {
                const char *v = was.at[j].at;
                char plain[300];
                size_t len = 0;
                for (const char *c = v; *c; c++) if (*c != '\\') plain[len++] = *c;
                plain[len] = 0;
                if (strncmp(in, plain, len) || among(v, STATES) || among(v, ROLES) || (*v >= '0' && *v <= '9') || strchr(v, ',')) break;
                bool low = *v >= 'a' && *v <= 'z';
                if (low && among(v, TURNS)) break;
                in += len;
                while (blank(*in)) in++;
                if (!*in) { done = q->used = true; i = j; break; }
            }
        }
        if (done) continue;
        if (among(w, " to be is are should the a an from ")) continue;
        int start = i;
        while (start && strcmp(was.at[start - 1].at, ";")) start--;
        if (among(w, " on ") && !among(was.at[start].at, " expect verify assert ") &&       /* check on checkbox "x": to look at it */
            !(among(was.at[start].at, " check ") && strstr(meant, "expect") && i != start + 1)) continue;
        if (among(w, " visible exists shown present ") && !turned) continue;
        if (among(w, " has have with ") && next && next->kind == WORD && among(next->at, STATES)) continue;
        for (size_t k = 0; k < sizeof means_table / sizeof means_table[0] && !done; k++) {
            const char *const *a = means_table[k].was, *const *b = means_table[k].now;
            if (!among(w, "") && strlen(w) == strlen(a[0])) {
                char low[32];
                snprintf(low, sizeof low, " %s ", a[0]);
                if (!among(w, low)) continue;
                if (a[1]) {
                    snprintf(low, sizeof low, " %s ", a[1]);
                    if (!next || next->kind != WORD || !among(next->at, low)) continue;
                }
                if (!take(&now, WORD, b[0])) continue;
                if (b[1]) take(&now, WORD, b[1]);
                if (a[1]) i++;
                done = true;
            }
        }
        if (done) continue;
        if (among(w, " not no ") && (take(&now, WORD, "gone") || take(&now, WORD, "absent"))) continue;
        if (among(w, " by down up ") && next && next->kind == WORD && strstr(meant, "scroll")) {
            if (!among(w, " up ")) continue;
            char minus[320];
            snprintf(minus, sizeof minus, "-%s", next->at);
            if (take(&now, WORD, minus)) { i++; continue; }
        }
        if (!strcmp(w, "-") || !strcmp(w, "*")) { if (!before || !strcmp(before->at, ";")) continue; }
        if (*w >= '0' && *w <= '9' && next && next->kind == WORD) {
            char size[620];
            snprintf(size, sizeof size, "%sx%s", w, next->at);
            if (take(&now, WORD, size)) { i++; continue; }
        }
        if (((*w >= '0' && *w <= '9') || *w == '-') && (strstr(meant, "value \"") || strstr(meant, "contains \"")) && take(&now, TEXT, w)) continue;
        if (strchr(w, '+') || (before && !strcmp(before->at, "key"))) {                     /* cmd+s */
            for (int k = 1; k < now.n && !done; k++)
                if (now.at[k].kind == WORD && !now.at[k].used && !strcmp(now.at[k - 1].at, "key")) done = now.at[k].used = true;
            if (done) continue;
        }
        /* a misspelled word of the language */
        for (int k = 0; k < now.n && !done; k++) {
            Tok *q = &now.at[k];
            if (q->used || q->kind != WORD || !(among(q->at, STATES) || among(q->at, ROLES) || among(q->at, COMMANDS))) continue;
            if (close_to(w, q->at)) done = q->used = true;
        }
        if (done) continue;
        return w;
    }
    return NULL;
}

TEST(the_check_itself) {
    CHECK(!lost("tap button Save # it", "click button \"Save\""));
    CHECK(!lost("expect a button \"Save\" to be hidden [1,2 3x4]", "expect button \"Save\" gone"));
    CHECK(lost("expect button \"Save\" [gone]", "expect button \"Save\""));
    CHECK(lost("expect #a gone gone", "expect #a gone"));
    CHECK(lost("expect dialog # settings gone", "expect dialog"));
    CHECK(lost("expect not #a visible", "expect #a"));
    CHECK(lost("expect button \"Save\" (gone)", "expect button \"Save\""));
    CHECK(lost("expect #a[1]", "expect #a"));
    CHECK(lost("expect button Save gone", "expect button \"Save gone\""));
    CHECK(lost("click #a #b in dialog", "click #a # b in dialog"));
    CHECK(lost("click #a #why we do it", "click #a # why we do it"));
    CHECK(lost("expect button \"Save\" is disabled, #open too", "expect button \"Save\" is disabled # open too"));
    CHECK(lost("expect any button absent", "expect button \"any\" absent"));
    CHECK(lost("expect button Save, Open enabled", "expect button \"Save, Open\" enabled"));
    CHECK(lost("check checkbox \"x\"", "expect checkbox \"x\""));
    CHECK(lost("expect count 1 in list \"x\"", "expect list \"x\" count 1"));
    CHECK(lost("expect count list \"x\" 1", "expect list \"x\" count 1") && lost("expect any button count 0", "expect button \"any\" count 0"));
    CHECK(lost("expect button any count -00", "expect button \"any\" count -00") && !lost("expect button Save count 10", "expect button \"Save\" count 10"));
    CHECK(lost("expect button \"Save\" in 0 list", "expect button \"Save\" in list count 0"));
    CHECK(!lost("expect 0 list-item", "expect list-item count 0") && !lost("check on checkbox \"x\"", "expect checkbox \"x\" checked"));
    CHECK(lost("check checkbox \"x\" on", "expect checkbox \"x\" checked"));
}

/* The number of suggestions for this line that are right; -1: one isn't. */
static int judge(const char *line) {
    if (parse(line)) return 0;
    char error[sizeof s.error];
    snprintf(error, sizeof error, "%s", s.error);
    char *mean = strstr(error, "Did you mean: ");
    if (!mean) return 0;
    mean[strlen(mean) - 1] = 0;
    mean += 14;
    int n = 0;
    for (char *next; mean; mean = next, n++) {
        if ((next = strstr(mean, ", or ")) != NULL) *next = 0, next += 5;
        const char *what = parse(mean) ? lost(line, mean) : "(it is wrong itself)";
        if (!what) continue;
        printf("       %s\n       -> %s\n       lost: %s\n", line, mean, what);
        return -1;
    }
    return n;
}

/* Every triple of these ways to write a command, an element and what is checked. */
TEST(mistakes_together) {
    static const char *const commands[] = { "expect", "Expect", "verify", "check", "expct", "- expect", "click", "tap", "press", "select" };
    static const char *const elements[] = { "button \"Save\"", "button Save", "\"Save\"", "'Save'", "Save", "\"Save\" button", "Save button",
        "buton \"Save\"", "#save", "button \"Save\" #save", "button \"Save\" in #a", "the button 'Save'", "button \"Save\" #save #name",
        "list \"L\" has text \"Save\"", "button \"Save\" and #b", "button \"Save\" inside #a", "gone button \"Save\"", "button", "Save 7" };
    static const char *const states[] = { "", "gone", "is gone", "to be gone", "should be gone", "gone and enabled", "gone, enabled", "gone enabled",
        "is gone and #b checked", "gone and #b", "gone #b", "gone #b too", "gone in #b", "gone \"T\"", "\"gone\"", "Gone", "gnoe and enabled", "gone.",
        "value \"T\"", "value \"T\" \"U\"", "value T", "\"T\"", "count 3 gone", "3", "40 (0..100) gone [1,2 3x4]", "visible and gone", "gone visible",
        "to be visible and gone", "contains text \"T\"", "with #b gone", "gone? [1,2 3x4]", "and gone", "gone and", "[1,2 3x4]", "#b gone", "gone! now",
        "[gone]", "(gone)", "! no role gone", "# gone", "gone # soon", "[3] gone", "[3]", "{gone}", "gone or enabled", "but gone", "not gone", "visible",
        "count 0", "count 0 and enabled", "cuont 00", "count \"0\"", "count -0 [1,2 3x4]", "0", "count 0 in #b", "count 3" };
    int suggested = 0, bad = 0;
    for (size_t i = 0; i < sizeof commands / sizeof commands[0]; i++)
        for (size_t j = 0; j < sizeof elements / sizeof elements[0]; j++)
            for (size_t k = 0; k < sizeof states / sizeof states[0]; k++) {
                char line[256];
                snprintf(line, sizeof line, "%s %s %s", commands[i], elements[j], states[k]);
                int n = judge(line);
                if (n < 0) bad++;
                else suggested += n;
            }
    printf("       %d suggestions\n", suggested);
    CHECK(!bad);
    CHECK(suggested > 1000);
}

static uint32_t seed;
static uint32_t dice(uint32_t n) { seed = seed * 1664525u + 1013904223u; return (seed >> 8) % n; }

/* Lines with one or two mistakes, a comment or something in brackets, with words and bytes lost, added, doubled and moved. */
TEST(changed_lines) {
    static const char *const lines[] = {
        "verify dialog \"Settings\" # settings gone", "Expect button \"Save\" gone # save it", "tap button # save", "click #todo [3] # third",
        "click button \"Delete\" in #todo [3]", "expect #room [1] gone", "expect button \"Save\" [disabled]", "expect slider \"V\" 40 (0..100) [1,2 3x4]",
        "expect button \"Save\" gone [1,2 3x4]   ! no role", "click box #card \"Open\" clickable? [500,300 200x50]   ! no role",
        "click #a #why we do it", "expect #a value \"x\" #b in dialog", "expect edit \"Name\" contains \"Ada\" and \"Bob\"",
        "expect list \"x\" has list-item \"y\" selected", "expect not button \"Save\"", "expect hidden button \"Save\" # no more",
        "expect value \"Ada\" of edit \"Name\"", "expect button Save to be enabled and #b checked", "verify checkbox 'Night mode' checked, enabled",
        "check \"Save\" button is enabled in #a", "expect checkbox \"x\" \"checked\" # done", "click `Save as` button; expect #b visible",
        "type 'Ada' into the edit 'Name' #name # a comment", "fill \"Ada\" #name; press enter", "press ctrl+s; expect text \"Saved\" exists",
        "scroll list \"x\" up 3 # back", "drag from #a to #b", "resize 600 400", "sleep 0.5; clik #a", "- double click #\"my row\" # open",
        "expect 3 list-item in list \"x\"", "expect button \"Save", "answer-dialog Cancel", "key cmd+s # save", "expect #a visible and enabled",
        "expect button \"Save\" is disabled, #open too", "expect #save visible #open invisible", "expect any button absent",
        "expect text containing error absent", "expect button Save, Open absent", "check checkbox \"x\"", "expect count 1 in list \"x\"",
        "expect any button count 0", "expect text containing error count 0", "expect \"Error\" count 0", "expect count list \"x\" 1",
        "check on checkbox \"x\"", "expect list-item Milk in list Food count 0", "expect button \"Save\" in 0 list" };
    static const char *const words[] = { "gone", "enabled", "checked", "not", "no", "and", "or", "in", "of", "with", "has", "but", "visible", "is", "to",
        "be", "the", "on", "from", "#a", "#b", "#", "# x", ";", "[3]", "[gone]", "(gone)", "[1,2 3x4]", "! no role", "clickable?", "disabled?", "\"T\"", "'T'",
        "button", "text", "list-item", "dialog", "value", "count", "count 0", "0", "00", "3", "40", "-3", "click", "expect", "Save", "more", "never", "without", "too", "also", "missing", "invisible", "any", "all", "containing", "absent", "up", "by", "\"" };
    static const char bits[] = "\"\"\"##;;\\  []()+-.,'`!?0123xn";
    int suggested = 0, bad = 0;
    for (uint32_t first = 1; first <= 10 && bad < 5; first++) {
        seed = first * 7919;
        for (int round = 0; round < 12000 && bad < 5; round++) {
            char line[512];
            snprintf(line, sizeof line, "%s", lines[dice(sizeof lines / sizeof lines[0])]);
            for (uint32_t k = dice(3) + 1; k; k--) {
                size_t n = strlen(line), at = n ? dice((uint32_t)n) : 0;
                if (dice(3)) {                        /* between two words */
                    while (at && line[at] != ' ') at--;
                    if (dice(4)) {
                        char rest[512];
                        snprintf(rest, sizeof rest, "%s", line + at);
                        snprintf(line + at, sizeof line - at, "%s%s%s%.400s", at ? " " : "", words[dice(sizeof words / sizeof words[0])], at ? "" : " ", rest);
                    } else if (n) {
                        size_t to = at + 1;
                        while (line[to] && line[to] != ' ') to++;
                        memmove(line + at, line + to, n - to + 1);
                    }
                } else if (dice(2) && n) {
                    line[at] = bits[dice(sizeof bits - 1)];
                } else if (n) {
                    memmove(line + at, line + at + 1, n - at);
                }
            }
            int got = judge(line);
            if (got < 0) bad++;
            else suggested += got;
        }
    }
    printf("       %d suggestions\n", suggested);
    CHECK(!bad);
    CHECK(suggested > 10000);
}

int main(int argc, char **argv) {
    if (argc > 1) {   /* test_suggest LINE...: what it says */
        for (int i = 1; i < argc; i++) printf("%s\n    %s\n", argv[i], parse(argv[i]) ? "right" : s.error);
        return 0;
    }
    RUN(exact_suggestions);
    RUN(the_check_itself);
    RUN(mistakes_together);
    RUN(changed_lines);
    bare__script_free(&s);
    return test_report();
}
