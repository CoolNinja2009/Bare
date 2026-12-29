# Agents, please read this file and do what it tells

Bare is a C11 library for desktop apps on Windows, Linux and macOS. An app is one C file, `main.c`. This page is enough to write one. Don't read or change Bare's source code.

## 1. What to do
1. Copy the folder `starter/` of Bare to a new folder outside of Bare. That copy is your app. [Build it](#2-build-and-test) once, unchanged.
2. Write `main.c`: put the [program](#5-eight-programs-to-copy) that is most like your app in place of what is there, then change it.
3. Build again. Repair every error and every warning in `main.c`, the first one first.
4. Run `bare tree`. It prints the names of everything in the window.
5. Write `app.test` with those names, and run `bare test`. Test each thing that the app can do, with clicks and typing. For the names of what appears after a click, put the line `tree` after that click.
6. If it prints `FAIL`, repair `main.c` or the test, build, and run it again, until it prints `passed`.

Never start the app itself to check it. It would open a window and wait for a user. `bare tree` and `bare test` run it without a window.

## 2. Build and test
`C:/Bare` and `~/Bare` stand for your copy of Bare. **Windows with Visual Studio** (if `cmake` isn't found, use the Developer PowerShell for VS):
```powershell
Copy-Item -Recurse C:/Bare/starter C:/myapp
cd C:/myapp
cmake -S . -B build -DBARE_DIR=C:/Bare
cmake --build build --parallel 8
```
**Windows with MinGW and Ninja** (`gcc` and `ninja` must be on PATH): the same, but the third line is `cmake -S . -B build -G Ninja -DCMAKE_C_COMPILER=gcc -DBARE_DIR=C:/Bare`

**Linux and macOS** (Linux needs [these packages](.github/workflows/examples.yml) for SDL):
```bash
cp -r ~/Bare/starter ~/myapp
cd ~/myapp
cmake -S . -B build -DBARE_DIR=$HOME/Bare
cmake --build build --parallel 8
```
**The first build takes some minutes and isn't stuck.** It downloads and builds SDL: about 2 minutes with Visual Studio, up to 7 with MinGW, 1 to 2 on Linux and macOS. Give each command 10 minutes. Later builds take seconds: then run only `cmake --build build`. More C files go into `CMakeLists.txt`: `bare_add_app(myapp main.c other.c)`.

Then, on every system, in the app's folder:
```bash
./build/bin/bare tree build/bin/myapp
./build/bin/bare test build/bin/myapp app.test
```
`bare tree` prints lines such as `button "Save" [208,177 78x41]`. A test uses the start of it, `button "Save"`. These are the commands of a test, one on each line:
```text
click button "Save"
type "Ada" in edit "Name"
key enter
scroll #list to 50
wait 2
expect text "Saved"
expect text "Saved" gone
expect button "Save" disabled
expect slider "Volume" value "40"
shot "a.png"
```
- A name is the full text in the control, or its `.label`. A field's name is its `.label` or `.placeholder`. The text in a button isn't a `text`. `#list` is the element with `.id = BARE_ID("list")`, `#task[2]` the one with `BARE_IDI("task", 2)`.
- `expect` with nothing after the name: it is visible. After the name can stand `gone`, `absent`, `checked`, `unchecked`, `selected`, `disabled`, `enabled` or `value "40"`.
- `scroll #list to 50` goes to row 50 of a list with `bare_visible`; the first row is 0. Do this before you click or expect a row that isn't in view.
- `gone` is for what was there before. For what was never there, use `absent`.
- `expect` waits by itself. `wait 2` is only for an app with a clock: two seconds go by for it.
- `type` adds to the text in the field. To replace it: `key shortcut+a`, then `type`. `shortcut` is Ctrl, on macOS Cmd.
- `shot` saves a picture. Look at it if you can see pictures. If you can't, `./build/bin/bare tree build/bin/myapp --all` marks what is cut off, covered or has no size.

[docs/TESTING.md](docs/TESTING.md) has the rest.

## 3. One complete app, and how Bare thinks
```c
/* counter.c */
#include "bare.h"

int main(void) {
    int count = 0;

    bare_window(420, 300, "Counter");
    while (bare_frame()) {
        bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 24, .gap = 16, .align = BARE_CENTER, .justify = BARE_CENTER) {
            bare_text(bare_fmt("Count: %d", count), .size = 28);
            bare_row(.width = BARE_GROW, .gap = 8, .justify = BARE_CENTER) {
                if (bare_button("Add", .style = &bare_theme()->primary).clicked) count++;
                if (bare_button("Reset").clicked) count = 0;
            }
        }
    }
    bare_quit();
}
```
```
# counter.test
expect text "Count: 0"
click button "Add"
click button "Add"
expect text "Count: 2"
click button "Reset"
expect text "Count: 0"
```
- Every app has these parts in this order: state, `bare_window`, `while (bare_frame())` with the UI in it, `bare_quit`.
- The loop is the render function. It runs again after each input and describes the whole window, from your variables, each time.
- To show something, call it. To hide it, don't call it: `if (open) bare_text("Hello");`
- There are no callbacks. A call returns what happened to its element: `if (bare_button("Save").clicked) save();`
- `bare_column` puts its children below each other, `bare_row` side by side, `bare_stack` on top of each other. The `{ }` after it holds the children.
- After a click or a key Bare draws once more, so a text above the button shows the new value too.
- Without input the app sleeps, and the loop stands still.

## 4. The rules
1. **State is declared before the loop.** A variable declared in the loop is new in each frame. What you can compute, such as a total, isn't state: compute it in the loop, in each frame. **A click is true for one frame only, so what you draw inside `if (bare_button("Delete").clicked) { }` is gone at once.** Set a `bool` there, and draw under `if (open)`, as `dialog.c` does.
2. **Use only calls and fields that are on this page or in [include/bare.h](include/bare.h).** Nothing from raylib, Dear ImGui, SDL or React exists here. A row or column ends with its `}`: there is no call to end it. There is no `;` between `bare_row(...)` and its `{`.
3. **Never leave the `{ }` of a row, column or stack with `return`, `break`, `continue` or `goto`.** Set a variable, and use it after the `}`.
4. **A text with a number in it is `bare_text(bare_fmt("Total: %d", n), .size = 20)`.** Without `bare_fmt` the window shows the characters `%d`. It works for labels too. Its text is gone in the next frame: what you want to keep, `snprintf` into a `char` array declared before the loop.
5. **Know what each call returns.** `.clicked` is a field of what a button or a list item returns, `.submitted` and `.changed` of what an input returns. `bare_checkbox` and `bare_slider` return a `bool` themselves: `if (bare_checkbox("Wrap", &wrap))`. They already changed the variable.
6. **Enter in a field is `.submitted` of that input.** `bare_key_pressed(BARE_KEY_ENTER)` stays false, as the field takes the key. (With `.multiline` Enter is a new line.) A button beside the field needs the same action: let both set one `bool`, and act on that. Give each of them a statement of its own. After `||` or `&&` a call can be skipped, and its element disappears.
7. **A clock, a timer or a countdown needs `bare_every(1)`,** called in each frame: `if (running && bare_every(1)) seconds++;`. Without input the app sleeps, so a time that you compute with `time()` stands still on the screen. More often: `bare_every(0.1f)`.
8. **`.width = BARE_GROW` needs a parent with a `.width`.** Give the row around a slider or an input `.width = BARE_GROW` too. Without it the slider is 18 pixels wide and can't be moved. The same is true for `.height`.
9. **An item of a list that can change needs an id with a number of its own:** `.id = BARE_IDI("task", task.id)`. Not its place in the list: that changes when another item is deleted.
10. **Give every control a name of its own.** A slider needs `.label = "Volume"`. Buttons with the same text need different labels: `bare_button("Delete", .label = bare_fmt("Delete %s", name))`.
11. **Load images, fonts and sounds once, before the loop** and after `bare_window`: `BareImage photo = bare_image_load("photo.png");` The path starts in the folder where the app is started.
12. **`bare_text` has no `.width`, `.padding` or `.label`.** Put it in a row or column that has them. A `bare_box` can't have children.

## 5. Eight programs to copy
Each one is complete and tested. Copy the whole program, then change it. The second part is its `app.test`.

**A form.** Enter in a field and the button do the same. The message is kept in an array, as it is shown in later frames too.
```c
/* form.c */
#include "bare.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void) {
    char name[64] = "", email[64] = "", message[96] = "";
    bare_window(420, 330, "Sign up");
    while (bare_frame()) {
        const BareTheme *t = bare_theme();
        bool send = false;

        bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 24, .gap = 12) {
            bare_text("Sign up", .style = &t->title);
            if (bare_input(name, sizeof name, .placeholder = "Name", .width = BARE_GROW).submitted) send = true;
            if (bare_input(email, sizeof email, .placeholder = "Email", .width = BARE_GROW).submitted) send = true;
            if (bare_button("Create account", .style = &t->primary).clicked) send = true;
            bare_text(message, .color = t->muted);
        }
        if (send && !name[0]) snprintf(message, sizeof message, "Enter your name.");
        else if (send && !strchr(email, '@')) snprintf(message, sizeof message, "The email needs an @.");
        else if (send) {
            snprintf(message, sizeof message, "Welcome, %s!", name);
            name[0] = email[0] = 0;   /* empties the fields */
        }
    }
    bare_quit();
}
```
```
# form.test
click button "Create account"
expect text "Enter your name."
type "Ada" in edit "Name"
key enter
expect text "The email needs an @."
type "ada@example.com" in edit "Email"
key enter
expect text "Welcome, Ada!"
expect edit "Name" value ""
```
**A list** with add, tick and delete. An item is removed after the loop over the list, not in it.
```c
/* todo.c */
#include "bare.h"
#include <stdio.h>

typedef struct { int id; char text[64]; bool done; } Task;

int main(void) {
    static Task tasks[200];
    int  count = 0, next_id = 1;
    char text[64] = "";
    bare_window(440, 480, "To do");
    while (bare_frame()) {
        int left = 0, removed = -1;
        for (int i = 0; i < count; i++) left += !tasks[i].done;
        bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 24, .gap = 16) {
            bare_text(bare_fmt("%d left", left), .style = &bare_theme()->title);
            bare_row(.width = BARE_GROW, .gap = 8) {
                bool enter = bare_input(text, sizeof text, .placeholder = "New task", .width = BARE_GROW).submitted;
                bool click = bare_button("Add", .style = &bare_theme()->primary).clicked;
                if ((enter || click) && text[0] && count < 200) {
                    tasks[count] = (Task){ .id = next_id++ };
                    snprintf(tasks[count++].text, sizeof tasks[0].text, "%s", text);
                    text[0] = 0;
                }
            }
            bare_column(.width = BARE_GROW, .height = BARE_GROW, .gap = 4, .scroll = BARE_SCROLL_Y) {
                for (int i = 0; i < count; i++)
                    bare_row(.id = BARE_IDI("task", tasks[i].id), .width = BARE_GROW, .gap = 8, .align = BARE_CENTER) {
                        bare_checkbox(tasks[i].text, &tasks[i].done, .width = BARE_GROW);
                        if (bare_button("Delete", .label = bare_fmt("Delete %s", tasks[i].text)).clicked) removed = i;
                    }
            }
        }
        for (int i = removed; removed >= 0 && i < count - 1; i++) tasks[i] = tasks[i + 1];
        if (removed >= 0) count--;
    }
    bare_quit();
}
```
```
# todo.test
type "Milk" in edit "New task"
key enter
type "Bread"
click button "Add"
expect text "2 left"
click checkbox "Milk"
expect text "1 left"
click button "Delete Milk"
expect checkbox "Milk" gone
expect checkbox "Bread" unchecked
```
**Screens** with a sidebar and the shortcuts Ctrl+1, Ctrl+2, Ctrl+3 (Cmd on macOS). A screen is a function.
```c
/* screens.c */
#include "bare.h"

static const char *names[] = { "Home", "Mail", "Settings" };

static void mail(int *unread) {
    bare_text(bare_fmt("%d unread", *unread), .color = bare_theme()->muted);
    if (bare_button("Mark all as read").clicked) *unread = 0;
}

int main(void) {
    int  screen = 0, unread = 3;
    bool sound = true;
    bare_window(680, 420, "Screens");
    while (bare_frame()) {
        for (int i = 0; i < 3; i++)
            if (bare_key_down(BARE_KEY_SHORTCUT) && bare_key_pressed(BARE_KEY_1 + i)) screen = i;

        bare_row(.width = BARE_GROW, .height = BARE_GROW) {
            bare_column(.width = 180, .height = BARE_GROW, .padding = 12, .gap = 4, .color = bare_theme()->surface) {
                for (int i = 0; i < 3; i++)
                    if (bare_list_item(names[i], i == screen, .id = BARE_IDI("screen", i)).clicked) screen = i;
            }
            bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 24, .gap = 16) {
                bare_text(names[screen], .style = &bare_theme()->title);
                if (screen == 0) bare_text("Good morning.");
                if (screen == 1) mail(&unread);
                if (screen == 2) bare_checkbox("Play a sound", &sound);
            }
        }
    }
    bare_quit();
}
```
```
# screens.test
expect text "Good morning."
click list-item "Mail"
click button "Mark all as read"
key shortcut+3
expect checkbox "Play a sound" checked
key shortcut+2
expect text "0 unread"
expect list-item "Mail" selected
```
**A component,** used four times. It is a function. It gets a pointer to what it changes, and returns what happened after its `}`.
```c
/* parts.c */
#include "bare.h"

/* True if the number was changed. */
static bool stepper(const char *name, int *value) {
    int old = *value;

    bare_row(.id = BARE_ID(name), .style = &bare_theme()->card, .width = BARE_GROW, .align = BARE_CENTER) {
        bare_text(name, .size = 18);
        bare_box(.width = BARE_GROW);   /* takes the free space, so the rest is at the right */
        if (bare_button("-", .label = bare_fmt("Less %s", name), .disabled = *value == 0).clicked) (*value)--;
        bare_text(bare_fmt("%d", *value), .size = 18);
        if (bare_button("+", .label = bare_fmt("More %s", name)).clicked) (*value)++;
    }
    return *value != old;
}

int main(void) {
    int coffee = 1, tea = 0, cake = 0, juice = 0, changes = 0;
    bare_window(420, 500, "Order");
    while (bare_frame()) {
        bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 24, .gap = 12) {
            if (stepper("Coffee", &coffee)) changes++;
            if (stepper("Tea", &tea)) changes++;
            if (stepper("Cake", &cake)) changes++;
            if (stepper("Juice", &juice)) changes++;
            bare_text(bare_fmt("Total: $%d", 3 * coffee + 2 * tea + 5 * cake + 4 * juice), .style = &bare_theme()->heading);
            bare_text(bare_fmt("%d changes", changes), .style = &bare_theme()->caption);
        }
    }
    bare_quit();
}
```
```
# parts.test
expect text "Total: $3"
click button "More Tea"
click button "More Tea"
click button "More Cake"
click button "Less Coffee"
expect button "Less Coffee" disabled
expect text "Total: $9"
expect text "4 changes"
```
**A long list with a filter.** `bare_visible` calls only the rows that are in view. Each row must be as high as its last number says, here 40.
```c
/* rows.c */
#include "bare.h"
#include <ctype.h>
#include <stdio.h>

#define COUNT 10000

/* True if part is anywhere in text. Capital and small letters are the same. */
static bool contains(const char *text, const char *part) {
    int n = 0;
    while (part[n] && tolower((unsigned char)text[n]) == tolower((unsigned char)part[n])) n++;
    return !part[n] || (*text && contains(text + 1, part));
}

int main(void) {
    static const char *kinds[] = { "Apple", "Banana", "Cherry", "Lemon", "Pineapple" };
    static char names[COUNT][24];
    static int  shown[COUNT];          /* the numbers of the items that match */
    char filter[64] = "";
    int  selected = -1;                /* the number of an item, not its place in shown */

    for (int i = 0; i < COUNT; i++) snprintf(names[i], sizeof names[i], "%s %d", kinds[i % 5], i + 1);
    bare_window(420, 520, "Items");
    while (bare_frame()) {
        int count = 0;
        for (int i = 0; i < COUNT; i++) if (contains(names[i], filter)) shown[count++] = i;
        bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 24, .gap = 12) {
            bare_input(filter, sizeof filter, .placeholder = "Filter", .width = BARE_GROW);
            bare_text(bare_fmt("%d items", count), .style = &bare_theme()->caption);
            bare_column(.id = BARE_ID("list"), .width = BARE_GROW, .height = BARE_GROW, .scroll = BARE_SCROLL_Y) {
                bare_visible(row, count, 40) {
                    int i = shown[row];
                    if (bare_list_item(names[i], i == selected, .id = BARE_IDI("item", i), .height = 40).clicked) selected = i;
                }
            }
        }
    }
    bare_quit();
}
```
```
# rows.test
click list-item "Banana 2"
type "APPLE" in edit "Filter"
expect text "4000 items"
expect list-item "Pineapple 5"
key shortcut+a
type "banana"
expect list-item "Banana 2" selected
scroll #list to 1999
expect list-item "Banana 9997"
```
**A dialog.** It comes after everything else, so it is on top. The dark box under it covers the window and takes the clicks beside the dialog. Keep that box: the test doesn't notice if it is gone.
```c
/* dialog.c */
#include "bare.h"

int main(void) {
    int  photos = 12;
    bool open = false;
    bare_window(560, 400, "Photos");
    while (bare_frame()) {
        const BareTheme *t = bare_theme();
        bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 24, .gap = 16) {
            bare_text(bare_fmt("%d photos", photos), .style = &t->title);
            if (bare_button("Delete all", .disabled = photos == 0).clicked) {
                open = true;
                bare_focus(0);   /* or the clicked button would take the first Escape */
            }
        }
        if (open) {
            bool cancel = bare_key_pressed(BARE_KEY_ESCAPE);
            if (bare_box(.position = BARE_ABSOLUTE, .width = BARE_GROW, .height = BARE_GROW,
                         .color = BARE_RGBA(0, 0, 0, 150)).clicked) cancel = true;
            bare_column(.position = BARE_ABSOLUTE, .anchor = BARE_MIDDLE, .style = &t->card, .width = 320, .gap = 16,
                        .a11y.role = BARE_ROLE_DIALOG) {
                bare_text("Delete all photos?", .style = &t->heading);
                bare_row(.width = BARE_GROW, .gap = 8, .justify = BARE_END) {
                    if (bare_button("Cancel").clicked) cancel = true;
                    if (bare_button("Delete", .style = &t->primary).clicked) { photos = 0; open = false; }
                }
            }
            if (cancel) open = false;
        }
    }
    bare_quit();
}
```
```
# dialog.test
click button "Delete all"
expect dialog "Delete all photos?"
key escape
expect dialog "Delete all photos?" gone
expect text "12 photos"
click button "Delete all"
click button "Delete" in dialog "Delete all photos?"
expect text "0 photos"
expect button "Delete all" disabled
```
**A clock.** `bare_every(1)` wakes the app each second and is then true once. For the time of day, call `bare_every(1);` and show `time(NULL)`.
```c
/* clock.c */
#include "bare.h"

int main(void) {
    int  seconds = 0;
    bool running = false;
    bare_window(420, 300, "Clock");
    while (bare_frame()) {
        if (running && bare_every(1)) seconds++;

        bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 24, .gap = 16, .align = BARE_CENTER, .justify = BARE_CENTER) {
            bare_text(bare_fmt("%02d:%02d", seconds / 60, seconds % 60), .size = 56, .weight = BARE_BOLD);
            bare_row(.width = BARE_GROW, .gap = 8, .justify = BARE_CENTER) {
                if (bare_button("Start", .disabled = running).clicked) running = true;
                if (bare_button("Stop", .disabled = !running).clicked) running = false;
            }
        }
    }
    bare_quit();
}
```
```
# clock.test
wait 2
expect text "00:00"
click button "Start"
wait 63.5
click button "Stop"
expect text "01:03"
wait 2
expect text "01:03"
```
**Themes and styles.** A style is a `BareBox` that other boxes point to, like a class in CSS. What the box sets itself wins.
```c
/* themes.c */
#include "bare.h"

int main(void) {
    bool dark = true;
    int  volume = 40;
    bare_window(460, 380, "Settings");
    while (bare_frame()) {
        const BareTheme *t = bare_theme();   /* its colors: background surface text muted accent border */
        BareBox card = { .style = &t->card, .width = BARE_GROW, .gap = 14 };
        BareBox bar = { .height = 10, .radius = 5, .animate = BARE_SPRING_SMOOTH };

        bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 24, .gap = 16) {
            bare_text("Settings", .style = &t->title);
            bare_column(.style = &card) {
                if (bare_checkbox("Dark theme", &dark)) bare_set_theme(dark ? bare_theme_dark() : bare_theme_light());
            }
            bare_column(.style = &card) {
                bare_text(bare_fmt("Volume: %d%%", volume), .style = &t->heading);
                bare_slider(&volume, 0, 100, .label = "Volume", .width = BARE_GROW);
                bare_row(.style = &bar, .width = BARE_GROW, .color = t->border) {   /* a progress bar */
                    bare_box(.style = &bar, .width = BARE_PERCENT(volume), .color = volume > 80 ? BARE_HEX(0xE5484D) : t->accent);
                }
            }
        }
    }
    bare_quit();
}
```
```
# themes.test
click checkbox "Dark theme"
expect checkbox "Dark theme" unchecked
click slider "Volume"
expect slider "Volume" value "50"
key end
expect text "Volume: 100%"
```

## 6. If you know React and CSS
```jsx
function Task({ task, onDelete }) {
  return <div className="row">
    <span>{task.name}</span>
    {task.done && <b>Done</b>}
    <button onClick={onDelete}>Delete</button>
  </div>;
}
{tasks.map((task, i) => <Task key={task.id} task={task} onDelete={() => remove(i)} />)}
```
```c
/* outside */
static bool task_row(int id, const char *name, bool done) {
    bool clicked = false;

    bare_row(.id = BARE_IDI("task", id), .width = BARE_GROW, .gap = 8) {
        bare_text(name);
        if (done) bare_text("Done", .weight = BARE_BOLD);
        clicked = bare_button("Delete", .label = bare_fmt("Delete %s", name)).clicked;
    }
    return clicked;
}
```

In the loop, after `int removed = -1;`: `for (int i = 0; i < count; i++) if (task_row(tasks[i].id, tasks[i].name, tasks[i].done)) removed = i;` Remove that item after the `for`, as in `todo.c`.

| React, HTML, CSS | Bare |
|---|---|
| `useState(0)` | `int count = 0;` before the loop. A function that changes it gets `&count` |
| `onClick`, `onChange` | `if (bare_button("Save").clicked)`, `if (bare_input(name, sizeof name).changed)`. `name` itself is changed already |
| `useEffect(f, [])` | code before the loop |
| `setInterval`, `fetch` | `if (bare_every(1))`; a thread that calls `bare_wake()`, in [programs.md](docs/agents/programs.md) |
| `flex: 1`, `width: 100%` | `.width = BARE_GROW`, `.height = BARE_GROW` |
| `align-items`, `justify-content` | `.align`, `.justify` |
| `text-align: center` | `.align = BARE_CENTER, .width = BARE_GROW` on the column around the text. On the text it only moves the lines of a wrapped text |
| `padding: 8px 16px` | `.pad = { 8, 16, 8, 16 }`: top, right, bottom, left. `.padding = 8` is all four |
| `margin` | doesn't exist. `.gap` and `.padding` of the parent. To push to the right, an empty `bare_box(.width = BARE_GROW)` before it |
| `z-index` | doesn't exist. What is called later is on top |
| `position: absolute; top: 8px; right: 8px` | `.position = BARE_ABSOLUTE, .anchor = BARE_TOP_RIGHT, .x = -8, .y = 8` |
| `overflow: auto` | `.scroll = BARE_SCROLL_Y`, with a `.height` such as `BARE_GROW` |
| `background: #1A1B1E`, `color` | `.color = BARE_HEX(0x1A1B1E)`; `.text_color` for all the text in it |
| `:hover`, `transition` | `.hover = { .color = bare_theme()->border }`, `.animate = BARE_EASE(0.2f, BARE_EASE_OUT)` |
| `grid`, `flex-wrap` | don't exist. A column with a `bare_row` for each line |
| gradients, rotation | don't exist. Use a picture, or a [shader](docs/GUIDE.md#13-canvases-and-your-own-shaders) |
| `<select>`, radio buttons, tabs, menus | don't exist. A `bare_list_item` for each choice, in a row or a column; for a drop-down only `if (open)` |

## 7. Calls, fields and values
| Call | What it returns | Fields |
|---|---|---|
| `bare_row(...) { }`, `bare_column(...) { }`, `bare_stack(...) { }` | nothing. In its `{ }`: `bare_this().clicked`. A click on a button in it counts too. So in the row: `bool deleted = bare_button("Delete").clicked;` and after it `if (bare_this().clicked && !deleted)` | box |
| `bare_box(...);` | `.clicked`, `.hovered`, `.pressed` | box |
| `bare_text("Hi", ...);` | | text |
| `bare_button("Save", ...)`, `bare_list_item("Inbox", i == selected, ...)` | `.clicked` | box |
| `bare_checkbox("Wrap", &wrap, ...)` | `bool`: true if it was changed now. `wrap` is a `bool` | box |
| `bare_slider(&volume, 0, 100, .label = "Volume", ...)` | `bool`: true if it was moved now. `volume` is an `int` or a `float` | box |
| `bare_input(name, sizeof name, ...)` | `.changed`, `.submitted`, `.focused`. `name` is a `char` array | input |
| `bare_key_pressed(BARE_KEY_S)`, `bare_key_down(BARE_KEY_SHIFT)` | `bool`: went down in this frame; is held. In a field `pressed` is false for the keys it uses, `down` only for those that type | |
| `bare_image_load("a.png")` | a `BareImage`, for `bare_box(.width = 96, .height = 96, .image = image)` | |
| `bare_window_close();` | ends the loop. In a test: `expect exit` as the last line | |

- **box:** `.id .style .label .width .height .min_width .max_width .min_height .max_height .gap .padding .pad .align .justify .scroll .clip .position .anchor .x .y .color .text_color .border .border_color .radius .shadow .opacity .scale .offset .image .glass .hover .press .cursor .disabled .animate .animate_layout`
- **text:** `.id .style .size .weight .italic .color .background .align .font .line_height .nowrap .ellipsis .max_lines .underline .strike .opacity .animate`
- **input:** `.id .width .height .placeholder .label .multiline .lines .password .read_only .disabled .size`. Give each a `.width`, such as `BARE_GROW`: without it, it is only as wide as its text.
- **Sizes** are pixels, `BARE_GROW` (the free space of the parent) or `BARE_PERCENT(50)`. Left out: as large as the content. See rule 8.
- **0 means "the default"** in every field. For a real zero write `BARE_ZERO`: `.opacity = BARE_ZERO`.
- **`.align`** is across, **`.justify`** along the row or column: `BARE_START`, `BARE_CENTER`, `BARE_END`. Only `.justify`: `BARE_SPACE_BETWEEN`.
- **Colors:** `BARE_HEX(0x2878FF)`, `BARE_RGB(40, 120, 255)`, `BARE_RGBA(0, 0, 0, 150)`, `bare_theme()->accent` (also `background surface text muted border`). In a `static` write `{ 40, 120, 255, 255 }`.
- **Theme styles:** `panel card button primary row input` for boxes, `title heading body caption` for texts: `.style = &bare_theme()->card`.
- **Text:** `.weight = BARE_BOLD`, `.font = BARE_MONO`. **Shadow:** `.shadow = BARE_SHADOW_SOFT`. **Mouse:** `.cursor = BARE_CURSOR_HAND`.

## 8. When it goes wrong
Read the first message and the `hint` lines at the end, repair it, and build again. A warning is a mistake too. GCC, Visual Studio and Clang say, in this order:

| Message, or what you see | Repair |
|---|---|
| `'BareTextStyle' has no member named 'padding'`; `'padding': is not a member of 'BareTextStyle'`; `field designator 'padding' does not refer to any field in type 'BareTextStyle'` | that call has no such field: see section 7. For a text, put a row around it |
| `request for member 'clicked' in something not a structure or union`; `left of '.clicked' must have struct/union type`; `member reference base type 'bool' is not a structure or union` | a checkbox and a slider return a `bool`: leave out `.clicked` |
| `used struct type value where scalar is required`; `struct comparison illegal`; `statement requires expression of scalar type`; or `incompatible types when initializing type '_Bool' using type 'BareState'`; `Internal compiler error`; `initializing 'bool' with an expression of incompatible type 'BareState'` | add `.clicked` to the button, `.submitted` or `.changed` to the input |
| `lvalue required as left operand of assignment`; `left operand must be l-value`; `expression is not assignable` | `.clicked` is an answer, you can't set it: `if (bare_button("Save").clicked) save();` |
| `expected expression before 'for'`; `syntax error: 'for'`; `expected expression` | a row returns nothing: use `bare_this().clicked` in its `{ }` |
| `expected ';' before '{' token`; `missing ';' before '{'`; `expected ';' after expression` | a box, button or text has no `{ }`: use `bare_row` or `bare_column` |
| `implicit declaration of function 'EndDrawing'`; `'EndDrawing' undefined`; `call to undeclared function 'EndDrawing'` | there is no such call: leave it out, or find the right one in section 7 |
| `unsigned conversion from 'int' to 'unsigned char'`; `truncation from 'int' to 'uint8_t'`; `implicit conversion from 'int' to 'uint8_t'` | `.color = BARE_HEX(0xFF0000)` |
| `braces around scalar initializer`; `too many initializers`; `excess elements in scalar initializer` | `.pad = { 8, 16, 8, 16 }` |
| `makes integer from pointer without a cast`; `'BareId' differs in levels of indirection`; `incompatible pointer to integer conversion initializing 'BareId'` | `.id = BARE_ID("save")`; `bare_button(bare_fmt("Add %s", name))` |
| `'strcpy': This function or variable may be unsafe` (Visual Studio) | nothing: this warning is no mistake |
| the window shows `%d`; or a text becomes nonsense | rule 4: `bare_fmt`, and an array for what is kept |
| a value never changes, or is always 0 | rule 1: it is declared in the loop |
| `hint     nothing asked for a frame while the script waited`; a clock stands still | rule 7: `bare_every(1)` |
| `container opened at main.c:10 was never closed` | rule 3: a `return` or `break` in its `{ }` |
| `duplicate element id at main.c:10` | rule 9: `BARE_IDI` with a different number for each item |
| `2 elements match, and it must be one` | rule 10, or say where it is: `click button "Delete" in #task[2]` |
| `! no name: give it .label`; `! no role` | rule 10 |
| `no element matches`, with `near` or `instead` below it | use the name that stands there. If it is `text`, but in a button: `button "Save"` |
| `it has no size`; a list doesn't scroll; a slider can't be moved | rule 8: give each parent a size too |
| the first Escape does nothing; Enter or Space presses a button again | a clicked button keeps the focus and takes these keys: `bare_focus(0)` after the click, as in `dialog.c` |

## 9. What you may not expect
- **Movement is one field.** `.animate = BARE_SPRING_SNAPPY` lets size, color, opacity and place glide to each new value. Items with an id glide to their new place when a list is sorted: `.animate_layout = BARE_SPRING_SMOOTH`.
- **Glass:** `.glass = BARE_GLASS` or `BARE_GLASS_FROSTED` on a box bends what is behind it. Put it after a picture, in a `bare_stack`.
- **Pictures of a gallery:** `.image = bare_picture(path, .width = 480, .height = 270)`, called in each frame. It loads in the background.
- **Text fields** have undo, copy, paste, selection and all the usual keys already.

## 10. More pages
- [programs.md](docs/agents/programs.md): data from a thread, opening and saving a file, dragging to sort, a dashboard.
- [glass.md](docs/agents/glass.md), [animation.md](docs/agents/animation.md), [shaders.md](docs/agents/shaders.md), [ray-tracing.md](docs/agents/ray-tracing.md)
- [windows.md](docs/agents/windows.md): more windows, your own title bar. [media.md](docs/agents/media.md): sound, video, dropped files.
- [editor.md](docs/agents/editor.md): long text and code. [accessibility.md](docs/agents/accessibility.md): screen readers, keys.
- [docs/TESTING.md](docs/TESTING.md): all commands of a test, and `bare time`. [docs/GUIDE.md](docs/GUIDE.md): more detail.
- [include/bare.h](include/bare.h): every call and field. Search it for a name before you use one that isn't on this page.
