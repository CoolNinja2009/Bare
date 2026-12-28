/* The language of bare test (test/script.h). This program has nothing of the library in it, as the tool. */
#include "bare_test.h"
#include "test/script.h"
#include <locale.h>
#include <stdlib.h>
#include <string.h>

static BareScript s;

static bool parse(const char *text) {
    bare__script_free(&s);
    return bare__script_parse(text, strlen(text), false, &s);
}
/* The only command of a correct script. */
static const BareCommand *one(const char *text) {
    static const BareCommand none = { 0 };
    if (parse(text) && s.count == 1) return s.at;
    printf("       %s\n       -> %d commands, line %d: %s\n", text, s.count, s.error_line, s.error);
    return &none;
}
static bool target_is(const BareTarget *t, BareRole role, const char *name, const char *id) {
    return t->role == role && t->has_name == (name != NULL) && !strcmp(t->name, name ? name : "") && !strcmp(t->id, id ? id : "");
}
/* This script is wrong, in this line and with all of these words, up to a NULL. */
static bool says(const char *text, int line, const char *const *words) {
    bool ok = !parse(text) && s.error_line == line && s.count == 0 && !s.at;
    for (; *words; words++) ok = ok && strstr(s.error, *words);
    if (!ok) printf("       %s\n       -> line %d: %s\n", text, s.error_line, s.error);
    return ok;
}
#define WRONG(text, ...) CHECK(says(text, 1, (const char *const[]){ __VA_ARGS__, NULL }))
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
/* The whole message. */
static bool exactly(const char *text, const char *want) {
    if (!parse(text) && !strcmp(s.error, want)) return true;
    printf("       got  %s\n       want %s\n", s.error, want);
    return false;
}

TEST(mouse_commands) {
    static const struct { const char *word; BareCommandKind kind; } all[] = {
        { "click", BARE_CMD_CLICK }, { "double-click", BARE_CMD_DOUBLE }, { "right-click", BARE_CMD_RIGHT }, { "hover", BARE_CMD_HOVER } };
    for (int i = 0; i < 4; i++) {
        char line[64];
        snprintf(line, sizeof line, "%s button \"Save\"", all[i].word);
        const BareCommand *c = one(line);
        CHECK(c->kind == all[i].kind && c->has_target && c->line == 1);
        CHECK(target_is(&c->target, BARE_ROLE_BUTTON, "Save", NULL));
        CHECK(!strcmp(c->source, line));
    }
}

TEST(type_in_target) {
    const BareCommand *c = one("type \"Ada L\\\"\" in edit \"Name\" #name");
    CHECK(c->kind == BARE_CMD_TYPE && c->has_target && !strcmp(c->text, "Ada L\""));
    CHECK(target_is(&c->target, BARE_ROLE_EDIT, "Name", "name"));
    c = one("type \"a\\nb\"");
    CHECK(c->kind == BARE_CMD_TYPE && !c->has_target && !strcmp(c->text, "a\nb"));
}

TEST(keys) {
    static const struct { const char *chord; int key, mods; } all[] = {
        { "ctrl+s", BARE_KEY_S, BARE_MOD_CTRL }, { "shortcut+s", BARE_KEY_S, BARE_MOD_SHORTCUT },
        { "Ctrl+Shift+Z", BARE_KEY_Z, BARE_MOD_CTRL | BARE_MOD_SHIFT }, { "alt+super+f12", BARE_KEY_F12, BARE_MOD_ALT | BARE_MOD_SUPER },
        { "enter", BARE_KEY_ENTER, 0 }, { "return", BARE_KEY_ENTER, 0 }, { "esc", BARE_KEY_ESCAPE, 0 }, { "Escape", BARE_KEY_ESCAPE, 0 },
        { "del", BARE_KEY_DELETE, 0 }, { "delete", BARE_KEY_DELETE, 0 }, { "pageup", BARE_KEY_PAGE_UP, 0 }, { "up", BARE_KEY_UP, 0 },
        { "f1", BARE_KEY_F1, 0 }, { "f9", BARE_KEY_F9, 0 }, { "f10", BARE_KEY_F10, 0 }, { "0", BARE_KEY_0, 0 }, { "9", BARE_KEY_9, 0 },
        { "ctrl+minus", BARE_KEY_MINUS, BARE_MOD_CTRL }, { "ctrl+-", BARE_KEY_MINUS, BARE_MOD_CTRL }, { "ctrl+/", BARE_KEY_SLASH, BARE_MOD_CTRL } };
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) {
        char line[64];
        snprintf(line, sizeof line, "key %s", all[i].chord);
        const BareCommand *c = one(line);
        CHECK(c->kind == BARE_CMD_KEY && c->key == all[i].key && c->mods == all[i].mods);
    }
    WRONG("key", "needs a key", "key ctrl+s");
    WRONG("key ctrl", "missing after ctrl");
    WRONG("key ctrl+", "missing after ctrl+");
    WRONG("key ctrl + s", "no spaces");
    WRONG("key f13", "unknown key \"f13\"", "f1 to f12");
    WRONG("key f0", "unknown key");
    WRONG("key ctrl+entr", "unknown key \"entr\". Near: enter");
    WRONG("key pagup", "Near: pageup");
    WRONG("key cmd+s", "Did you mean: key shortcut+s?");
    WRONG("key ArrowDown", "Did you mean: key down?");
    WRONG("key ctrl++", "Did you mean: key ctrl+equals?");
    WRONG("key ctrl+ctrl+s", "ctrl is there twice");
    WRONG("key a+b", "a can't be held down");
    WRONG("key \"ctrl+s\"", "without quotes", "Did you mean: key ctrl+s?");
    WRONG("key enter enter", "one word too many");
}

