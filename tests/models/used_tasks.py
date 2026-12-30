"""The six held-back tasks of 2026-12-28, used up: `python tests/models/apps.py --used`. Anyone may read them, and what a model made of them.

They were measured once, with the guide finished (docs/TESTING.md has the numbers). Now they may help to improve the guide and the messages,
as open_tasks.py does, so a new number with them is no longer a fair one. For that there are new tasks in held_back.py. The guide's clock is
close to the countdown.

Changed since that measurement: on 2026-12-28 the script of notes. It typed "Water the plants" right after Undo, as if the field were empty
then. The description doesn't say whether Undo changes the field, and an app that puts the note back into it failed. Now the script replaces
what is in the field.

TASKS: (name, text, script, solutions, broken), as open_tasks.py describes them."""

TASKS = [
("tip", """A tip calculator. There is a text field, empty at the start, for an amount that can have decimals. "Bill" is the field's own
label, the name that a screen reader says for it. A slider goes from 0 to 30 percent and starts at 10. "Tip" is the slider's own label, the
name that a screen reader says for it. A text shows the slider's value as a whole number, "Tip: 10%" at the start. Another text shows the
bill with the tip added to it, with two decimals, "Total: 0.00" at the start. For a bill of 80 and a tip of 10 percent it is "Total: 88.00".
Both texts follow at once when something is typed or the slider moves. The total uses the whole percentage that is shown. An empty field
counts as 0.""",
"""expect text "Tip: 10%"
expect text "Total: 0.00"
type "80" in edit "Bill"
expect text "Total: 88.00"
click slider "Tip"
expect text "Tip: 15%"
expect text "Total: 92.00"
click edit "Bill"
key shortcut+a
type "19.99"
expect text "Total: 22.99"
expect text "Tip: 15%"
key shortcut+a
key delete
expect text "Total: 0.00"
""",
[r'''#include "bare.h"
#include <stdlib.h>

int main(void) {
    char bill[32] = "";
    int tip = 10;

    bare_window(420, 300, "Tip");
    while (bare_frame()) {
        bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 24, .gap = 16) {
            bare_input(bill, sizeof bill, .label = "Bill", .width = 200);
            bare_slider(&tip, 0, 30, .label = "Tip", .width = 300);
            bare_text(bare_fmt("Tip: %d%%", tip));
            bare_text(bare_fmt("Total: %.2f", atof(bill) * (100 + tip) / 100));
        }
    }
    bare_quit();
    return 0;
}
''', r'''#include "bare.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

int main(void) {
    static char bill[32];
    float tip = 10;

    bare_window(700, 500, "Restaurant");
    while (bare_frame()) {
        float percent = roundf(tip);
        char total[64];
        snprintf(total, sizeof total, "Total: %.2f", strtod(bill, NULL) * (1 + percent / 100));
        bare_row(.width = BARE_GROW, .height = BARE_GROW, .justify = BARE_CENTER, .align = BARE_CENTER, .gap = 30) {
            bare_column(.gap = 8) {
                bare_text(total, .size = 30, .weight = BARE_BOLD);
                bare_textf("Tip: %.0f%%", percent);
            }
            bare_column(.gap = 8) {
                bare_slider(&tip, 0, 30, .label = "Tip", .width = 211);
                bare_input(bill, sizeof bill, .placeholder = "Bill", .width = 211);
            }
        }
    }
    bare_quit();
    return 0;
}
'''],
[("the total leaves the tip out", ("atof(bill) * (100 + tip) / 100", "atof(bill)")),
 ("decimals are lost", ("atof(bill)", "atoi(bill)"), ("(100 + tip) / 100", "(100 + tip) / 100.0")),
 ("tip / 100 is 0", ("(100 + tip) / 100", "(1 + tip / 100)")),
 ("the slider starts over in every frame",
  ("    int tip = 10;\n", ""), ("    while (bare_frame()) {\n", "    while (bare_frame()) {\n        int tip = 10;\n"))]),

("quiz", """A quiz with three questions, one after the other. Each is a text, with three buttons to answer it:
first "What is 2 + 3?" with "4", "5" and "6". "5" is right;
then "What is the capital of France?" with "Rome", "Madrid" and "Paris". "Paris" is right;
last "How many legs does a spider have?" with "8", "10" and "12". "8" is right.
At the start only the first question and its buttons are there. A click on any answer, right or wrong, puts the next question and its
buttons in place of the old ones. After the third answer no question is there any more. A text says how many answers were right,
such as "Score: 2 of 3", and there is a button "Again".
"Again" starts the quiz over: the first question is back, the score is gone, and the counting begins at 0.""",
"""expect text "What is 2 + 3?"
expect text "What is the capital of France?" absent
expect button "Again" absent
click button "5"
expect text "What is the capital of France?"
expect text "What is 2 + 3?" gone
click button "Rome"
expect text "How many legs does a spider have?"
expect text "What is the capital of France?" gone
click button "8"
expect text "Score: 2 of 3"
expect text "How many legs does a spider have?" gone
click button "Again"
expect text "What is 2 + 3?"
expect text "Score: 2 of 3" gone
click button "4"
expect text "What is the capital of France?"
click button "Paris"
expect text "How many legs does a spider have?"
click button "12"
expect text "Score: 1 of 3"
click button "Again"
expect text "What is 2 + 3?"
click button "5"
click button "Paris"
click button "8"
expect text "Score: 3 of 3"
""",
[r'''#include "bare.h"

typedef struct { const char *question, *answers[3]; int right; } Question;

static const Question questions[3] = {
    { "What is 2 + 3?", { "4", "5", "6" }, 1 },
    { "What is the capital of France?", { "Rome", "Madrid", "Paris" }, 2 },
    { "How many legs does a spider have?", { "8", "10", "12" }, 0 },
};

int main(void) {
    int at = 0, score = 0;

    bare_window(420, 300, "Quiz");
    while (bare_frame()) {
        bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 24, .gap = 16) {
            if (at < 3) {
                const Question *q = &questions[at];
                bare_text(q->question);
                for (int i = 0; i < 3; i++) {
                    if (bare_button(q->answers[i]).clicked) {
                        if (i == q->right) score++;
                        at++;
                    }
                }
            } else {
                bare_text(bare_fmt("Score: %d of 3", score));
                if (bare_button("Again").clicked) { at = 0; score = 0; }
            }
        }
    }
    bare_quit();
    return 0;
}
''', r'''#include "bare.h"

static int step, right;

static void ask(const char *question, const char *good, const char *bad, const char *worse) {
    bare_text(question, .size = 22);
    bare_row(.gap = 10) {
        bool a = bare_button(good).clicked, b = bare_button(bad).clicked, c = bare_button(worse).clicked;
        if (a) right++;
        if (a || b || c) step++;
    }
}

int main(void) {
    bare_window(800, 300, "Three questions");
    while (bare_frame()) {
        bare_column(.width = BARE_GROW, .padding = 40, .gap = 20, .align = BARE_CENTER) {
            bare_text("Quiz", .size = 32, .weight = BARE_BOLD);
            switch (step) {
            case 0: ask("What is 2 + 3?", "5", "6", "4"); break;
            case 1: ask("What is the capital of France?", "Paris", "Rome", "Madrid"); break;
            case 2: ask("How many legs does a spider have?", "8", "12", "10"); break;
            default:
                if (bare_button("Again").clicked) step = right = 0;
                else bare_text(bare_fmt("Score: %d of 3", right));
            }
        }
    }
    bare_quit();
    return 0;
}
'''],
[("the score stays after Again", ("at = 0; score = 0;", "at = 0;")),
 ("every answer counts", ("if (i == q->right) score++;", "score++;")),
 ("a wrong answer doesn't go on", ("                        if (i == q->right) score++;\n                        at++;\n",
                                    "                        if (i == q->right) { score++; at++; }\n")),
 ("it starts over in every frame",
  ("    int at = 0, score = 0;\n", ""), ("    while (bare_frame()) {\n", "    while (bare_frame()) {\n        int at = 0, score = 0;\n"))]),

("shopping", """A shopping list with a total. There are three items: Milk costs 2, Bread costs 3 and Cheese costs 7.
Each item has a text with its name and how many of it are wanted, "Milk: 0", "Bread: 0" and "Cheese: 0" at the start.
Each has two buttons, one that makes the number one higher and one that makes it one lower. For Milk they are called "+ Milk" and "- Milk",
for Bread "+ Bread" and "- Bread", for Cheese "+ Cheese" and "- Cheese". A number never goes below 0,
and no button is ever disabled.
A text shows the price of everything together, "Total: 0" at the start. With two of Milk and one of Cheese it is "Total: 11".""",
"""expect text "Milk: 0"
expect text "Bread: 0"
expect text "Cheese: 0"
expect text "Total: 0"
click button "+ Milk"
click button "+ Milk"
expect text "Milk: 2"
expect text "Bread: 0"
expect text "Total: 4"
click button "+ Cheese"
expect text "Cheese: 1"
expect text "Milk: 2"
expect text "Total: 11"
click button "+ Bread"
expect text "Bread: 1"
expect text "Total: 14"
click button "- Milk"
expect text "Milk: 1"
expect text "Cheese: 1"
expect text "Total: 12"
click button "- Bread"
click button "- Bread"
expect text "Bread: 0"
expect text "Total: 9"
click button "+ Bread"
expect text "Bread: 1"
expect text "Total: 12"
""",
[r'''#include "bare.h"

typedef struct { const char *name; int price, count; } Item;

int main(void) {
    Item items[3] = { { "Milk", 2, 0 }, { "Bread", 3, 0 }, { "Cheese", 7, 0 } };

    bare_window(480, 300, "Shopping");
    while (bare_frame()) {
        int total = 0;
        bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 24, .gap = 16) {
            for (int i = 0; i < 3; i++) {
                Item *item = &items[i];
                bare_row(.id = BARE_IDI("item", i), .gap = 8, .align = BARE_CENTER) {
                    if (bare_button(bare_fmt("- %s", item->name)).clicked && item->count > 0) item->count--;
                    if (bare_button(bare_fmt("+ %s", item->name)).clicked) item->count++;
                    bare_text(bare_fmt("%s: %d", item->name, item->count));
                }
                total += item->count * item->price;
            }
            bare_text(bare_fmt("Total: %d", total));
        }
    }
    bare_quit();
    return 0;
}
''', r'''#include "bare.h"

static int milk, bread, cheese;

static void item(const char *name, int price, int *n) {
    bare_column(.padding = 14, .gap = 8, .radius = 10, .color = BARE_RGB(48, 52, 66)) {
        bare_textf("%s: %d", name, *n);
        bare_text(bare_fmt("%d each", price), .size = 12);
        if (bare_button(bare_fmt("+ %s", name)).clicked) ++*n;
        if (bare_button(bare_fmt("- %s", name)).clicked && *n) --*n;
    }
}

int main(void) {
    bare_window(800, 600, "Shop");
    while (bare_frame()) {
        bare_column(.padding = 20, .gap = 20) {
            bare_text("Shopping list", .size = 28);
            bare_textf("Total: %d", 2 * milk + 3 * bread + 7 * cheese);
            bare_row(.gap = 12) {
                item("Milk", 2, &milk);
                item("Bread", 3, &bread);
                item("Cheese", 7, &cheese);
            }
        }
    }
    bare_quit();
    return 0;
}
'''],
[("the total counts pieces, not prices", ("item->count * item->price", "item->count")),
 ("the total only grows", ("        int total = 0;\n", ""), ("    bare_window(480", "    int total = 0;\n    bare_window(480"),
  ("                total += item->count * item->price;\n", ""), ("clicked) item->count++;", "clicked) { item->count++; total += item->price; }")),
 ("a number goes below 0", (" && item->count > 0", ""))]),

("notes", """Notes with an Undo. There is a text field, empty at the start, and the buttons "Add" and "Undo". "Note" is the field's own
label, the name that a screen reader says for it.
A click on "Add" puts what is in the field into a list of notes below, as a text of its own, and empties the field. If the field is empty,
"Add" does nothing.
A click on "Undo" takes the note that was added last out of the list. Several clicks take out several notes, the newest first.
While there is no note in the list, as at the start, "Undo" is disabled. "Add" is never disabled.""",
"""expect button "Undo" disabled
type "Buy milk" in edit "Note"
expect button "Undo" disabled
click button "Add"
expect text "Buy milk"
expect edit "Note" value ""
expect button "Undo" enabled
click button "Add"
type "Call Ada" in edit "Note"
click button "Add"
expect text "Call Ada"
expect text "Buy milk"
expect edit "Note" value ""
click button "Undo"
expect text "Call Ada" gone
expect text "Buy milk"
expect button "Undo" enabled
click edit "Note"
key shortcut+a
type "Water the plants"
click button "Add"
expect text "Water the plants"
click button "Undo"
expect text "Water the plants" gone
click button "Undo"
expect text "Buy milk" gone
expect button "Undo" disabled
""",
[r'''#include "bare.h"
#include <string.h>

int main(void) {
    static char notes[50][64];
    char note[64] = "";
    int count = 0;

    bare_window(420, 500, "Notes");
    while (bare_frame()) {
        bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 24, .gap = 12) {
            bare_input(note, sizeof note, .label = "Note", .width = 300);
            bare_row(.gap = 8) {
                if (bare_button("Add").clicked && note[0] && count < 50) {
                    strcpy(notes[count++], note);
                    note[0] = 0;
                }
                if (bare_button("Undo", .disabled = count == 0).clicked) count--;
            }
            for (int i = 0; i < count; i++) bare_text(notes[i]);
        }
    }
    bare_quit();
    return 0;
}
''', r'''#include "bare.h"
#include <stdlib.h>
#include <string.h>

typedef struct Note { struct Note *older; char text[100]; } Note;
static Note *newest;

static void show(const Note *n) {
    if (!n) return;
    show(n->older);
    bare_row(.padding = 10, .radius = 8, .color = BARE_RGB(60, 58, 40)) bare_text(n->text);
}

int main(void) {
    static char draft[100];
    bare_window(700, 600, "My notes");
    while (bare_frame()) {
        bare_row(.width = BARE_GROW, .height = BARE_GROW, .padding = 20, .gap = 20) {
            bare_column(.gap = 10) {
                bare_text("My notes", .size = 24);
                bool enter = bare_input(draft, sizeof draft, .placeholder = "Note", .width = 220).submitted;
                if ((bare_button("Add").clicked || enter) && draft[0]) {
                    Note *n = malloc(sizeof *n);
                    if (n) {
                        strcpy(n->text, draft);
                        n->older = newest;
                        newest = n;
                        memset(draft, 0, sizeof draft);
                    }
                }
                if (bare_button("Undo", .disabled = !newest).clicked) {
                    Note *n = newest;
                    newest = n->older;
                    free(n);
                }
            }
            bare_column(.id = BARE_ID("notes"), .width = BARE_GROW, .height = BARE_GROW, .scroll = BARE_SCROLL_Y, .gap = 6) show(newest);
        }
    }
    bare_quit();
    return 0;
}
'''],
[("Undo is never disabled", ('bare_button("Undo", .disabled = count == 0).clicked', 'bare_button("Undo").clicked && count')),
 ("the field isn't emptied", ("                    note[0] = 0;\n", "")),
 ("Undo takes all notes", ("count--;", "count = 0;")),
 ("an empty note is added", ("clicked && note[0] && count", "clicked && count")),
 ("every note is the text of the field", ("static char notes[50][64];", "static char *notes[50];"),
  ("strcpy(notes[count++], note);", "notes[count++] = note;"))]),

("countdown", """A countdown. There is a text field, empty at the start, for a whole number, and a button "Start". "Seconds" is the field's
own label, the name that a screen reader says for it.
A click on "Start" begins to count down from the number in the field, without the mouse or the keyboard being touched. With 5 in the field
a text says "Left: 5" right after the click, "Left: 4" one second after the click, "Left: 3" two seconds after it, and so on.
Five seconds after the click that text is gone, and the text "Time is up" is there instead, until "Start" is clicked again.
Before the first click neither of the two texts is there. "Start" can be used again with another number once the time is up.""",
# nothing touches the app before "4" and "3": it has to wake by itself. A wait would draw a frame at its end
("""expect text "Time is up" absent
type "5" in edit "Seconds"
expect text "Left: 5" absent
click button "Start"
expect text "Left: 5"
expect text "Time is up" absent
expect text "Left: 4"
expect text "Left: 3"
wait 1.3
expect text "Left: 2"
expect text "Time is up" absent
wait 2
expect text "Left: 0" absent
expect text "Time is up"
expect text "Left: 1" absent
click edit "Seconds"
key shortcut+a
type "12"
click button "Start"
expect text "Left: 12"
expect text "Time is up" gone
wait 2.4
expect text "Left: 10"
wait 10
expect text "Time is up"
""", """expect text "Time is up" absent
type "60" in edit "Seconds"
expect text "Left: 60" absent
click button "Start"
wait 4.5
expect text "Left: 46"
expect text "Time is up" absent
wait 15
expect text "Left: 16"
expect text "Time is up" absent
wait 1
expect text "Left: 0" absent
expect text "Time is up"
click edit "Seconds"
key shortcut+a
type "30"
click button "Start"
wait 4.5
expect text "Left: 16"
expect text "Time is up" absent
wait 10
expect text "Time is up"
"""),
[r'''#include "bare.h"
#include <stdlib.h>

int main(void) {
    char seconds[16] = "";
    int left = 0;
    bool started = false;

    bare_window(420, 300, "Countdown");
    while (bare_frame()) {
        if (left > 0 && bare_every(1)) left--;
        bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 24, .gap = 16) {
            bare_input(seconds, sizeof seconds, .label = "Seconds", .width = 120);
            if (bare_button("Start").clicked) {
                left = atoi(seconds);
                started = true;
            }
            if (left > 0) bare_text(bare_fmt("Left: %d", left));
            else if (started) bare_text("Time is up");
        }
    }
    bare_quit();
    return 0;
}
''', r'''#include "bare.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

int main(void) {
    static char field[8];
    double end = -1;

    bare_window(600, 200, "Egg timer");
    while (bare_frame()) {
        char text[32] = "Ready";
        double left = end - bare_time();
        bool counting = end >= 0 && left > 0;
        if (counting) {
            snprintf(text, sizeof text, "Left: %d", (int)ceil(left));
            bare_wake_in(0.05f);
        } else if (end >= 0) snprintf(text, sizeof text, "Time is up");
        bare_row(.padding = 30, .gap = 14, .align = BARE_CENTER) {
            bare_text(text, .size = 24);
            bare_input(field, sizeof field, .placeholder = "Seconds", .width = 100);
            if (bare_button("Start", .disabled = counting).clicked) end = bare_time() + strtol(field, NULL, 10);
        }
    }
    bare_quit();
    return 0;
}
''', r'''#include "bare.h"
#include <stdlib.h>

int main(void) {
    char seconds[16] = "";
    float left = 0;
    bool counting = false, up = false;

    bare_window(420, 300, "Countdown");
    bare_continuous(true);
    while (bare_frame()) {
        if (counting) left -= bare_dt();
        if (counting && left <= 0) counting = false, up = true;
        bare_column(.padding = 24, .gap = 16) {
            bare_input(seconds, sizeof seconds, .label = "Seconds", .width = 120);
            if (bare_button("Start").clicked) left = (float)atoi(seconds), counting = true, up = false;
            int shown = (int)left;
            if (shown < left) shown++;
            if (counting) bare_textf("Left: %d", shown);
            if (up) bare_text("Time is up");
        }
    }
    bare_quit();
    return 0;
}
'''],
[("nothing wakes it", ("    int left = 0;\n", "    int left = 0;\n    double end = 0;\n"),
  ("        if (left > 0 && bare_every(1)) left--;\n", "        if (left > 0) left = (int)(end - bare_time() + 0.999);\n"),
  ("left = atoi(seconds);", "left = atoi(seconds);\n                end = bare_time() + left;")),
 ("it counts frames", ("left > 0 && bare_every(1)", "left > 0")),
 ("the time is up before the start", ("else if (started) bare_text", "else bare_text")),
 ("it shows 0 for a second", ("    int left = 0;", "    int left = -1;"), ("if (left > 0 && bare_every(1))", "if (left >= 0 && bare_every(1))"),
  ("if (left > 0) bare_text", "if (left >= 0) bare_text")),
 ("it stops at 1", ("left > 0 && bare_every(1)", "left > 1 && bare_every(1)"))]),

("profile", """A form for a profile. There are two text fields. "Name" and "City" are the fields' own labels, the names that a screen reader
says for them. At the start "Name" holds Ada and "City" holds London, and that counts as saved. A text shows what was saved last,
"Saved: Ada, London" at the start.
There are two buttons. "Save" is disabled while both fields hold what was saved last, and it is enabled as soon
as something else is in one of them. A click on "Save" saves both fields, so that the text shows the new values, and "Save" is disabled
again. A click on "Reset" puts what was saved last back into both fields, and "Save" is disabled again. "Reset" is never disabled.""",
"""expect edit "Name" value "Ada"
expect edit "City" value "London"
expect text "Saved: Ada, London"
expect button "Save" disabled
click edit "Name"
key shortcut+a
type "Grace"
expect button "Save" enabled
key shortcut+a
type "Ada"
expect button "Save" disabled
key shortcut+a
type "Grace"
expect button "Save" enabled
expect text "Saved: Ada, London"
click button "Reset"
expect edit "Name" value "Ada"
expect button "Save" disabled
click edit "City"
key shortcut+a
type "Paris"
expect button "Save" enabled
click edit "Name"
key shortcut+a
type "Alan"
click button "Save"
expect text "Saved: Alan, Paris"
expect button "Save" disabled
expect edit "Name" value "Alan"
expect edit "City" value "Paris"
click edit "Name"
key shortcut+a
type "Linus"
click edit "City"
key shortcut+a
type "Helsinki"
expect button "Save" enabled
click button "Reset"
expect edit "Name" value "Alan"
expect edit "City" value "Paris"
expect text "Saved: Alan, Paris"
expect button "Save" disabled
""",
[r'''#include "bare.h"
#include <string.h>

int main(void) {
    char name[64] = "Ada", city[64] = "London";
    char saved_name[64] = "Ada", saved_city[64] = "London";

    bare_window(420, 360, "Profile");
    while (bare_frame()) {
        bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 24, .gap = 16) {
            bare_input(name, sizeof name, .label = "Name", .width = 240);
            bare_input(city, sizeof city, .label = "City", .width = 240);
            bool same = !strcmp(name, saved_name) && !strcmp(city, saved_city);
            bare_row(.gap = 8) {
                if (bare_button("Save", .disabled = same).clicked) {
                    strcpy(saved_name, name);
                    strcpy(saved_city, city);
                }
                if (bare_button("Reset").clicked) {
                    strcpy(name, saved_name);
                    strcpy(city, saved_city);
                }
            }
            bare_text(bare_fmt("Saved: %s, %s", saved_name, saved_city));
        }
    }
    bare_quit();
    return 0;
}
''', r'''#include "bare.h"
#include <string.h>

typedef struct { char name[80], city[80]; } Profile;
static Profile saved = { "Ada", "London" }, now = { "Ada", "London" };

static void field(const char *label, char *text, int size) {
    bare_row(.gap = 12, .align = BARE_CENTER) {
        bare_text(label);
        bare_input(text, size, .label = label, .width = 260);
    }
}

int main(void) {
    bare_window(640, 480, "Edit profile");
    while (bare_frame()) {
        bare_column(.padding = 32, .gap = 12) {
            bare_text(bare_fmt("Saved: %s, %s", saved.name, saved.city), .size = 20);
            field("City", now.city, sizeof now.city);
            field("Name", now.name, sizeof now.name);
            bare_row(.gap = 8) {
                if (bare_button("Reset").clicked) now = saved;
                bool dirty = strcmp(now.name, saved.name) || strcmp(now.city, saved.city);
                if (bare_button("Save", .disabled = !dirty, .style = &bare_theme()->primary).clicked) saved = now;
            }
        }
    }
    bare_quit();
    return 0;
}
'''],
[("Save is never disabled", ('"Save", .disabled = same', '"Save"')),
 ("Reset goes back to the start", ("strcpy(name, saved_name);", 'strcpy(name, "Ada");'), ("strcpy(city, saved_city);", 'strcpy(city, "London");')),
 ("the text follows the typing", ('"Saved: %s, %s", saved_name, saved_city', '"Saved: %s, %s", name, city')),
 ("only the name counts", ("!strcmp(name, saved_name) && !strcmp(city, saved_city)", "!strcmp(name, saved_name)")),
 ("Save keeps only the city", ("                    strcpy(saved_name, name);\n", "")),
 ("Save compares pointers", ("!strcmp(name, saved_name) && !strcmp(city, saved_city)", "(void *)name == (void *)saved_name"))]),
]
