/* words.c: see words.h. No locale-dependent function: an app may have set one. */
#include "words.h"
#include <stdio.h>
#include <string.h>

const BareWord bare__commands[] = {
    { "click", BARE_CMD_CLICK, "click button \"Save\"" },
    { "double-click", BARE_CMD_DOUBLE, "double-click list-item \"Kitchen\"" },
    { "right-click", BARE_CMD_RIGHT, "right-click list-item \"Kitchen\"" },
    { "hover", BARE_CMD_HOVER, "hover button \"Save\"" },
    { "type", BARE_CMD_TYPE, "type \"Ada\" in edit \"Name\"" },
    { "key", BARE_CMD_KEY, "key ctrl+s" },
    { "scroll", BARE_CMD_SCROLL_BY, "scroll #list 300, or scroll #list to 50" },
    { "drag", BARE_CMD_DRAG_TO, "drag #card to #done, or drag #card by 40 0" },
    { "wait", BARE_CMD_WAIT, "wait 0.5" },
    { "resize", BARE_CMD_RESIZE, "resize 600x400" },
    { "drop", BARE_CMD_DROP, "drop \"photo.png\"" },
    { "answer-dialog", BARE_CMD_ANSWER, "answer-dialog \"notes.txt\", or answer-dialog cancel" },
    { "close", BARE_CMD_CLOSE, "close" },
    { "window", BARE_CMD_WINDOW, "window \"Settings\"" },
    { "expect", BARE_CMD_EXPECT, "expect button \"Save\" enabled" },
    { "shot", BARE_CMD_SHOT, "shot \"settings.png\"" },
    { "tree", BARE_CMD_TREE, "tree" },
    { NULL, 0, NULL },
};

const char *const bare__states[BARE_WANTS] = {
    [BARE_WANT_VISIBLE] = "", [BARE_WANT_GONE] = "gone", [BARE_WANT_ABSENT] = "absent", [BARE_WANT_CHECKED] = "checked",
    [BARE_WANT_UNCHECKED] = "unchecked", [BARE_WANT_SELECTED] = "selected", [BARE_WANT_FOCUSED] = "focused",
    [BARE_WANT_ENABLED] = "enabled", [BARE_WANT_DISABLED] = "disabled", [BARE_WANT_VALUE] = "value",
    [BARE_WANT_CONTAINS] = "contains", [BARE_WANT_COUNT] = "count",
};

const char *const bare__roles[BARE_ROLE_COUNT] = {
    [BARE_ROLE_NONE] = "box",
    [BARE_ROLE_BUTTON] = "button", [BARE_ROLE_SPLIT_BUTTON] = "split-button", [BARE_ROLE_LINK] = "link",
    [BARE_ROLE_CHECKBOX] = "checkbox", [BARE_ROLE_RADIO] = "radio", [BARE_ROLE_EDIT] = "edit",
    [BARE_ROLE_COMBO_BOX] = "combo-box", [BARE_ROLE_SLIDER] = "slider", [BARE_ROLE_PROGRESS] = "progress",
    [BARE_ROLE_TEXT] = "text", [BARE_ROLE_IMAGE] = "image",
    [BARE_ROLE_LIST] = "list", [BARE_ROLE_LIST_ITEM] = "list-item",
    [BARE_ROLE_TABLE] = "table", [BARE_ROLE_ROW] = "row", [BARE_ROLE_HEADER] = "header",
    [BARE_ROLE_HEADER_ITEM] = "header-item", [BARE_ROLE_TREE] = "tree", [BARE_ROLE_TREE_ITEM] = "tree-item",
    [BARE_ROLE_TAB_LIST] = "tab-list", [BARE_ROLE_TAB] = "tab",
    [BARE_ROLE_MENU_BAR] = "menu-bar", [BARE_ROLE_MENU] = "menu", [BARE_ROLE_MENU_ITEM] = "menu-item",
    [BARE_ROLE_TOOLBAR] = "toolbar", [BARE_ROLE_STATUS_BAR] = "status-bar", [BARE_ROLE_TOOLTIP] = "tooltip",
    [BARE_ROLE_GROUP] = "group", [BARE_ROLE_PANE] = "pane", [BARE_ROLE_DIALOG] = "dialog",
    [BARE_ROLE_SEPARATOR] = "separator", [BARE_ROLE_CELL] = "cell",
};