TEST(scroll) {
    const BareCommand *c = one("scroll #list 300");
    CHECK(c->kind == BARE_CMD_SCROLL_BY && c->has_target && c->y == 300 && c->x == 0 && target_is(&c->target, 0, NULL, "list"));
    CHECK(one("scroll list \"Files\" -20.5")->y == -20.5f);
    c = one("scroll #list to 5000");
    CHECK(c->kind == BARE_CMD_SCROLL_TO && c->x == 5000 && c->y == 0);
    WRONG("scroll #list", "needs a number", "scroll #list 300, or scroll #list to 50");
    WRONG("scroll #list down 300", "Did you mean: scroll #list 300?");
    WRONG("scroll #list up 300", "Did you mean: scroll #list -300?");
    WRONG("scroll #list by 300", "Did you mean: scroll #list 300?");
    WRONG("scroll down 300", "element to scroll first");
    WRONG("scroll 300", "element to scroll first");
    WRONG("scroll #list to 1.5", "whole number");
    WRONG("scroll #list to -1", "0 to 16777216");
    WRONG("scroll #list 9999999", "-1000000 to 1000000");
    WRONG("scroll #list 0", "does nothing");
}

TEST(drag) {
    const BareCommand *c = one("drag #card to list \"Done\"");
    CHECK(c->kind == BARE_CMD_DRAG_TO && target_is(&c->target, 0, NULL, "card") && target_is(&c->to, BARE_ROLE_LIST, "Done", NULL));
    c = one("drag slider \"Volume\" by 40 -2.5");
    CHECK(c->kind == BARE_CMD_DRAG_BY && c->x == 40 && c->y == -2.5f && target_is(&c->target, BARE_ROLE_SLIDER, "Volume", NULL));
    WRONG("drag #card", "to and an element, or by and two numbers");
    WRONG("drag #card to", "element is missing");
    WRONG("drag #card by 40", "needs a number", "drag #card by 40 0");
    WRONG("drag #card by 40,0", "not \"40,0\"");
    WRONG("drag #card by 1 2 3", "one number too many");
    WRONG("drag #card by 0 0", "does nothing");
    WRONG("drag #a to by 40 0", "For example: drag #card by 40 0");
    WRONG("drag slider \"V\" to 40", "For example: drag #card by 40 0");
    CHECK(means("drag from #a to #b", "drag #a to #b"));
}

TEST(other_commands) {
    CHECK(one("wait 0.5")->kind == BARE_CMD_WAIT && s.at[0].x == 0.5f);
    CHECK(one("wait 0")->x == 0 && one("wait 3600")->x == 3600);
    const BareCommand *c = one("resize 600x400");
    CHECK(c->kind == BARE_CMD_RESIZE && c->x == 600 && c->y == 400);
    CHECK(one("resize 1x16384")->y == 16384);
    c = one("drop \"C:\\\\my files\\\\a.txt\"");
    CHECK(c->kind == BARE_CMD_DROP && !strcmp(c->text, "C:\\my files\\a.txt"));
    c = one("answer-dialog \"notes.txt\"");
    CHECK(c->kind == BARE_CMD_ANSWER && !strcmp(c->text, "notes.txt"));
    CHECK(one("answer-dialog cancel")->kind == BARE_CMD_ANSWER && !s.at[0].text);
    CHECK(one("close")->kind == BARE_CMD_CLOSE && !s.at[0].has_target);
    c = one("window \"Settings\"");
    CHECK(c->kind == BARE_CMD_WINDOW && !strcmp(c->text, "Settings"));
    c = one("shot \"out/a.png\"");
    CHECK(c->kind == BARE_CMD_SHOT && !strcmp(c->text, "out/a.png"));
    CHECK(one("tree")->kind == BARE_CMD_TREE);

    WRONG("wait", "wait needs a number");
    WRONG("wait -1", "0 to 3600");
    WRONG("wait 3601", "0 to 3600");
    WRONG("wait for text \"Saved\"", "expect waits", "expect text \"Saved\"");
    WRONG("wait \"2\"", "Did you mean: wait 2?");
    WRONG("resize 600 400", "without spaces", "Did you mean: resize 600x400?");
    WRONG("resize big", "resize 600x400");
    WRONG("wait 500ms", "a number of seconds", "For example: wait 0.5");
    WRONG("resize 0x400", "1 to 16384");
    WRONG("resize 600x16385", "1 to 16384");
    WRONG("resize 600x4.5", "whole number");
    WRONG("resize 600x", "whole number");
    WRONG("drop \"\"", "empty");
    WRONG("drop \"C:\\new.txt\"", "no path has");          /* \n is a line break */
    WRONG("drop \"C:\\Users\\a.txt\"", "Did you mean: drop \"C:\\\\Users\\\\a.txt\"?");
    WRONG("answer-dialog", "needs a text", "answer-dialog cancel");
    CHECK(means("answer-dialog Cancel", "answer-dialog cancel"));
    CHECK(means("answer-dialog \"cancel\"", "answer-dialog cancel"));
    WRONG("window \"\"", "empty");
    WRONG("shot \"a.jpg\"", "ends with .png");
    WRONG("shot page", "text in quotes", "For example: shot \"settings.png\"");
    WRONG("close button \"X\"", "button is a second element");
    WRONG("tree all", "one word too many");
}

