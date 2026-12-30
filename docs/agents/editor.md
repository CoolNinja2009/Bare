# The text editor
First read [the guide](../../agents%20please%20read%20this%20file%20and%20do%20what%20it%20tells.md). `bare_editor` is a whole editor in one call: undo, search and replace, several carets, line numbers, colors. Use it for code, notes and long files. For a name or a comment in a form use `bare_input`, with `.multiline = true` if it has more than one line. It shows plain text: no pictures in it, and no sizes that differ from line to line.

**An editor for a settings file,** with colors, search, undo and a mark for unsaved changes. The text belongs to a `BareDoc`, which is made before the loop. `colors` gets one line and says which part has which color. To open and save files, take `files.c` from [programs.md](programs.md).
```c
/* config.c */
#include "bare.h"

/* A line that begins with # is gray. In the others, what stands before the = is blue. */
static int colors(void *user, const char *line, int length, int *state, BareHighlight *out, int room) {
    int end = 0;
    (void)user, (void)state;   /* not needed here */
    if (length < 1 || room < 1) return 0;
    while (end < length && line[end] != '=') end++;
    if (line[0] == '#') out[0] = (BareHighlight){ .start = 0, .end = length, .color = BARE_HEX(0x8B949E), .italic = true };
    else if (end < length) out[0] = (BareHighlight){ .start = 0, .end = end, .color = BARE_HEX(0x79B8FF), .weight = BARE_BOLD };
    else return 0;
    return 1;   /* how many colors were written to out */
}

int main(void) {
    BareDoc *doc = bare_doc_create();
    bare_doc_set_text(doc, "# Server\nname = demo\nport = 8080\n", -1);
    bare_window(640, 420, "Config");
    while (bare_frame()) {
        BareTextPos caret = bare_doc_caret(doc);
        bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 16, .gap = 12) {
            bare_row(.width = BARE_GROW, .gap = 8, .align = BARE_CENTER) {
                if (bare_button("Undo").clicked) bare_doc_undo(doc);
                if (bare_button("Find").clicked) bare_editor_open(doc, BARE_EDITOR_BAR_FIND);
                bare_box(.width = BARE_GROW);
                bare_text(bare_fmt("Line %d of %d", caret.line + 1, bare_doc_lines(doc)), .color = bare_theme()->muted);
                bare_text(bare_doc_modified(doc) ? "Changed" : "Not changed", .color = bare_theme()->muted);
            }
            bare_editor(doc, .label = "Config", .line_numbers = true, .highlight_line = true, .comment = "# ", .highlight = colors);
        }
    }
    bare_doc_free(doc);
    bare_quit();
}
```
```
# config.test
expect text "Not changed"
type "debug" in edit "Config"
expect text "Changed"
expect text "Line 4 of 4"
key shortcut+slash
expect edit "Config" contains "# debug"
click button "Undo"
click button "Undo"
expect text "Not changed"
expect edit "Config" value "# Server\nname = demo\nport = 8080\n"
click button "Find"
type "port"
expect edit "Find" value "port"
```
Words are undone one by one, as in other editors: after `type "a b"` two undos bring the old text back. A color isn't seen by a test: take a `shot` and look at it.

## What it can do without your help
On macOS it is Cmd in place of Ctrl, and Option in place of Alt. Four are different there: redo is Cmd+Shift+Z, find the next is Cmd+G, replace is Cmd+Option+F, and go to a line is Ctrl+G.

| Keys | |
|---|---|
| Ctrl+Z, Ctrl+Y, Ctrl+X, Ctrl+C, Ctrl+V, Ctrl+A | undo, redo, cut, copy, paste, select all |
| Ctrl+F, F3, Ctrl+H, Ctrl+G | find, find the next, replace, go to a line. Each opens a bar in the editor |
| Ctrl+D, Ctrl+Shift+L, Alt and a click | one more caret at the next equal word; at all of them; where you click |
| Alt+Up, Alt+Down | move the line |
| Ctrl+Shift+K, Ctrl+/ | delete the line; make it a comment and back |
| Tab, Shift+Tab | move the lines in and out |

Ctrl+S isn't in it: saving is a matter of your app, see `files.c`.