const char *bare__role_name(BareRole r) {
    const char *name = (int)r >= 0 && (int)r < BARE_ROLE_COUNT ? bare__roles[r] : NULL;
    return name ? name : "?";
}

BareRole bare__role_from(const char *name) {
    for (int r = 1; name && r < BARE_ROLE_COUNT; r++)
        if (bare__roles[r] && !strcmp(bare__roles[r], name)) return (BareRole)r;
    return BARE_ROLE_NONE;
}

/* ---- what people write instead -------------------------------------------- */

/* Two words come before the one they start with. */
const BareHint bare__command_hints[] = {
    { "double click", "double-click", NULL }, { "right click", "right-click", NULL },
    { "press", "key", "click" },
    { "tap", "click", NULL }, { "select", "click", NULL },
    { "check", "expect", NULL }, { "assert", "expect", NULL }, { "verify", "expect", NULL },
    { "fill", "type", NULL }, { "enter", "type", "key enter" },
    { "sleep", "wait", NULL },
    { "-", "", NULL }, { "*", "", NULL },     /* a list */
    { NULL, NULL, NULL },
};

const BareHint bare__role_hints[] = {
    { "the", "", NULL }, { "a", "", NULL }, { "on", "", NULL }, { "from", "", NULL },
    { "input", "edit", NULL }, { "field", "edit", NULL }, { "textbox", "edit", NULL }, { "label", "text", NULL },
    { "dropdown", "combo-box", NULL }, { "switch", "checkbox", NULL }, { "toggle", "checkbox", NULL }, { "item", "list-item", NULL },
    { NULL, NULL, NULL },
};

const BareHint bare__state_hints[] = {
    { "to be", "", NULL }, { "should be", "", NULL },
    { "visible", "", NULL }, { "exists", "", NULL }, { "shown", "", NULL }, { "present", "", NULL },
    { "hidden", "gone", "absent" }, { "not visible", "gone", "absent" }, { "not present", "gone", "absent" }, { "equals", "value", NULL },
    { "not checked", "unchecked", NULL }, { "not enabled", "disabled", NULL }, { "not disabled", "enabled", NULL },
    { "to have", "", NULL }, { "has", "", NULL }, { "have", "", NULL }, { "with", "", NULL },
    { NULL, NULL, NULL },
};

const BareHint bare__after_hints[] = {
    { "into", "in", NULL }, { "inside", "in", NULL }, { "within", "in", NULL }, { "of", "in", NULL }, { "from", "in", NULL },
    { "on", "in", NULL }, { "to", "in", NULL },
    { NULL, NULL, NULL },
};

const BareHint bare__key_hints[] = {
    { "cmd", "shortcut", NULL }, { "command", "shortcut", NULL }, { "meta", "shortcut", NULL }, { "control", "ctrl", NULL },
    { "option", "alt", NULL }, { "win", "super", NULL }, { "windows", "super", NULL },
    { "arrowup", "up", NULL }, { "arrowdown", "down", NULL }, { "arrowleft", "left", NULL }, { "arrowright", "right", NULL },
    { "pgup", "pageup", NULL }, { "pgdn", "pagedown", NULL }, { "plus", "equals", NULL },
    { NULL, NULL, NULL },
};

static char lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }

static bool same(const char *s, size_t n, const char *word) {
    for (size_t i = 0; i < n; i++) if (!word[i] || lower(s[i]) != word[i]) return false;
    return !word[n];
}

const BareHint *bare__hint(const BareHint *list, const char *s, const char *end, size_t *len) {
    for (; list->wrong; list++) {
        size_t n = strlen(list->wrong);
        if ((size_t)(end - s) < n || !same(s, n, list->wrong)) continue;
        if (s + n < end && s[n] != ' ' && s[n] != '\t' && s[n] != '"') continue;
        *len = n;
        return list;
    }
    return NULL;
}

/* ---- the nearest word ------------------------------------------------------ */