TEST(numbers) {
    CHECK(one("wait 000.250")->x == 0.25f && one("wait 0.1")->x == 0.1f && one("wait 1.00000000000000000000001")->x == 1);
    static const char *const bad[] = { "nan", "inf", "1e3", "0x10", "1.", ".5", "+1", "1,5", "--1", "1.2.3", "-", "5s", "500ms", "1_000",
                                       "99999999999999999999999999999999999999999999999999" };
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        char line[96];
        snprintf(line, sizeof line, "wait %s", bad[i]);
        CHECK(says(line, 1, (const char *const[]){ "wait", NULL }));
        snprintf(line, sizeof line, "scroll #a %s", bad[i]);
        CHECK(!parse(line));
    }
    char huge[2000] = "wait ";
    memset(huge + 5, '9', sizeof huge - 6);
    CHECK(!parse(huge) && strstr(s.error, "0 to 3600"));
    huge[5] = '0', huge[6] = '.';
    CHECK(parse(huge) && s.at[0].x == 1);
    if (setlocale(LC_ALL, "de-DE") || setlocale(LC_ALL, "de_DE.UTF-8")) {
        CHECK(one("wait 0.5")->x == 0.5f);
        CHECK(!parse("wait 0,5"));
        setlocale(LC_ALL, "C");
    }
}

TEST(states) {
    static const struct { const char *text; BareWant want; } all[] = {
        { "", BARE_WANT_VISIBLE }, { "gone", BARE_WANT_GONE }, { "absent", BARE_WANT_ABSENT }, { "checked", BARE_WANT_CHECKED },
        { "unchecked", BARE_WANT_UNCHECKED }, { "selected", BARE_WANT_SELECTED }, { "focused", BARE_WANT_FOCUSED },
        { "enabled", BARE_WANT_ENABLED }, { "disabled", BARE_WANT_DISABLED }, { "value \"a b\"", BARE_WANT_VALUE },
        { "contains \"a b\"", BARE_WANT_CONTAINS }, { "count 3", BARE_WANT_COUNT } };
    for (int i = 0; i < 12; i++)
        for (int is = 0; is < (i ? 2 : 1); is++) {
            char line[96];
            snprintf(line, sizeof line, "expect checkbox \"Night mode\" %s%s", is ? "is " : "", all[i].text);
            const BareCommand *c = one(line);
            CHECK(c->kind == BARE_CMD_EXPECT && c->has_target && c->want == all[i].want);
            CHECK(target_is(&c->target, BARE_ROLE_CHECKBOX, "Night mode", NULL));
            CHECK((c->text != NULL) == (i == 9 || i == 10) && (!c->text || !strcmp(c->text, "a b")));
            CHECK(c->x == (i == 11 ? 3 : 0));
        }
    CHECK(one("expect #a value \"\"")->text[0] == 0);
    CHECK(one("expect #a count 0")->want == BARE_WANT_COUNT);
    CHECK(one("expect dialog")->target.role == BARE_ROLE_DIALOG && one("expect button enabled")->want == BARE_WANT_ENABLED);

    WRONG("expect checkbox \"x\" to be checked", "Did you mean: expect checkbox \"x\" checked?");
    WRONG("expect checkbox \"x\" should be checked", "Did you mean: expect checkbox \"x\" checked?");
    WRONG("expect checkbox \"x\" is not checked", "Did you mean: expect checkbox \"x\" is unchecked?");
    WRONG("expect text \"x\" visible", "Did you mean: expect text \"x\"?");
    WRONG("expect text \"x\" is visible", "Did you mean: expect text \"x\"?");
    WRONG("expect text \"x\" to be visible", "Did you mean: expect text \"x\"?");
    WRONG("expect text \"x\" hidden", "Did you mean: expect text \"x\" gone, or expect text \"x\" absent?");
    WRONG("expect text \"x\" is", "state is missing", "Did you mean: expect text \"x\"?");
    WRONG("expect button \"x\" enabeld", "Did you mean: expect button \"x\" enabled?");
    WRONG("expect button enabeld", "Did you mean: expect button enabled?");
    WRONG("expect text \"x\" not present", "absent?");
    WRONG("expect no text \"x\"", "Did you mean: expect text \"x\" gone, or expect text \"x\" absent?");
    WRONG("expect edit \"x\" equals \"y\"", "Did you mean: expect edit \"x\" value \"y\"?");
    WRONG("expect list-item \"x\" unselected", "unknown state \"unselected\". States: gone, absent", "For example");
    WRONG("expect checkbox \"x\" Checked", "Did you mean: expect checkbox \"x\" checked?");
    WRONG("expect edit \"x\" \"Ada\"", "Did you mean: expect edit \"x\" value \"Ada\"?");
    WRONG("expect edit \"x\" value Ada", "Did you mean: expect edit \"x\" value \"Ada\"?");
    WRONG("expect edit \"x\" value", "value needs a text in quotes");
    WRONG("expect edit \"x\" contains \"\"", "always true");
    WRONG("expect #a count", "count needs a number");
    WRONG("expect #a count -1", "0 to 16777216");
    WRONG("expect #a count 1.5", "whole number");
    WRONG("expect #a count \"3\"", "Did you mean: expect #a count 3?");
    WRONG("expect", "element is missing");
}