## Pieces
**Notes instead of code:** the normal font, long lines that wrap, no numbers.
```c
static BareDoc *notes;
if (!notes) notes = bare_doc_create();
bare_editor(notes, .label = "Notes", .font = BARE_SANS, .size = 17, .line_height = 1.6f, .wrap = true);
```
**Ask before unsaved changes are lost.** In the pieces below, `doc` is your document from before the loop. With this one, the close button of the main window only asks. Put it after `bare_editor` and everything else, or the editor covers the dialog.
```c
static bool ask = false;
bare_window_guard_close(bare_doc_modified(doc));
if (bare_window_close_asked()) ask = true;
if (ask) {
    bare_column(.position = BARE_ABSOLUTE, .anchor = BARE_MIDDLE, .style = &bare_theme()->card, .a11y = { .role = BARE_ROLE_DIALOG }) {
        bare_text("Close without saving?");
        if (bare_button("Close").clicked) bare_window_close();
        if (bare_button("Keep on writing").clicked) ask = false;
    }
}
```
**A button that changes the text,** as if the user had typed it. It can be undone. The caret goes back into the text with `bare_focus`, so the user can type on.
```c
if (bare_button("Bold").clicked) {
    bare_doc_wrap(doc, "**", "**");   /* around what is selected */
    bare_focus(BARE_ID("text"));
}
if (bare_button("Date").clicked) bare_doc_insert(doc, "2030-01-31");
bare_editor(doc, .id = BARE_ID("text"), .label = "Text");
```
**Colors over more than one line,** such as a comment from `/*` to `*/`. `*state` is 0 in the first line, and each line gets what you left in it at the end of the line before.
```c
/* outside */
static int comments(void *user, const char *line, int length, int *state, BareHighlight *out, int room) {
    int count = 0, start = 0;
    (void)user;
    for (int i = 0; i < length; i++) {
        bool two = i + 1 < length;
        if (!*state && two && line[i] == '/' && line[i + 1] == '*') *state = 1, start = i++;
        else if (*state && two && line[i] == '*' && line[i + 1] == '/') {
            *state = 0, i++;
            if (count < room) out[count++] = (BareHighlight){ .start = start, .end = i + 1, .color = BARE_HEX(0x8B949E) };
        }
    }
    if (*state && count < room) out[count++] = (BareHighlight){ .start = start, .end = length, .color = BARE_HEX(0x8B949E) };
    return count;
}
```
**Search from your own code.** `bare_doc_find` gives the next place from a position on. This goes on from the caret, and after the last place from the top again.
```c
BareTextPos top = { 0, 0 }, start, end;
if (bare_button("Next error").clicked && (bare_doc_find(doc, "error", 0, bare_doc_caret(doc), &start, &end) ||
                                          bare_doc_find(doc, "error", 0, top, &start, &end))) bare_doc_select(doc, start, end);
```

## Fields and calls
| Field of `bare_editor` | |
|---|---|
| `.label` | its name, for tests and screen readers. Always write it |
| `.width`, `.height` | without them it fills its parent. The parent then needs a height |
| `.size`, `.line_height`, `.font` | 14, 1.5 and `BARE_MONO` without them |
| `.wrap`, `.line_numbers`, `.highlight_line`, `.whitespace` | long lines wrap; numbers; the line of the caret is lighter; spaces are shown |
| `.tab_size = 2`, `.spaces = true` | how wide Tab is (4 without it); Tab writes spaces |
| `.comment = "// "` | what Ctrl+/ puts before a line. Without it, Ctrl+/ does nothing |
| `.auto_close = "()[]{}"` | the second one comes with the first |
| `.ruler = 80`, `.minimap`, `.overview` | a line at column 80; a small picture of the text; a strip with all marks |
| `.read_only` | can be read, searched and copied, not changed |
| `.highlight` | your function for colors. The parts in `out` are in order and don't overlap |

| Call | |
|---|---|
| `bare_doc_load(path)`, `bare_doc_save(doc, path)` | from and to a file. `NULL` or `false`: it didn't work |
| `bare_doc_set_text(doc, text, -1)` | a new text. It clears undo |
| `const char *all = bare_doc_text(doc, &length);` | the whole text, until it changes. `length` is an `int` |
| `bare_doc_modified(doc)` | is something not saved? `bare_doc_mark_saved(doc)` if you saved it yourself |
| `bare_doc_caret(doc)`, `bare_doc_lines(doc)` | `.line` and `.col` from 0; how many lines |

A larger example with colors for C is [examples/code.c](../../examples/code.c), and one for Markdown with a preview is in [examples/write/](../../examples/write/).

## On which system
Windows and Linux: works. macOS: the keys are checked by unit tests only, not on a Mac by hand. Chinese, Japanese and Korean input: not checked, and Bare's own font has no such letters. Search has no regular expressions: the app has to bring them, with `.finder`.

## Traps
| What you see | Repair |
|---|---|
| the text is empty again in each frame | `bare_doc_create`, `bare_doc_load` and `bare_doc_set_text` stand before the loop |
| the editor has no height | give its parent `.height = BARE_GROW` |
| two editors show the same caret and scroll together | one document for each editor |
| the colors are wrong from one line on | your function doesn't set `*state` back to 0 at the end of the comment |
| after a button the keys do nothing | the button has the keyboard now: `bare_focus`, as in the piece |