#define LONGEST 24   /* no word is longer */

static int edits(const char *s, size_t n, const char *word) {
    size_t m = strlen(word);
    if (n > LONGEST || m > LONGEST) return 99;
    int row[LONGEST + 1];
    for (size_t j = 0; j <= m; j++) row[j] = (int)j;
    for (size_t i = 1; i <= n; i++) {
        int corner = row[0];
        row[0] = (int)i;
        for (size_t j = 1; j <= m; j++) {
            int best = corner + (lower(s[i - 1]) != word[j - 1]);
            corner = row[j];
            if (row[j] + 1 < best) best = row[j] + 1;
            if (row[j - 1] + 1 < best) best = row[j - 1] + 1;
            row[j] = best;
        }
    }
    return row[m];
}

/* At most 2, and fewer than the letters: "go" isn't a misspelled "up". */
static bool near_enough(int d, size_t n) { return d <= 2 && (size_t)d < n; }

static bool letter(char c) { return lower(c) >= 'a' && lower(c) <= 'z'; }

static const char *closer(const char *s, size_t n, const char *word, const char *so_far, int *best) {
    while (n > 1 && strchr(".,:;?!", s[n - 1])) n--;
    for (size_t i = 0; i < n; i++) if (!letter(s[i]) && s[i] != '-' && s[i] != '_') return so_far;   /* box#a isn't a misspelled box */
    int d = edits(s, n, word);
    if (!near_enough(d, n) || d >= *best) return so_far;
    *best = d;
    return word;
}

const char *bare__role_near(const char *s, size_t n) {
    const char *found = NULL;
    int best = 99;
    if (n <= 4) best = 2;   /* most short words are 2 edits from "tab" or "row" */
    for (int r = 0; r < BARE_ROLE_COUNT; r++) if (bare__roles[r]) found = closer(s, n, bare__roles[r], found, &best);
    return found;
}

const char *bare__state_near(const char *s, size_t n) {
    const char *found = NULL;
    int best = 99;
    for (int w = 1; w < BARE_WANTS; w++)   /* the same first letter: "unselected" mustn't become "selected" */
        if (n && lower(s[0]) == bare__states[w][0]) found = closer(s, n, bare__states[w], found, &best);
    return found;
}

const char *bare__command_near(const char *s, size_t n) {
    const char *found = NULL;
    int best = n <= 4 ? 2 : 99;
    for (const BareWord *c = bare__commands; c->name; c++) found = closer(s, n, c->name, found, &best);
    return found;
}

/* ---- keys ------------------------------------------------------------------- */

/* The names BARE_EVENTS has (bare.c), other common spellings, and the rest of BareKey. */
static const struct { const char *name; int key; } keys[] = {
    { "enter", BARE_KEY_ENTER }, { "return", BARE_KEY_ENTER }, { "esc", BARE_KEY_ESCAPE }, { "escape", BARE_KEY_ESCAPE },
    { "space", BARE_KEY_SPACE }, { "tab", BARE_KEY_TAB }, { "backspace", BARE_KEY_BACKSPACE },
    { "delete", BARE_KEY_DELETE }, { "del", BARE_KEY_DELETE }, { "insert", BARE_KEY_INSERT },
    { "home", BARE_KEY_HOME }, { "end", BARE_KEY_END }, { "pageup", BARE_KEY_PAGE_UP }, { "pagedown", BARE_KEY_PAGE_DOWN },
    { "left", BARE_KEY_LEFT }, { "right", BARE_KEY_RIGHT }, { "up", BARE_KEY_UP }, { "down", BARE_KEY_DOWN },
    { "minus", BARE_KEY_MINUS }, { "-", BARE_KEY_MINUS }, { "equals", BARE_KEY_EQUALS }, { "=", BARE_KEY_EQUALS },
    { "comma", BARE_KEY_COMMA }, { ",", BARE_KEY_COMMA }, { "period", BARE_KEY_PERIOD }, { ".", BARE_KEY_PERIOD },
    { "slash", BARE_KEY_SLASH }, { "/", BARE_KEY_SLASH }, { "backslash", BARE_KEY_BACKSLASH }, { "\\", BARE_KEY_BACKSLASH },
    { "leftbracket", BARE_KEY_LEFT_BRACKET }, { "[", BARE_KEY_LEFT_BRACKET },
    { "rightbracket", BARE_KEY_RIGHT_BRACKET }, { "]", BARE_KEY_RIGHT_BRACKET },
    { "semicolon", BARE_KEY_SEMICOLON }, { "apostrophe", BARE_KEY_APOSTROPHE }, { "grave", BARE_KEY_GRAVE },
};
#define KEYS (sizeof keys / sizeof keys[0])