TEST(one_state_per_expect) {
    CHECK(exactly("expect checkbox \"x\" checked enabled", "one state per expect, so this takes two of them. "
                  "Did you mean: expect checkbox \"x\" checked; expect checkbox \"x\" enabled?"));
    CHECK(means("expect checkbox \"x\" is checked and enabled", "expect checkbox \"x\" is checked; expect checkbox \"x\" enabled"));
    CHECK(means("expect edit \"x\" in #a value \"y\" focused", "expect edit \"x\" in #a value \"y\"; expect edit \"x\" in #a focused"));
    CHECK(means("expect #a count 3 checked", "expect #a count 3; expect #a checked"));
    CHECK(means("expect #a checked and", NULL));
    WRONG("expect #a checked and \"b", "closing \"");
}

TEST(expect_exit_must_be_last) {
    CHECK(one("expect exit")->kind == BARE_CMD_EXPECT_EXIT && !s.at[0].has_target);
    CHECK(parse("click button \"Quit\"\nexpect exit\n\n# the end\n") && s.count == 2);
    CHECK(says("close\nexpect exit\n\nclick button \"A\"", 2, (const char *const[]){ "last command", NULL }));
    WRONG("expect exit; expect exit", "last command");
    WRONG("expect exit 0", "one number too many");
}

TEST(bom_and_crlf) {
    CHECK(parse("\xEF\xBB\xBF" "click button \"A\"\r\n\r\n  key enter  \r\n\ttree\r") && s.count == 3);
    CHECK(s.at[0].line == 1 && s.at[1].line == 3 && s.at[2].line == 4);
    CHECK(!strcmp(s.at[1].source, "key enter") && !strcmp(s.at[2].source, "tree"));
    CHECK(says("tree\r\n\r\nclik #a\r\n", 3, (const char *const[]){ "Did you mean: click #a?", NULL }));
}

TEST(quotes_and_unicode) {
    CHECK(target_is(&one("click button \"Gr\xC3\xB6\xC3\x9F" "e \\\"L\\\"\"")->target, BARE_ROLE_BUTTON, "Gr\xC3\xB6\xC3\x9F" "e \"L\"", NULL));
    CHECK(target_is(&one("click text \"\xE6\x9D\xB1\xE4\xBA\xAC \xF0\x9F\x98\x80\"")->target, BARE_ROLE_TEXT, "\xE6\x9D\xB1\xE4\xBA\xAC \xF0\x9F\x98\x80", NULL));
    CHECK(target_is(&one("click text \"a\\\\b\\n\\t\\x1b\\xE9\"")->target, BARE_ROLE_TEXT, "a\\b\n\t\x1b\xE9", NULL));
    CHECK(target_is(&one("click text \"'it' \xE2\x80\x9Cis\xE2\x80\x9D\"")->target, BARE_ROLE_TEXT, "'it' \xE2\x80\x9Cis\xE2\x80\x9D", NULL));
    WRONG("click button \"a\\q\"", "\\q isn't an escape", "Did you mean: click button \"a\\\\q\"?");
    WRONG("click button \"a\\x4\"", "isn't an escape");
    WRONG("click button \"a\\x4g\"", "isn't an escape");
    WRONG("click button \"a\\x00b\"", "\\x00");
    WRONG("click button \"Save", "closing \" is missing", "Did you mean: click button \"Save\"?");
    WRONG("click button \"Save\\", "closing \" is missing");
    WRONG("click button \"a\"b\"", "right after the closing quote");
    WRONG("click button \"Save\",", "right after the closing quote");
    WRONG("click text \"the start\"...", "only the start of a long text");
    WRONG("type \"\\xff\"", "aren't UTF-8");
    WRONG("click button 'Save'", "double quotes", "Did you mean: click button \"Save\"?");
    WRONG("click button 'Don't \"save\"'", "Did you mean: click button \"Don't \\\"save\\\"\"?");
    WRONG("click button \xE2\x80\x9CSave\xE2\x80\x9D", "Did you mean: click button \"Save\"?");
    WRONG("click button `Save`", "Did you mean: click button \"Save\"?");
    WRONG("click button 'Save", "double quotes");
    WRONG("click\xC2\xA0" "button \"Save\"", "no-break space", "Did you mean: click button \"Save\"?");
}

