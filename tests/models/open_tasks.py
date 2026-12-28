"""Six small apps for apps.py. The guide for agents may be measured with these as often as its writer likes.

Its programs for a clock and for themes are close to stopwatch and volume, so these numbers favour the guide. Only those of the held-back
tasks are a fair comparison with README.md.

TASKS: (name, text, script, solutions, broken)

- text: all that a model is told. It names every label and text that the script looks for, and says what each action does.
- script: for `bare test`. It uses the app as a person would and checks after each step. A model never sees it. With a clock there are two.
  The second is for an app that draws all the time, which is allowed: `bare test` lets 5 seconds pass before each command there.
- solutions: right programs, built in different ways, so that the script doesn't ask for more than the text does.
- broken: (what is wrong, (old, new), ...), mistakes that a weak model makes, as replacements in the first solution."""

TASKS = [
("volume", """A volume control. A slider goes from 0 to 100 and starts at 40. "Volume" is the slider's own label, the name that a screen reader
says for it. A text shows the slider's value as a whole number, "Volume: 40" at the start, and follows it when it moves.
A click on the button "Mute" sets the slider to 0, so that the text is "Volume: 0". The slider can be moved again after that.""",
"""expect slider "Volume" value "40"
expect text "Volume: 40"
click slider "Volume"
expect text "Volume: 50"
click button "Mute"
expect text "Volume: 0"
expect slider "Volume" value "0"
click slider "Volume"
expect text "Volume: 50"
expect slider "Volume" value "50"
""",
[r'''#include "bare.h"

int main(void) {
    float volume = 40;

    bare_window(420, 300, "Volume");
    while (bare_frame()) {
        bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 24, .gap = 16) {
            bare_slider(&volume, 0, 100, .label = "Volume", .width = 300);
            bare_text(bare_fmt("Volume: %.0f", volume));
            if (bare_button("Mute").clicked) volume = 0;
        }
    }
    bare_quit();
    return 0;
}
''', r'''#include <stdio.h>
#include "bare.h"

static int level = 40;

static void frame(void *user) {
    char line[32];
    (void)user;
    bare_row(.width = BARE_GROW, .height = BARE_GROW, .align = BARE_CENTER, .justify = BARE_CENTER, .gap = 12) {
        BareState mute = bare_button("Mute");
        bare_column(.gap = 6, .padding = 20, .radius = 12, .color = BARE_RGB(50, 54, 70)) {
            bare_text("Sound", .size = 24, .weight = BARE_BOLD);
            bare_slider(&level, 0, 100, .width = 237, .a11y.label = "Volume");
            if (mute.clicked) level = 0;
            snprintf(line, sizeof line, "Volume: %d", level);
            bare_text(line);
        }
    }
}

int main(void) {
    if (!bare_window(700, 420, "Mixer")) return 1;
    bare_run(frame, NULL);
    bare_quit();
    return 0;
}
'''],
[("the volume starts over in every frame",
  ("    float volume = 40;\n", ""), ("    while (bare_frame()) {\n", "    while (bare_frame()) {\n        float volume = 40;\n")),
 ("Mute does nothing", ("volume = 0;", "{ }")),
 ("the text doesn't follow the slider", ('bare_fmt("Volume: %.0f", volume)', '"Volume: 40"'))]),

("confirm", """An app that asks before it deletes. At the start it shows the text "Report.txt" and the button "Delete", and nothing else that is
named here.
A click on "Delete" shows the question "Are you sure?" as a text, with the buttons "Yes" and "No". "Report.txt" stays for now.
"No" takes the question and its two buttons away, and all is as it was at the start: "Delete" asks again.
"Yes" takes the question and its two buttons away too, and also "Report.txt" and "Delete". Then the text "Deleted" is there.""",
"""expect text "Report.txt"
expect text "Are you sure?" absent
expect button "Yes" absent
expect text "Deleted" absent
click button "Delete"
expect text "Are you sure?"
expect button "Yes"
expect text "Report.txt" count 1
click button "No"
expect text "Are you sure?" gone
expect button "No" gone
expect button "Yes" gone
expect text "Report.txt"
expect text "Deleted" absent
click button "Delete"
expect text "Are you sure?"
click button "Yes"
expect text "Deleted"
expect text "Report.txt" gone
expect text "Are you sure?" gone
expect button "Yes" gone
expect button "Delete" gone
""",
[r'''#include "bare.h"

int main(void) {
    bool asking = false, deleted = false;

    bare_window(420, 300, "Files");
    while (bare_frame()) {
        bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 24, .gap = 16) {
            if (deleted) {
                bare_text("Deleted");
            } else {
                bare_text("Report.txt");
                if (bare_button("Delete").clicked) asking = true;
            }
            if (asking) {
                bare_text("Are you sure?");
                bare_row(.gap = 8) {
                    if (bare_button("Yes").clicked) { deleted = true; asking = false; }
                    if (bare_button("No").clicked) asking = false;
                }
            }
        }
    }
    bare_quit();
    return 0;
}
''', r'''#include "bare.h"

typedef enum { SHOWN, ASKED, GONE } Step;

int main(void) {
    Step step = SHOWN;
    const BareTheme *theme;

    bare_window(640, 480, "Delete a file");
    while (bare_frame()) {
        theme = bare_theme();
        bare_stack(.width = BARE_GROW, .height = BARE_GROW, .align = BARE_CENTER, .justify = BARE_CENTER) {
            bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 30, .gap = 10) {
                bare_text("Files", .size = 26);
                if (step != GONE) {
                    bare_row(.gap = 20, .align = BARE_CENTER) {
                        bare_text("Report.txt");
                        if (bare_button("Delete", .disabled = step == ASKED).clicked) step = ASKED;
                    }
                } else bare_text("Deleted");
            }
            if (step == ASKED) {
                bare_column(.padding = 24, .gap = 12, .style = &theme->card) {
                    bare_text("Are you sure?", .weight = BARE_BOLD);
                    BareState no = bare_button("No");
                    BareState yes = bare_button("Yes", .style = &theme->primary);
                    if (no.clicked) step = SHOWN;
                    if (yes.clicked) step = GONE;
                }
            }
        }
    }
    bare_quit();
    return 0;
}
''', r'''#include "bare.h"

int main(void) {
    bool asking = false, there = true;

    bare_window(420, 300, "Files");
    while (bare_frame()) {
        bare_stack(.width = BARE_GROW, .height = BARE_GROW, .align = BARE_CENTER, .justify = BARE_CENTER) {
            bare_column(.gap = 16, .align = BARE_CENTER) {
                bare_text(there ? "Report.txt" : "Deleted");
                if (there && bare_button("Delete").clicked) asking = true;
            }
            if (asking) {       /* it covers all of the rest */
                bare_column(.width = 360, .height = 240, .padding = 24, .gap = 12, .color = BARE_RGB(40, 44, 56)) {
                    bare_text("Are you sure?");
                    if (bare_button("Yes").clicked) there = asking = false;
                    if (bare_button("No").clicked) asking = false;
                }
            }
        }
    }
    bare_quit();
    return 0;
}
'''],
[("Delete doesn't ask", ("asking = true;", "deleted = true;")),
 ("the question is there only in the frame of the click",
  ("    bool asking = false, deleted = false;\n", "    bool deleted = false;\n"),
  ("    while (bare_frame()) {\n", "    while (bare_frame()) {\n        bool asking = false;\n")),
 ("No deletes too", ('"No").clicked) asking = false;', '"No").clicked) { deleted = true; asking = false; }')),
 ("the question stays after Yes", ("deleted = true; asking = false;", "deleted = true;"))]),

("search", """A list of fruits that can be searched. The five fruits are "Apple", "Banana", "Cherry", "Mango" and "Orange", each a text of
its own, one below the other. Above them is a text field, empty at the start. "Search" is the field's own label, the name that a screen
reader says for it. While something is in the field, only the fruits whose name contains it are shown, wherever in the name it is. Capital
and small letters count as the same. While the field is empty, all five are shown.
A text says how many are shown: "5 of 5" at the start, "3 of 5" when three are shown, and "0 of 5" when none is.""",
"""expect text "Apple"
expect text "Orange"
expect text "5 of 5"
type "AN" in edit "Search"
expect text "3 of 5"
expect text "Apple" gone
expect text "Cherry" gone
expect text "Banana"
expect text "Mango"
expect text "Orange"
click edit "Search"
key shortcut+a
type "cher"
expect text "1 of 5"
expect text "Cherry"
expect text "Banana" gone
type "x"
expect text "0 of 5"
expect text "Cherry" gone
key shortcut+a
key delete
expect text "5 of 5"
expect text "Apple"
expect text "Banana"
expect text "Cherry"
expect text "Mango"
expect text "Orange"
""",
[r'''#include "bare.h"
#include <ctype.h>
#include <string.h>

static const char *fruits[] = { "Apple", "Banana", "Cherry", "Mango", "Orange" };

static void lower(char *to, const char *from) {
    while (*from) *to++ = (char)tolower((unsigned char)*from++);
    *to = 0;
}

int main(void) {
    char search[64] = "";

    bare_window(420, 400, "Fruits");
    while (bare_frame()) {
        bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 24, .gap = 12) {
            bare_input(search, sizeof search, .label = "Search", .width = 240);
            char wanted[64], name[64];
            int shown = 0;
            lower(wanted, search);
            for (int i = 0; i < 5; i++) {
                lower(name, fruits[i]);
                if (!strstr(name, wanted)) continue;
                bare_text(fruits[i]);
                shown++;
            }
            bare_text(bare_fmt("%d of 5", shown));
        }
    }
    bare_quit();
    return 0;
}
''', r'''#include "bare.h"
#include <ctype.h>
#include <stdio.h>

typedef struct { const char *name; } Fruit;
static Fruit fruits[5] = { { "Apple" }, { "Banana" }, { "Cherry" }, { "Mango" }, { "Orange" } };
static char query[128];

static bool matches(const char *text, const char *part) {
    if (!*part) return true;
    for (; *text; text++) {
        int i = 0;
        while (part[i] && toupper((unsigned char)text[i]) == toupper((unsigned char)part[i])) i++;
        if (!part[i]) return true;
    }
    return false;
}

int main(void) {
    bare_window(800, 600, "Fruit finder");
    while (bare_frame()) {
        int count = 0;
        char line[16];
        for (int i = 0; i < 5; i++) count += matches(fruits[i].name, query);
        snprintf(line, sizeof line, "%d of %d", count, 5);
        bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 40, .gap = 20) {
            bare_text("Fruit finder", .size = 30);
            bare_row(.gap = 10, .align = BARE_CENTER) {
                bare_input(query, sizeof query, .placeholder = "Search", .width = 300);
                bare_text(line);
            }
            bare_column(.id = BARE_ID("list"), .height = BARE_GROW, .width = BARE_GROW, .scroll = BARE_SCROLL_Y, .gap = 8) {
                for (int i = 0; i < 5; i++)
                    if (matches(fruits[i].name, query))
                        bare_row(.id = BARE_IDI("fruit", i), .padding = 8, .radius = 8, .color = BARE_RGB(60, 60, 80))
                            bare_text(fruits[i].name);
            }
        }
    }
    bare_quit();
    return 0;
}
'''],
[("capital letters count", ("lower(wanted, search);", "strcpy(wanted, search);")),
 ("only the start of a name counts", ("!strstr(name, wanted)", "strncmp(name, wanted, strlen(wanted))")),
 ("the count is always 5", ('bare_fmt("%d of 5", shown)', '"5 of 5"')),
 ("what is typed is lost in every frame",
  ('    char search[64] = "";\n', ""), ("    while (bare_frame()) {\n", '    while (bare_frame()) {\n        char search[64] = "";\n'))]),

("counters", """Two counters with a total. One is for apples and one for pears.
The counter for apples is a text, "Apples: 0" at the start, and the buttons "Add Apples" and "Remove Apples".
The counter for pears is a text, "Pears: 0" at the start, and the buttons "Add Pears" and "Remove Pears".
Each click on an Add button makes that counter one higher, and each click on a Remove button makes it one lower, but never lower than 0.
No button is ever disabled. A text shows the sum of both, "Total: 0" at the start.""",
"""expect text "Apples: 0"
expect text "Pears: 0"
expect text "Total: 0"
click button "Add Apples"
click button "Add Apples"
expect text "Apples: 2"
expect text "Pears: 0"
expect text "Total: 2"
click button "Add Pears"
expect text "Pears: 1"
expect text "Apples: 2"
expect text "Total: 3"
click button "Remove Apples"
expect text "Apples: 1"
expect text "Pears: 1"
expect text "Total: 2"
click button "Remove Pears"
click button "Remove Pears"
expect text "Pears: 0"
expect text "Apples: 1"
expect text "Total: 1"
click button "Add Pears"
expect text "Pears: 1"
expect text "Total: 2"
""",
[r'''#include "bare.h"

static void counter(const char *name, int *count) {
    bare_row(.gap = 8, .align = BARE_CENTER) {
        bare_text(bare_fmt("%s: %d", name, *count));
        if (bare_button(bare_fmt("Add %s", name)).clicked) (*count)++;
        if (bare_button(bare_fmt("Remove %s", name)).clicked && *count > 0) (*count)--;
    }
}

int main(void) {
    int apples = 0, pears = 0;

    bare_window(480, 300, "Counters");
    while (bare_frame()) {
        bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 24, .gap = 16) {
            counter("Apples", &apples);
            counter("Pears", &pears);
            bare_text(bare_fmt("Total: %d", apples + pears));
        }
    }
    bare_quit();
    return 0;
}
''', r'''#include "bare.h"
#include <stdio.h>

typedef struct Counter { const char *name; int count; } Counter;

static int counter(int i, Counter *c) {
    char text[64], add[64], less[64];
    snprintf(text, sizeof text, "%s: %d", c->name, c->count);
    snprintf(add, sizeof add, "Add %s", c->name);
    snprintf(less, sizeof less, "Remove %s", c->name);
    bare_column(.id = BARE_IDI("counter", i), .gap = 6, .padding = 16, .radius = 12, .color = BARE_RGB(44, 48, 60)) {
        bare_text(text, .size = 20);
        if (bare_button(less).clicked && c->count) c->count -= 1;
        if (bare_button(add).clicked) c->count += 1;
    }
    return c->count;
}

int main(void) {
    static Counter all[2] = { { "Apples", 0 }, { "Pears", 0 } };
    bare_window(700, 400, "Fruit");
    while (bare_frame()) {
        bare_column(.padding = 20, .gap = 20) {
            bare_text(bare_fmt("Total: %d", all[0].count + all[1].count), .weight = BARE_BOLD);
            bare_row(.gap = 20) for (int i = 0; i < 2; i++) counter(i, &all[i]);
        }
    }
    bare_quit();
    return 0;
}
'''],
[("both counters are one", ("static void counter(const char *name, int *count) {\n",
                              "static void counter(const char *name, int *unused) {\n    static int here;\n    int *count = &here;\n    (void)unused;\n")),
 ("the total is worked out once, before the loop", ("    int apples = 0, pears = 0;\n", "    int apples = 0, pears = 0, total = apples + pears;\n"),
  ('"Total: %d", apples + pears', '"Total: %d", total')),
 ("a counter goes below 0", (" && *count > 0", ""))]),

("celsius", """A converter from Celsius to Fahrenheit (multiply by 9, divide by 5, add 32). There is a text field, empty at the
start, and a button "Convert". "Celsius" is the field's own label, the name that a screen reader says for it. The number in the field can
have decimals and can be negative. A click on "Convert" shows the result as a text, with one decimal and the letter F: for 100 it is
"212.0 F". The Enter key in the field does the same as the button. The result changes only then, not while something is typed.
Before the first conversion no result is shown.""",
"""expect text "212.0 F" absent
type "100" in edit "Celsius"
expect text "212.0 F" absent
click button "Convert"
expect text "212.0 F"
click edit "Celsius"
key shortcut+a
type "-40"
expect text "212.0 F"
key enter
expect text "-40.0 F"
expect text "212.0 F" gone
click edit "Celsius"
key shortcut+a
type "37.5"
click button "Convert"
expect text "99.5 F"
""",
[r'''#include "bare.h"
#include <stdlib.h>

int main(void) {
    char celsius[32] = "";
    double result = 0;
    bool shown = false;

    bare_window(420, 300, "Celsius to Fahrenheit");
    while (bare_frame()) {
        bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 24, .gap = 16) {
            BareState field = bare_input(celsius, sizeof celsius, .label = "Celsius", .width = 200);
            BareState button = bare_button("Convert");
            if (button.clicked || field.submitted) {
                result = atof(celsius) * 9 / 5 + 32;
                shown = true;
            }
            if (shown) bare_text(bare_fmt("%.1f F", result));
        }
    }
    bare_quit();
    return 0;
}
''', r'''#include "bare.h"
#include <stdio.h>
#include <string.h>

static char input[64], output[64];

static void convert(void) {
    float c;
    if (sscanf(input, "%f", &c) == 1) snprintf(output, sizeof output, "%.1f F", c * 1.8f + 32);
    else strcpy(output, "Not a number");
}

int main(void) {
    bare_window(600, 200, "Converter");
    while (bare_frame()) {
        bare_column(.padding = 32, .gap = 8) {
            bare_text(output[0] ? output : "Type a temperature", .size = 28);
            bare_row(.gap = 8, .align = BARE_CENTER) {
                bare_text("Celsius");
                if (bare_input(input, sizeof input, .placeholder = "Celsius", .width = 160).submitted) convert();
                if (bare_button("Convert", .style = &bare_theme()->primary).clicked) convert();
            }
        }
    }
    bare_quit();
    return 0;
}
'''],
[("Enter does nothing", ("button.clicked || field.submitted", "button.clicked")),
 ("the result follows the typing", ("button.clicked || field.submitted", "celsius[0] || button.clicked || field.submitted")),
 ("decimals are lost", ("atof(celsius)", "atoi(celsius)")),
 ("9 / 5 is 1", ("atof(celsius) * 9 / 5", "atof(celsius) * (9 / 5)"))]),

("stopwatch", """A stopwatch. A text shows whole seconds, "Time: 0 s" at the start. There are three buttons, "Start", "Stop" and "Reset".
"Start" makes it count by itself, without the mouse or the keyboard being touched: one second after the click the text is "Time: 1 s", two
seconds after the click it is "Time: 2 s", and so on. A part of a second isn't shown or rounded up.
"Stop" holds it: the text stays as it is. "Start" goes on from there.
"Reset" sets the text to "Time: 0 s" and stops the counting, until "Start" is clicked again.""",
# nothing touches the app before "1 s" and "2 s": it has to wake by itself. A wait would draw a frame at its end.
# After Reset there is such a wait: a clock with bare_wake_in(1) then shows "1 s" up to 0.6 s late, so the wait after that is short
("""expect text "Time: 0 s"
wait 2
expect text "Time: 0 s"
click button "Start"
expect text "Time: 1 s"
expect text "Time: 2 s"
wait 1.2
expect text "Time: 3 s"
click button "Stop"
wait 3
expect text "Time: 3 s"
click button "Start"
wait 1.2
expect text "Time: 1 s" absent
expect text "Time: 4 s"
click button "Reset"
expect text "Time: 0 s"
wait 2
expect text "Time: 0 s"
click button "Start"
wait 0.6
expect text "Time: 1 s" absent
expect text "Time: 1 s"
wait 1.1
expect text "Time: 2 s"
""", """expect text "Time: 0 s"
wait 2
expect text "Time: 0 s"
click button "Start"
wait 4.7
expect text "Time: 14 s"
wait 20
expect text "Time: 44 s"
click button "Stop"
expect text "Time: 49 s"
wait 3
expect text "Time: 49 s"
click button "Start"
wait 4
expect text "Time: 63 s"
click button "Reset"
expect text "Time: 0 s"
wait 2
expect text "Time: 0 s"
click button "Start"
wait 4.5
expect text "Time: 14 s"
"""),
[r'''#include "bare.h"

int main(void) {
    int seconds = 0;
    bool running = false;

    bare_window(420, 300, "Stopwatch");
    while (bare_frame()) {
        if (running && bare_every(1)) seconds++;
        bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 24, .gap = 16) {
            bare_text(bare_fmt("Time: %d s", seconds), .size = 28);
            bare_row(.gap = 8) {
                if (bare_button("Start").clicked) running = true;
                if (bare_button("Stop").clicked) running = false;
                if (bare_button("Reset").clicked) { running = false; seconds = 0; }
            }
        }
    }
    bare_quit();
    return 0;
}
''', r'''#include "bare.h"

static double before, since;    /* what earlier runs add up to; when this one began */
static bool on;

int main(void) {
    bare_window(500, 200, "Timer");
    while (bare_frame()) {
        double all = before + (on ? bare_time() - since : 0);
        bare_row(.padding = 40, .gap = 12, .align = BARE_CENTER) {
            if (bare_button("Start", .disabled = on).clicked) { on = true; since = bare_time(); }
            if (bare_button("Stop", .disabled = !on).clicked) { on = false; before = all; }
            if (bare_button("Reset").clicked) { on = false; before = all = 0; }
            bare_text(bare_fmt("Time: %d s", (int)all), .font = BARE_MONO);
        }
        if (on) bare_wake_in(0.1f);
    }
    bare_quit();
    return 0;
}
''', r'''#include "bare.h"

int main(void) {
    float time = 0;
    bool running = false;

    bare_window(420, 300, "Stopwatch");
    while (bare_frame()) {
        bare_continuous(running);
        if (running) time += bare_dt();
        bare_column(.padding = 24, .gap = 16) {
            if (bare_button("Start").clicked) running = true;
            if (bare_button("Stop").clicked) running = false;
            if (bare_button("Reset").clicked) running = false, time = 0;
            bare_text(bare_fmt("Time: %d s", (int)time));
        }
    }
    bare_quit();
    return 0;
}
'''],
[("nothing wakes it", ("int seconds = 0;", "int seconds = 0;\n    double since = 0;"),
  ("        if (running && bare_every(1)) seconds++;\n", "        if (running) seconds = (int)(bare_time() - since);\n"),
  ("clicked) running = true;", "clicked) { running = true; since = bare_time() - seconds; }")),
 ("it counts frames", ("running && bare_every(1)", "running")),
 ("it runs from the start", ("bool running = false;", "bool running = true;")),
 ("it starts over after Stop", ("clicked) running = true;", "clicked) { running = true; seconds = 0; }")),
 ("it rounds", ("int seconds = 0;", "double seconds = 0;"), ("bare_every(1)) seconds++;", "bare_every(0.1f)) seconds += 0.1;"),
  ("Time: %d s", "Time: %.0f s")),
 ("Reset doesn't stop it", ("running = false; seconds = 0;", "seconds = 0;"))]),
]