int bare__key_from(const char *s, size_t n) {
    char c = n ? lower(s[0]) : 0;
    if (n == 1 && c >= 'a' && c <= 'z') return BARE_KEY_A + (c - 'a');
    if (n == 1 && c >= '0' && c <= '9') return BARE_KEY_0 + (c - '0');
    if (n == 2 && c == 'f' && s[1] >= '1' && s[1] <= '9') return BARE_KEY_F1 + (s[1] - '1');
    if (n == 3 && c == 'f' && s[1] == '1' && s[2] >= '0' && s[2] <= '2') return BARE_KEY_F10 + (s[2] - '0');
    for (size_t i = 0; i < KEYS; i++) if (same(s, n, keys[i].name)) return keys[i].key;
    return BARE_KEY_NONE;
}

int bare__mod_from(const char *s, size_t n) {
    static const struct { const char *name; int mod; } mods[] = {
        { "ctrl", BARE_MOD_CTRL }, { "shift", BARE_MOD_SHIFT }, { "alt", BARE_MOD_ALT }, { "super", BARE_MOD_SUPER },
        { "shortcut", BARE_MOD_SHORTCUT },
    };
    for (size_t i = 0; i < sizeof mods / sizeof mods[0]; i++) if (same(s, n, mods[i].name)) return mods[i].mod;
    return 0;
}

void bare__keys_near(const char *s, size_t n, char *out, size_t size) {
    size_t len = 0;
    int found = 0;
    out[0] = 0;
    for (int d = 1; d <= 2; d++)
        for (size_t i = 0; i < KEYS && found < 3; i++) {
            size_t m = strlen(keys[i].name);
            if (m < 2 || edits(s, n, keys[i].name) != d || !near_enough(d, n) || len + m + 3 > size) continue;
            len += (size_t)snprintf(out + len, size - len, "%s%s", found++ ? ", " : "", keys[i].name);
        }
}

bool bare__negates(const char *s, const char *end) {
    static const char *const words[] = { "not", "no", "never", "without", "neither", "cannot", "isn't", "isnt", "doesn't", "doesnt", "don't",
        "dont", "aren't", "arent", "can't", "cant", "wasn't", "won't", "shouldn't", "shouldnt" };
    for (size_t i = 0; i < sizeof words / sizeof words[0]; i++) if (same(s, (size_t)(end - s), words[i])) return true;
    return false;
}

/* ---- what a suggestion may leave out ------------------------------------------ */

typedef enum When { ALWAYS, NOT_IN_EXPECT, POSITIVE } When;   /* POSITIVE: when nothing in the line is negated */

/* The only words that can go without anything in their place. Never one that can change what a line means: not, has, with, of, or,
 * more, but... Those need a repair that was made for them. */
static const struct { const char *word; When when; } nothing[] = {
    { "to", ALWAYS }, { "be", ALWAYS }, { "is", ALWAYS }, { "are", ALWAYS }, { "should", ALWAYS }, { "the", ALWAYS }, { "a", ALWAYS },
    { "an", ALWAYS }, { "from", ALWAYS },
    { "on", NOT_IN_EXPECT },            /* checkbox "x" on */
    { "visible", POSITIVE }, { "exists", POSITIVE }, { "shown", POSITIVE }, { "present", POSITIVE },
};

bool bare__means_nothing(const char *s, const char *end, bool expects, bool turned) {
    for (size_t i = 0; i < sizeof nothing / sizeof nothing[0]; i++)
        if (same(s, (size_t)(end - s), nothing[i].word))
            return nothing[i].when == ALWAYS || (nothing[i].when == POSITIVE ? !turned : !expects);
    return false;
}