TEST(semicolons_and_comments) {
    CHECK(parse("# first; tree\nclick button \"a; b # c\"; key enter;; tree # last; tree\n;\n#\n#\ttab\n") && s.count == 3);
    CHECK(!strcmp(s.at[0].target.name, "a; b # c") && !strcmp(s.at[0].source, "click button \"a; b # c\""));
    CHECK(!strcmp(s.at[2].source, "tree") && s.at[2].line == 2);
    CHECK(parse("") && s.count == 0 && parse("\n\n# x") && s.count == 0);
    CHECK(bare__script_parse(NULL, 0, false, &s) && s.count == 0);
    WRONG("click button \"a\" #save #why", "space after the #", "For example");
    WRONG("click button \"a\" #save #why we do it", "a second element needs a line of its own", "For example");
    CHECK(means("expect text \"x\" absent #still not there", NULL));
    /* a check mustn't hide in a comment */
    WRONG("expect dialog # settings gone", "leave out the space: #settings", "on a line of its own");
    WRONG("click button \"x\" in # todo", "leave out the space: #todo");
    WRONG("click # save", "leave out the space");
    CHECK(parse("expect dialog \"x\" # settings gone") && parse("expect dialog gone # it was open") && parse("key tab # next") && parse("tree # all"));
    WRONG("expect button # the only one", "\"# the only one\"", "If it's a comment, put it on a line of its own");
    CHECK(parse("# the only one\nexpect button"));
    static const char hidden[] = "click #a # save; expect #b gone";
    CHECK(!bare__script_parse(hidden, strlen(hidden), true, &s) && strstr(s.error, "runs to the end of the line") && s.error_line == 1);
    CHECK(!bare__script_parse(hidden + 9, strlen(hidden) - 9, true, &s) && !s.at);
    CHECK(bare__script_parse(hidden, strlen(hidden), false, &s) && s.count == 1);
    CHECK(bare__script_parse("tree # x\ntree; tree # y", 23, true, &s) && s.count == 3);
    WRONG("#click the button", "comment has a space after the #");
    WRONG("// save it", "starts with # and a space");
}

TEST(ids) {
    CHECK(target_is(&one("click #save")->target, 0, NULL, "save") && !s.at[0].target.any_box);
    CHECK(parse("click #save # save it") && s.count == 1);
    const BareTarget *t = &one("click #room[1]")->target;
    CHECK(!strcmp(t->id, "room") && t->has_index && t->index == 1);
    t = &one("click #\"my row[3]\"")->target;
    CHECK(!strcmp(t->id, "my row") && t->has_index && t->index == 3);
    t = &one("click #a[4294967295]")->target;
    CHECK(!strcmp(t->id, "a") && t->has_index && t->index == 4294967295u);
    t = &one("click #a[2][0]")->target;
    CHECK(!strcmp(t->id, "a[2]") && t->has_index && t->index == 0);
    static const char *const plain[] = { "a[4294967296]", "a[01]", "a[]", "a[x]", "a[1", "a]", "a/b.c:d-e_f", "t\xC3\xA9st", "a[99999999999999999999]" };
    for (size_t i = 0; i < sizeof plain / sizeof plain[0]; i++) {
        char line[64];
        snprintf(line, sizeof line, "click #%s", plain[i]);
        t = &one(line)->target;
        CHECK(!strcmp(t->id, plain[i]) && !t->has_index);
    }
    CHECK(target_is(&one("click edit \"Name\" #name")->target, BARE_ROLE_EDIT, "Name", "name"));
    t = &one("click box #card \"Open\"")->target;
    CHECK(target_is(t, 0, "Open", "card") && t->any_box);
    CHECK(target_is(&one("click #card \"Open\"")->target, 0, "Open", "card"));
    CHECK(target_is(&one("click button \"\"")->target, BARE_ROLE_BUTTON, "", NULL));
    WRONG("click #\"\"", "can't be empty");
    WRONG("click #save,", "Did you mean: click #\"save,\"?");
    WRONG("click #a #b", "#b is one too many");
    WRONG("click #\"a", "closing \"");
}