bool bare__says_visible(const char *s, const char *end) {
    for (size_t i = 0; i < sizeof nothing / sizeof nothing[0]; i++)
        if (nothing[i].when == POSITIVE && same(s, (size_t)(end - s), nothing[i].word)) return true;
    return false;
}

static const char *a_number(const char *s, const char *end, bool whole) {
    if (s < end && *s == '-') s++;
    const char *from = s;
    if (s < end && *s == '.') return NULL;
    while (s < end && ((*s >= '0' && *s <= '9') || (*s == '.' && !whole && s + 1 < end && s[1] >= '0' && s[1] <= '9'))) s++;
    return s > from ? s : NULL;
}

/* As print in target.c writes them, and as it wrote them before every box had a .label: an app may have been built then. */
const char *bare__printed(const char *s, const char *end) {
    static const char *const remarks[] = { "clickable?", "! no name: give it .label", "! no name: give it .a11y.label", "! no role",
                                           "! .a11y.disabled doesn't stop clicks: use .disabled" };
    const char *to = NULL;
    if (s < end && (*s == '[' || *s == '(')) {
        const char *after = *s == '[' ? ", x]" : ")";       /* what follows each number */
        bool range = *s == '(';
        to = a_number(s + 1, end, !range);
        if (range) to = to && end - to > 2 && to[0] == '.' && to[1] == '.' ? a_number(to + 2, end, false) : NULL;
        for (; to && *after; after++) {
            if (to == end || *to != *after) return NULL;
            to++;
            if (after[1]) to = a_number(to, end, true);
        }
    }
    for (size_t i = 0; !to && i < sizeof remarks / sizeof remarks[0]; i++) {
        size_t n = strlen(remarks[i]);
        if ((size_t)(end - s) >= n && !memcmp(s, remarks[i], n)) to = s + n;
        if (to && to < end && *to != ' ' && *to != '\t' && *to != ';') to = NULL;
    }
    return to && (to == end || *to == ' ' || *to == '\t' || *to == ';') ? to : NULL;
}

bool bare__ordinary(const char *s, const char *end) {
    static const char *const joins[] = { "in", "to", "by", "is", "be", "and", "or", "of", "has", "have", "with", "but", "more", "then", "if",
                                         "should", "for", "into", "inside", "within", "from", "on" };
    size_t n = (size_t)(end - s), len;
    if (!n || !(letter(*s) || (unsigned char)*s >= 0x80) || bare__negates(s, end) || end[-1] == '?') return false;
    for (const char *c = s; c < end; c++) if (strchr("#\"[](){},", *c)) return false;
    for (size_t i = 0; i < sizeof joins / sizeof joins[0]; i++) if (n == strlen(joins[i]) && !memcmp(s, joins[i], n)) return false;
    if (*s >= 'a' && *s <= 'z') {   /* Close is a name, close a command, and buton neither */
        const BareHint *command = bare__hint(bare__command_hints, s, end, &len);
        const char *found = command && len == n ? command->wrong : NULL;
        int best = 2;                   /* at most one letter is wrong: hello isn't a cell */
        for (const BareWord *c = bare__commands; c->name; c++) found = closer(s, n, c->name, found, &best);
        for (int r = 0; r < BARE_ROLE_COUNT; r++) if (bare__roles[r]) found = closer(s, n, bare__roles[r], found, &best);
        for (int w = 1; w < BARE_WANTS; w++) found = closer(s, n, bare__states[w], found, &best);
        if (found) return false;
    }
    while (n > 1 && strchr(".,:;?!", s[n - 1])) n--;
    for (int w = 1; w < BARE_WANTS; w++) if (same(s, n, bare__states[w])) return false;
    for (int r = 0; r < BARE_ROLE_COUNT; r++) if (bare__roles[r] && same(s, n, bare__roles[r])) return false;
    const BareHint *role = bare__hint(bare__role_hints, s, s + n, &len);
    return !bare__hint(bare__state_hints, s, s + n, &len) && !(role && role->right[0]);
}