TEST(in) {
    const BareTarget *t = &one("click button \"Delete\" in list-item \"Milk\" #todo[3] in #list")->target;
    CHECK(target_is(t, BARE_ROLE_BUTTON, "Delete", NULL) && t->in && target_is(t->in, BARE_ROLE_LIST_ITEM, "Milk", "todo"));
    CHECK(t->in->has_index && t->in->index == 3 && t->in->in && target_is(t->in->in, 0, NULL, "list") && !t->in->in->in);
    CHECK(one("drag #a in #b to #c in #d")->target.in && s.at[0].to.in);
    CHECK(one("expect button \"x\" in #a disabled")->want == BARE_WANT_DISABLED);
    CHECK(parse("click #a in #b in #c in #d in #e"));
    WRONG("click #a in #b in #c in #d in #e in #f", "at most 4");
    WRONG("click button \"x\" in", "element is missing");
    WRONG("click button \"x\" inside #a", "Did you mean: click button \"x\" in #a?");
    WRONG("type \"x\" into edit \"Name\"", "Did you mean: type \"x\" in edit \"Name\"?");
    WRONG("click button \"x\" #a list-item \"y\"", "goes after in", "For example");
}

TEST(unknown_words) {
    CHECK(exactly("press \"Save\"", "unknown command \"press\". A key is written like key ctrl+s. Did you mean: click button \"Save\"?"));
    WRONG("press button \"Save\"", "click button \"Save\"?");
    WRONG("press enter", "Did you mean: key enter?");
    WRONG("press Save", "click button \"Save\"?");
    WRONG("tap button \"Save\"", "unknown command \"tap\". Did you mean: click button \"Save\"?");
    WRONG("select list-item \"x\"", "Did you mean: click list-item \"x\"?");
    WRONG("assert text \"x\"", "Did you mean: expect text \"x\"?");
    WRONG("verify button \"x\" is enabled", "Did you mean: expect button \"x\" is enabled?");
    WRONG("check button \"x\"", "Did you mean: expect button \"x\"?");
    WRONG("check checkbox \"x\"", "Did you mean: click checkbox \"x\", or expect checkbox \"x\" checked?");
    WRONG("fill \"Ada\" in edit \"Name\"", "Did you mean: type \"Ada\" in edit \"Name\"?");
    WRONG("fill edit \"Name\" with \"Ada\"", "For example: type \"Ada\" in edit \"Name\"");
    WRONG("enter \"Ada\"", "Did you mean: type \"Ada\"?");
    WRONG("enter", "Did you mean: key enter?");
    WRONG("sleep 1", "Did you mean: wait 1?");
    WRONG("double click #a", "Did you mean: double-click #a?");
    WRONG("Click button \"Save\"", "Did you mean: click button \"Save\"?");
    WRONG("expct text \"x\"", "Did you mean: expect text \"x\"?");
    WRONG("frobnicate", "Commands: click, double-click");
    WRONG("button \"Save\"", "starts with a command", "Did you mean: click button \"Save\", or expect button \"Save\"?");
    WRONG("- click button \"Save\"", "Did you mean: click button \"Save\"?");
    WRONG("```", "leave out the lines with ```");
    CHECK(says("tree\n```bash\ntree", 2, (const char *const[]){ "```", NULL }));

    CHECK(exactly("click \"Save\"", "\"Save\" needs its role before it. Did you mean: click button \"Save\", or click text \"Save\"?"));
    WRONG("click Save", "Did you mean: click button \"Save\", or click text \"Save\"?");
    WRONG("click Save as", "Did you mean: click button \"Save as\", or click text \"Save as\"?");
    WRONG("click 'Save'", "double quotes", "Did you mean: click button \"Save\", or click text \"Save\"?");
    WRONG("click button Save", "goes in quotes", "Did you mean: click button \"Save\"?");
    WRONG("expect button Save enabled", "Did you mean: expect button \"Save\" enabled?");
    WRONG("expect \"Saved\"", "Did you mean: expect text \"Saved\", or expect button \"Saved\"?");
    WRONG("click buton \"Save\"", "unknown role \"buton\". Did you mean: click button \"Save\"?");
    WRONG("click Button \"Save\"", "Did you mean: click button \"Save\"?");
    WRONG("click on the button \"Save\"", "Did you mean: click button \"Save\"?");
    WRONG("type \"x\" in input \"Name\"", "Did you mean: type \"x\" in edit \"Name\"?");
    WRONG("click gizmo \"Save\"", "unknown role \"gizmo\". Some roles: button");
    WRONG("click", "element is missing", "click button \"Save\"");
    WRONG("click button \"Save\" now", "now is one word too many");
    WRONG("click button \"Save\" and expect #a", "one command per line");
    WRONG("type \"\" in edit \"Name\"", "types nothing", "key backspace");
    WRONG("type Ada", "Did you mean: type \"Ada\"?");
}

/* What bare tree prints, pasted as it is. */
TEST(pasted_lines) {
    WRONG("expect checkbox \"Night mode\" checked [296,143 118x21]", "leave out [296,143 118x21]",
          "Did you mean: expect checkbox \"Night mode\" checked?");
    WRONG("click button \"Save\" #save disabled [384,467 73x41]", "only expect takes a state", "leave out disabled");
    WRONG("click slider \"\" 40 (0..100) [382,217 240x24]   ! no name: give it .a11y.label", "leave out 40 (0..100)");
    CHECK(means("click slider \"\" [382,217 240x24]   ! no name: give it .a11y.label", "click slider \"\""));
    WRONG("click slider \"\" 40 (0..100) [382,217 240x24]   ! no name: give it .label", "leave out 40 (0..100)");
    CHECK(means("click slider \"\" [382,217 240x24]   ! no name: give it .label", "click slider \"\""));
    WRONG("expect button \"Old\" disabled? [1,2 3x4]   ! .a11y.disabled doesn't stop clicks: use .disabled", "leave out disabled?");
    WRONG("click box #card \"Open\" clickable? [500,300 200x50]   ! no role", "Did you mean: click box #card \"Open\"?");
    WRONG("expect button \"x\" ! no role", "leave out ! no role");
    CHECK(means("expect edit \"Name\" #name value \"Ada\" focused [1,2 3x4]", "expect edit \"Name\" #name value \"Ada\"; expect edit \"Name\" #name focused"));
}

TEST(limits) {
    static char big[BARE_SCRIPT_BYTES + 2];
    memset(big, '\n', sizeof big);
    CHECK(bare__script_parse(big, BARE_SCRIPT_BYTES, false, &s) && s.count == 0);
    CHECK(!bare__script_parse(big, BARE_SCRIPT_BYTES + 1, false, &s) && strstr(s.error, "1048576") && s.error_line == 1);
    memset(big, ' ', sizeof big);
    CHECK(bare__script_parse(big, BARE_SCRIPT_LINE, false, &s));
    CHECK(!bare__script_parse(big, BARE_SCRIPT_LINE + 1, false, &s) && strstr(s.error, "65536 bytes") && s.error_line == 1);

    for (int i = 0; i <= BARE_SCRIPT_COMMANDS; i++) memcpy(big + i * 5, "tree\n", 5);
    CHECK(bare__script_parse(big, BARE_SCRIPT_COMMANDS * 5, false, &s) && s.count == BARE_SCRIPT_COMMANDS);
    bare__script_free(&s);
    CHECK(!bare__script_parse(big, (BARE_SCRIPT_COMMANDS + 1) * 5, false, &s));
    CHECK(s.error_line == BARE_SCRIPT_COMMANDS + 1 && strstr(s.error, "10000 commands") && !s.at);

    char line[600], name[300];
    memset(name, 'n', sizeof name);
    snprintf(line, sizeof line, "click button \"%.255s\"", name);
    CHECK(parse(line) && strlen(s.at[0].target.name) == 255);
    snprintf(line, sizeof line, "click button \"%.256s\"", name);
    WRONG(line, "256 bytes", "255");
    snprintf(line, sizeof line, "click #%.127s[7]", name);
    CHECK(parse(line) && strlen(s.at[0].target.id) == 127 && s.at[0].target.index == 7);
    snprintf(line, sizeof line, "click #%.128s", name);
    WRONG(line, "too long", "127");
    snprintf(line, sizeof line, "click #%.299s", name);
    WRONG(line, "too long", "127");
}

TEST(bytes) {
    CHECK(!bare__script_parse("tree\ntr\0e\n", 10, false, &s) && s.error_line == 2 && strstr(s.error, "NUL"));
    static const char *const bad[] = { "\xFF", "\xC3", "\xC0\x80", "\xE0\x80\x80", "\xED\xA0\x80", "\xF4\x90\x80\x80", "\x80", "\xE2\x82" };
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        char text[64];
        snprintf(text, sizeof text, "tree\n\ntype \"%s\"\ntree", bad[i]);
        CHECK(says(text, 3, (const char *const[]){ "UTF-8", NULL }));
        snprintf(text, sizeof text, "tree # %s", bad[i]);
        CHECK(says(text, 1, (const char *const[]){ "UTF-8", NULL }));
    }
    WRONG("type \"a\x1b[2J\"", "control character", "\\x1b");
    WRONG("tree\rtree", "control character");
    CHECK(!bare__script_parse("\xFF\xFEt\0", 4, false, &s) && strstr(s.error, "UTF-16") && s.error_line == 1);
}

TEST(freeing) {
    CHECK(!parse("click #a in #b\nclick #a in #b in"));
    CHECK(s.error[0] && s.error_line == 2);
    bare__script_free(&s);
    bare__script_free(&s);
    CHECK(s.error[0] && s.error_line == 2);           /* it's still there to print */
    CHECK(parse("click #a in #b"));
    bare__script_free(&s);
    bare__script_free(&s);
    CHECK(!s.at && !s.count);
    BareScript zero;
    memset(&zero, 0, sizeof zero);
    bare__script_free(&zero);
}

/* Changed, lost, added and doubled bytes: it never crashes, and an error always has a message and a line of the script. */
static uint32_t seed = 12345;
static uint32_t dice(uint32_t n) { seed = seed * 1664525u + 1013904223u; return (seed >> 8) % n; }

TEST(mutations) {
    static const char *const good =
        "click button \"Save\" #save in #room[1]; double-click list-item \"Gr\xC3\xB6\xC3\x9F" "e \\\"L\\\"\"\n"
        "type \"Ada\\n\" in edit \"Name\" #name # a comment\r\n"
        "key ctrl+shift+s\nscroll #list 300\nscroll list \"a\" to 5000\n"
        "drag #\"my row[3]\" to text \"\\x1b\\\\\"\ndrag #a by 40 -0.5\nwait 0.5\nresize 600x400\n"
        "drop \"a/b.txt\"; answer-dialog cancel\nwindow \"Two\"\n"
        "expect checkbox \"Night mode\" is checked\nexpect #a value \"x\"\nexpect box #a \"b\" count 3\n"
        "press 'Save'\nshot \"a.png\"\ntree\nclose\nexpect exit\n";
    static const char bits[] = "\"\"\"##;;\\\\ \n\n[]()+-.'`!?0123456789xn\xC3\xE2\xFF\0\x01";
    size_t len = strlen(good);
    int failed = 0, passed = 0, suggested = 0;
    static char text[2048];
    for (int round = 0; round < 60000; round++) {
        /* one line, or all of them: the first error hides what comes after it */
        size_t from = 0, n = len;
        if (round % 4) {
            from = dice((uint32_t)len);
            while (from && good[from - 1] != '\n') from--;
            n = (size_t)(strchr(good + from, '\n') - (good + from));
        }
        memcpy(text, good + from, n);
        for (uint32_t k = dice(4) + 1; k && n; k--) {
            size_t at = dice((uint32_t)n);
            switch (dice(5)) {
            case 0: text[at] = bits[dice(sizeof bits - 1)]; break;
            case 1: text[at] = (char)dice(256); break;
            case 2: memmove(text + at, text + at + 1, n - at - 1); n--; break;
            case 3: memmove(text + at + 1, text + at, n - at); text[at] = bits[dice(sizeof bits - 1)]; n++; break;
            default: n = at; break;
            }
        }
        char *copy = malloc(n ? n : 1);                 /* its own block, so a tool that looks for overruns sees one */
        CHECK(copy);
        memcpy(copy, text, n);
        int lines = 1;
        for (size_t i = 0; i < n; i++) lines += copy[i] == '\n';
        BareScript m;
        bool ok = bare__script_parse(copy, n, false, &m);
        free(copy);                                     /* the commands don't need the text */
        if (ok) {
            passed++;
            CHECK(!m.error[0] && !m.error_line && (m.count == 0) == (m.at == NULL));
            for (int i = 0; i < m.count; i++) {
                CHECK(m.at[i].kind && m.at[i].line >= 1 && m.at[i].line <= lines && m.at[i].source[0]);
                BareScript again;                       /* what a report shows is the command */
                CHECK(bare__script_parse(m.at[i].source, strlen(m.at[i].source), false, &again) && again.count == 1);
                CHECK(again.at[0].kind == m.at[i].kind && !strcmp(again.at[0].target.name, m.at[i].target.name));
                bare__script_free(&again);
            }
        } else {
            failed++;
            size_t e = strlen(m.error);
            CHECK(e > 10 && e < sizeof m.error - 1 && m.error_line >= 1 && m.error_line <= lines && !m.at && !m.count);
            for (size_t i = 0; i < e; i++) CHECK((unsigned char)m.error[i] >= 0x20 || m.error[i] == '\t');
            char *mean = strstr(m.error, "Did you mean: ");
            char said[600];                             /* and the message is itself UTF-8: a comment holds any text */
            snprintf(said, sizeof said, "# %s", m.error);
            BareScript again;
            CHECK(bare__script_parse(said, strlen(said), false, &again));
            if (mean) {                                 /* what else it has to be is in test_suggest.c */
                mean[strlen(mean) - 1] = 0;
                mean += 14;
                for (char *next; mean; mean = next) {
                    if ((next = strstr(mean, ", or ")) != NULL) *next = 0, next += 5;
                    CHECK(bare__script_parse(mean, strlen(mean), false, &again) && again.count >= 1);
                    bare__script_free(&again);
                    suggested++;
                }
            }
        }
        bare__script_free(&m);
        bare__script_free(&m);
    }
    printf("       %d wrong, %d right, %d suggestions\n", failed, passed, suggested);
    CHECK(failed > 10000 && passed > 1000 && suggested > 3000);
}

int main(int argc, char **argv) {
    if (argc > 1) {   /* test_script 'click Save': what it says */
        for (int i = 1; i < argc; i++) printf("%s\n    %s\n", argv[i], parse(argv[i]) ? "right" : s.error);
        return 0;
    }
    RUN(mouse_commands);
    RUN(type_in_target);
    RUN(keys);
    RUN(scroll);
    RUN(drag);
    RUN(other_commands);
    RUN(numbers);
    RUN(states);
    RUN(one_state_per_expect);
    RUN(expect_exit_must_be_last);
    RUN(bom_and_crlf);
    RUN(quotes_and_unicode);
    RUN(semicolons_and_comments);
    RUN(ids);
    RUN(in);
    RUN(unknown_words);
    RUN(pasted_lines);
    RUN(limits);
    RUN(bytes);
    RUN(freeing);
    RUN(mutations);
    bare__script_free(&s);
    return test_report();
}
