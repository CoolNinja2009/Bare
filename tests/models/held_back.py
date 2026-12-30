"""STOP: if you write or change the guide for agents, don't read this file, and don't read what a model made of these tasks.

They are held back for one measurement, of the finished guide: `python tests/models/apps.py --held-back`. It is worth something only as
long as nobody who shapes the guide knows what is asked here. For everything before that there are open_tasks.py and used_tasks.py.

These six are of 2026-12-28. They took the place of those that are in used_tasks.py now, and are about as hard: as long a description, as many
checks, as long a solution. Who wrote them had read the guide, and wrote no word of it. Whoever maintains it was told their numbers only.
Once they are measured they are used up too: move them, and let somebody else write new ones.

One of them has a clock. The app that takes the time from time() and wakes itself is right for a user, but fails, as the clock of `bare test` is a
virtual one. If a model writes that, say so beside the number. The countdown of the used ones has the same trap.

TASKS: (name, text, script, solutions, broken), as open_tasks.py describes them."""

TASKS = [
("account", """A small bank account. A text shows the money in it, "Balance: 100" at the start. There is a text field, empty at the start, for
a whole number. "Amount" is the field's own label, the name that a screen reader says for it. There are two buttons, "Deposit" and "Withdraw",
and neither is ever disabled. "Deposit" adds the number in the field to the balance, "Withdraw" takes it away.
If more is asked for than there is, "Withdraw" changes nothing, and the text "Not enough money" appears. It is gone after the next deposit
or withdrawal that works. All of the money can be taken out.
Each one that works empties the field. One that doesn't work leaves the number there. With an empty field neither button
does anything. Another text counts those that worked, "Movements: 0" at the start.""",
"""expect text "Balance: 100"
expect text "Movements: 0"
expect text "Not enough money" absent
type "50" in edit "Amount"
click button "Deposit"
expect text "Balance: 150"
expect text "Movements: 1"
expect edit "Amount" value ""
type "200" in edit "Amount"
click button "Withdraw"
expect text "Not enough money"
expect text "Balance: 150"
expect text "Movements: 1"
expect edit "Amount" value "200"
click button "Deposit"
expect text "Balance: 350"
expect text "Not enough money" gone
type "351" in edit "Amount"
click button "Withdraw"
expect text "Not enough money"
click edit "Amount"
key shortcut+a
type "350"
click button "Withdraw"
expect text "Balance: 0"
expect text "Not enough money" gone
expect text "Movements: 3"
click button "Deposit"
expect text "Movements: 3"
""",
[r'''#include "bare.h"
#include <stdlib.h>

int main(void) {
    char amount[16] = "";
    int balance = 100, movements = 0;
    bool refused = false;

    bare_window(420, 300, "Account");
    while (bare_frame()) {
        bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 24, .gap = 16) {
            bare_text(bare_fmt("Balance: %d", balance), .size = 24);
            bare_input(amount, sizeof amount, .label = "Amount", .width = 160);
            int change = 0;
            if (bare_button("Deposit").clicked) change = atoi(amount);
            if (bare_button("Withdraw").clicked) change = -atoi(amount);
            if (change) {
                refused = balance + change < 0;
                if (!refused) {
                    balance += change;
                    movements++;
                    amount[0] = 0;
                }
            }
            if (refused) bare_text("Not enough money");
            bare_text(bare_fmt("Movements: %d", movements));
        }
    }
    bare_quit();
    return 0;
}
''', r'''#include "bare.h"
#include <stdio.h>
#include <string.h>

typedef struct { long money; int moves; char error[32]; } Account;
static Account account = { 100, 0, "" };
static char field[32];

static void worked(void) {
    account.moves++;
    account.error[0] = 0;
    memset(field, 0, sizeof field);
}

int main(void) {
    bare_window(700, 260, "My bank");
    while (bare_frame()) {
        const BareTheme *t = bare_theme();
        long n;
        bool number = sscanf(field, "%ld", &n) == 1;
        bare_row(.width = BARE_GROW, .height = BARE_GROW, .padding = 30, .gap = 30, .align = BARE_CENTER) {
            bare_column(.style = &t->card, .gap = 8, .width = 260) {
                bare_text("My bank", .style = &t->heading);
                bare_textf("Balance: %ld", account.money);
                bare_textf("Movements: %d", account.moves);
                bare_text(account.error);
            }
            bare_column(.gap = 8, .width = BARE_GROW) {
                bare_input(field, sizeof field, .placeholder = "Amount", .width = BARE_GROW);
                bare_row(.gap = 8) {
                    if (bare_button("Withdraw").clicked && number) {
                        if (n > account.money) strcpy(account.error, "Not enough money");
                        else { account.money -= n; worked(); }
                    }
                    if (bare_button("Deposit", .style = &t->primary).clicked && number) { account.money += n; worked(); }
                }
            }
        }
    }
    bare_quit();
    return 0;
}
''', r'''#include "bare.h"
#include <stdlib.h>
#include <string.h>

int main(void) {
    static int history[1000];
    static char amount[20];
    int count = 0;
    bool poor = false;

    bare_window(500, 500, "Bank");
    bare_continuous(true);
    while (bare_frame()) {
        int balance = 100;
        for (int i = 0; i < count; i++) balance += history[i];
        bare_stack(.width = BARE_GROW, .height = BARE_GROW) {
            bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 24, .gap = 8) {
                bare_row(.gap = 8, .align = BARE_CENTER) {
                    bare_text("Amount");
                    bare_input(amount, sizeof amount, .label = "Amount", .width = 120);
                    BareState in = bare_button("Deposit"), out = bare_button("Withdraw");
                    int n = (int)strtol(amount, NULL, 10);
                    if ((in.clicked || out.clicked) && strlen(amount) > 0 && count < 1000) {
                        poor = out.clicked && n > balance;
                        if (!poor) {
                            history[count++] = in.clicked ? n : -n;
                            strcpy(amount, "");
                        }
                    }
                }
                bare_text(bare_fmt("Balance: %d", balance));
                bare_text(bare_fmt("Movements: %d", count));
                for (int i = 0; i < count; i++) bare_text(bare_fmt("%+d", history[i]), .size = 12);
            }
            if (poor)
                bare_column(.position = BARE_ABSOLUTE, .anchor = BARE_BOTTOM, .y = -20, .style = &bare_theme()->card) bare_text("Not enough money");
        }
    }
    bare_quit();
    return 0;
}
'''],
[("the message stays after a deposit", ("refused = balance + change < 0;", "if (balance + change < 0) refused = true;"),
  ("if (!refused) {", "if (balance + change >= 0) {")),
 ("the message stays after a withdrawal", ("refused = balance + change < 0;", "if (balance + change < 0) refused = true;\n                else if (change > 0) refused = false;"),
  ("if (!refused) {", "if (balance + change >= 0) {")),
 ("the last of the money can't be taken out", ("balance + change < 0", "balance + change <= 0")),
 ("the balance goes below 0", ("if (!refused) {", "{")),
 ("a click counts, whether it works or not", ("                    movements++;\n", ""), ("            if (change) {\n", "            if (change) {\n                movements++;\n")),
 ("the field is emptied each time", ("                    amount[0] = 0;\n", ""),
  ("                refused = balance", "                amount[0] = 0;\n                refused = balance")),
 ("an empty field counts as a deposit of 0", ("int change = 0;", "int change = 0; bool clicked = false;"),
  ('"Deposit").clicked) change', '"Deposit").clicked) clicked = true, change'), ("if (change) {", "if (clicked || change) {")),
 ("the balance starts over in every frame", ("int balance = 100, movements = 0;", "int movements = 0;"),
  ("    while (bare_frame()) {\n", "    while (bare_frame()) {\n        int balance = 100;\n"))]),

("door", """A door that opens with a PIN. The right PIN is 2580. At the start the texts "Locked" and "Tries left: 3" are there, and an empty
text field and a button "Unlock". "PIN" is the field's own label, the name that a screen reader says for it.
A click on "Unlock" tries what is in the field, and always empties the field. After a wrong PIN one try less is left. After the right one,
the text "Open" and a button "Lock" are there instead of "Locked", the field and "Unlock".
"Lock" locks the door again: everything is as it was at the start, with three tries.
After the third wrong PIN in a row the text "Blocked" is there instead of "Locked", and the field and "Unlock" are gone for good.""",
"""expect text "Locked"
expect text "Tries left: 3"
expect text "Open" absent
expect button "Lock" absent
type "1111" in edit "PIN"
click button "Unlock"
expect text "Tries left: 2"
expect text "Locked"
type "2580" in edit "PIN"
click button "Unlock"
expect text "Open"
expect text "Locked" gone
expect button "Unlock" gone
expect edit "PIN" gone
click button "Lock"
type "2580" in edit "PIN"
click button "Unlock"
expect text "Open"
click button "Lock"
expect text "Locked"
expect text "Tries left: 3"
expect text "Open" gone
type "2581" in edit "PIN"
click button "Unlock"
expect text "Tries left: 2"
type "0" in edit "PIN"
click button "Unlock"
expect text "Tries left: 1"
expect text "Blocked" absent
type "8520" in edit "PIN"
click button "Unlock"
expect text "Blocked"
expect text "Locked" gone
expect button "Unlock" gone
expect edit "PIN" gone
""",
[r'''#include "bare.h"
#include <string.h>

int main(void) {
    char pin[16] = "";
    int tries = 3;
    bool open = false;

    bare_window(420, 300, "Door");
    while (bare_frame()) {
        bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 24, .gap = 16) {
            bare_text(open ? "Open" : tries > 0 ? "Locked" : "Blocked", .size = 24);
            if (open) {
                if (bare_button("Lock").clicked) open = false;
            } else if (tries > 0) {
                bare_text(bare_fmt("Tries left: %d", tries));
                bare_input(pin, sizeof pin, .label = "PIN", .width = 120);
                if (bare_button("Unlock").clicked) {
                    open = strcmp(pin, "2580") == 0;
                    tries = open ? 3 : tries - 1;
                    pin[0] = 0;
                }
            }
        }
    }
    bare_quit();
    return 0;
}
''', r'''#include "bare.h"
#include <stdlib.h>

typedef enum { LOCKED, OPEN, BLOCKED } Door;
static Door door = LOCKED;
static int wrong;
static char code[5];

static void locked(void) {
    bare_text("Locked", .weight = BARE_BOLD);
    bool go = bare_button("Unlock", .style = &bare_theme()->primary).clicked;
    bare_input(code, sizeof code, .placeholder = "PIN", .password = true, .width = 200);
    bare_text(bare_fmt("Tries left: %d", 3 - wrong));
    if (!go) return;
    if (atoi(code) == 2580) door = OPEN;
    else if (++wrong == 3) door = BLOCKED;
    code[0] = '\0';
}

int main(void) {
    bare_window(600, 400, "Front door");
    while (bare_frame()) {
        bare_row(.width = BARE_GROW, .height = BARE_GROW, .justify = BARE_CENTER, .align = BARE_CENTER) {
            bare_column(.style = &bare_theme()->card, .gap = 10, .align = BARE_CENTER) {
                bare_text("Front door", .size = 28);
                switch (door) {
                case LOCKED: locked(); break;
                case OPEN:
                    bare_text("Open");
                    if (bare_button("Lock").clicked) { door = LOCKED; wrong = 0; }
                    break;
                case BLOCKED: bare_text("Blocked"); bare_text("Call the owner."); break;
                }
            }
        }
    }
    bare_quit();
    return 0;
}
''', r'''#include "bare.h"
#include <stdio.h>
#include <string.h>

int main(void) {
    bool open = false;
    int left = 3;
    char pin[64] = "", state[16] = "Locked", tries[32] = "Tries left: 3";

    bare_window(500, 360, "Door");
    while (bare_frame()) {
        bool ask = !open && left > 0;
        bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 24, .gap = 12) {
            bare_text(state, .size = 30);
            bare_text(tries);
            if (open && bare_button("Lock").clicked) {
                open = false;
                strcpy(state, "Locked");
            }
        }
        if (ask) {      /* a panel in front, over most of the window */
            bare_column(.position = BARE_ABSOLUTE, .anchor = BARE_BOTTOM, .style = &bare_theme()->card, .width = BARE_GROW, .height = 240, .gap = 12) {
                bare_text("Enter the PIN");
                bare_row(.gap = 8, .width = BARE_GROW) {
                    bare_input(pin, sizeof pin, .label = "PIN", .width = BARE_GROW);
                    if (bare_button("Unlock").clicked) {
                        if (!strcmp(pin, "2580")) {
                            open = true;
                            left = 3;
                            strcpy(state, "Open");
                        } else if (--left == 0) strcpy(state, "Blocked");
                        snprintf(tries, sizeof tries, "Tries left: %d", left);
                        pin[0] = 0;
                    }
                }
            }
        }
    }
    bare_quit();
    return 0;
}
'''],
[("the tries aren't given back", ("tries = open ? 3 : tries - 1;", "if (!open) tries--;")),
 ("the field isn't emptied", ("                    pin[0] = 0;\n", "")),
 ("the field keeps the right PIN", ("                    pin[0] = 0;\n", "                    if (!open) pin[0] = 0;\n")),
 ("the field is always there", ('                bare_input(pin, sizeof pin, .label = "PIN", .width = 120);\n', ""),
  ("            if (open) {\n", '            bare_input(pin, sizeof pin, .label = "PIN", .width = 120);\n            if (open) {\n')),
 ("a right PIN uses up a try", ("tries = open ? 3 : tries - 1;", "tries--;")),
 ("any PIN opens it", ('strcmp(pin, "2580") == 0', 'strcmp(pin, "2580")')),
 ("it is never blocked", ('tries > 0 ? "Locked" : "Blocked"', '"Locked"'), ("else if (tries > 0) {", "else {")),
 ("it is blocked one try too early", ('tries > 0 ? "Locked"', 'tries > 1 ? "Locked"'), ("else if (tries > 0) {", "else if (tries > 1) {")),
 ("the field stays when it is blocked", ("else if (tries > 0) {", "else {"))]),

("message", """Messages that can be called back. There is a text field, empty at the start, and a button "Send". "Message" is the field's own
label, the name that a screen reader says for it.
A click on "Send" empties the field, but the message goes out only eight seconds later, without the mouse or the keyboard being touched. Until
then a text says what is on its way, such as "Sending: Hello", a button "Cancel" is there, and "Send" is disabled.
Then that text and "Cancel" are gone, "Send" is enabled again, and a text says "Sent: Hello". Each message that went out has such a text, one
below the other, and all of them stay.
"Cancel" takes the text and itself away and puts the message back into the field. It isn't sent, unless "Send" is clicked again. That takes
the full eight seconds again.""",
# A clock may be a second or two off: 5 seconds after the click the message has to be on its way, after 10 it has to be there.
# There is no wait before "Sent: Bye", as that would draw a frame. `expect` draws one after 5 seconds, which is too early for the message, and
# none after that: so there the app has to wake by itself
("""expect button "Cancel" absent
type "Hello" in edit "Message"
click button "Send"
expect text "Sending: Hello"
expect edit "Message" value ""
expect button "Send" disabled
wait 4
click button "Cancel"
expect text "Sending: Hello" gone
expect button "Cancel" gone
expect edit "Message" value "Hello"
wait 10
expect text "Sent: Hello" absent
click button "Send"
wait 5
expect text "Sending: Hello"
expect text "Sent: Hello"
expect text "Sending: Hello" gone
expect edit "Message" value ""
expect button "Send" enabled
type "Bye" in edit "Message"
click button "Send"
expect text "Sending: Bye"
expect text "Sent: Bye" absent
expect text "Sent: Bye"
expect text "Sent: Hello"
""", """expect button "Cancel" absent
type "Hello" in edit "Message"
click button "Send"
click button "Cancel"
expect text "Sending: Hello" gone
expect button "Cancel" gone
expect edit "Message" value "Hello"
wait 10
expect text "Sent: Hello" absent
click button "Send"
expect text "Sending: Hello"
expect text "Sent: Hello"
expect text "Sending: Hello" gone
expect edit "Message" value ""
expect button "Send" enabled
type "Bye" in edit "Message"
click button "Send"
expect edit "Message" value ""
wait 5
expect text "Sent: Bye"
expect text "Sent: Hello"
"""),
[r'''#include "bare.h"
#include <string.h>

int main(void) {
    static char sent[50][64];
    char message[64] = "", waiting[64] = "";
    int count = 0, left = 0;

    bare_window(420, 500, "Messages");
    while (bare_frame()) {
        if (left > 0 && bare_every(1) && --left == 0 && count < 50) strcpy(sent[count++], waiting);
        bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 24, .gap = 12) {
            bare_input(message, sizeof message, .label = "Message", .width = 300);
            if (bare_button("Send", .disabled = left > 0).clicked && message[0]) {
                strcpy(waiting, message);
                message[0] = 0;
                left = 8;
            }
            if (left > 0) {
                bare_text(bare_fmt("Sending: %s", waiting));
                if (bare_button("Cancel").clicked) {
                    strcpy(message, waiting);
                    left = 0;
                }
            }
            for (int i = 0; i < count; i++) bare_text(bare_fmt("Sent: %s", sent[i]));
        }
    }
    bare_quit();
    return 0;
}
''', r'''#include "bare.h"
#include <stdio.h>
#include <string.h>

typedef struct { char text[100]; double due; bool sent; } Message;
static Message all[100];
static int count;

int main(void) {
    static char draft[100];
    bare_window(640, 480, "Chat");
    while (bare_frame()) {
        Message *last = count ? &all[count - 1] : NULL;
        if (last && !last->sent) {
            float left = (float)(last->due - bare_time());
            if (left <= 0) last->sent = true;
            else bare_wake_in(left);
        }
        bool busy = last && !last->sent;
        bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 20, .gap = 10) {
            bare_column(.id = BARE_ID("all"), .width = BARE_GROW, .height = BARE_GROW, .scroll = BARE_SCROLL_Y, .gap = 6) {
                for (int i = 0; i < count; i++)
                    bare_row(.id = BARE_IDI("message", i), .style = &bare_theme()->card, .gap = 12, .align = BARE_CENTER) {
                        bare_textf("%s: %s", all[i].sent ? "Sent" : "Sending", all[i].text);
                        if (!all[i].sent && bare_button("Cancel").clicked) {
                            snprintf(draft, sizeof draft, "%s", all[i].text);
                            count--;
                        }
                    }
            }
            bare_row(.width = BARE_GROW, .gap = 8) {
                bare_input(draft, sizeof draft, .placeholder = "Message", .width = BARE_GROW);
                if (bare_button("Send", .disabled = busy, .style = &bare_theme()->primary).clicked && count < 100) {
                    all[count].sent = false;
                    all[count].due = bare_time() + 8;
                    snprintf(all[count++].text, sizeof draft, "%s", draft);
                    draft[0] = 0;
                }
            }
        }
    }
    bare_quit();
    return 0;
}
''', r'''#include "bare.h"
#include <string.h>

int main(void) {
    static char lines[40][80];
    char text[64] = "", going[64] = "";
    bool sending = false;
    float time = 0;
    int n = 0;

    bare_window(560, 420, "Post");
    while (bare_frame()) {
        bare_continuous(sending);
        if (sending) time += bare_dt();
        if (sending && time >= 8) {
            sending = false;
            strcpy(lines[n], "Sent: ");
            strcat(lines[n++], going);
        }
        bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 24, .gap = 10) {
            bare_input(text, sizeof text, .label = "Message", .width = BARE_GROW);
            BareState send = bare_button("Send", .disabled = sending);
            if (send.clicked) {
                strcpy(going, text);
                memset(text, 0, sizeof text);
                sending = true, time = 0;
            }
            for (int i = n - 1; i >= 0; i--) bare_text(lines[i]);
        }
        if (sending) {
            bare_box(.position = BARE_ABSOLUTE, .width = BARE_GROW, .height = BARE_GROW, .color = BARE_RGBA(0, 0, 0, 150));
            bare_column(.position = BARE_ABSOLUTE, .anchor = BARE_MIDDLE, .style = &bare_theme()->card, .width = 300, .gap = 12) {
                bare_text(bare_fmt("Sending: %s", going));
                bare_row(.width = BARE_GROW, .height = 8, .color = bare_theme()->border) {
                    bare_box(.width = BARE_PERCENT(100 * time / 8), .height = 8, .color = bare_theme()->accent);
                }
                if (bare_button("Cancel").clicked) sending = false, strcpy(text, going);
            }
        }
    }
    bare_quit();
    return 0;
}
''', r'''#include "bare.h"
#include <stdio.h>
#include <string.h>

int main(void) {
    char field[64] = "", queued[64] = "";
    static char log[20][64];
    int logged = 0, seconds = 0;
    bool busy = false;

    bare_window(420, 420, "Undo send");
    while (bare_frame()) {
        bool tick = bare_every(1), stop = false;
        if (busy && tick) seconds++;
        if (busy && seconds >= 8) {
            snprintf(log[logged++ % 20], 64, "%s", queued);
            busy = false;
        }
        bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 20, .gap = 10) {
            if (busy) {
                stop = bare_button("Cancel").clicked;
                bare_text(bare_fmt("Sending: %s", queued));
                bare_text(bare_fmt("%d s left", 8 - seconds));
            }
            for (int i = 0; i < logged && i < 20; i++) bare_text(bare_fmt("Sent: %s", log[i]));
            bare_row(.gap = 8) {
                bare_input(field, sizeof field, .label = "Message", .width = 220);
                if (bare_button("Send", .disabled = busy).clicked && field[0]) {
                    snprintf(queued, sizeof queued, "%s", field);
                    field[0] = 0, busy = true, seconds = 0;
                }
            }
        }
        if (stop) {
            snprintf(field, sizeof field, "%s", queued);
            busy = false;
        }
    }
    bare_quit();
    return 0;
}
'''],
[("nothing wakes it", ("int count = 0, left = 0;", "int count = 0, left = 0;\n    double end = 0;"),
  ("left > 0 && bare_every(1) && --left == 0 && count < 50", "left > 0 && bare_time() >= end && (left = 0) == 0"),
  ("left = 8;", "left = 8;\n                end = bare_time() + 8;")),
 ("it counts frames", ("bare_every(1) && --left", "--left")),
 ("it is sent at once", ("left = 8;", "left = 8;\n                strcpy(sent[count++], waiting);"), ("&& count < 50) strcpy(sent[count++], waiting);", "&& count < 50) { }")),
 ("the field is emptied only when it was sent", ("                message[0] = 0;\n", ""),
  ("strcpy(sent[count++], waiting);", "{\n            strcpy(sent[count++], waiting);\n            message[0] = 0;\n        }")),
 ("Cancel only hides it", ("int count = 0, left = 0;", "int count = 0, left = 0;\n    bool hidden = false;"),
  ("left = 8;", "left = 8;\n                hidden = false;"), ("            if (left > 0) {", "            if (left > 0 && !hidden) {"),
  ("                    left = 0;", "                    hidden = true;")),
 ("Cancel throws it away", ("                    strcpy(message, waiting);\n", "")),
 ("Send goes on with the rest of the time", ("int count = 0, left = 0;", "int count = 0, left = 8;\n    bool on = false;"),
  ("left > 0 && bare_every(1) && --left == 0 && count < 50) strcpy(sent[count++], waiting);",
   "on && bare_every(1) && --left == 0) { strcpy(sent[count++], waiting); on = false; left = 8; }"),
  (".disabled = left > 0", ".disabled = on"), ("left = 8;\n            }", "on = true;\n            }"), ("            if (left > 0) {", "            if (on) {"),
  ("                    left = 0;", "                    on = false;")),
 ("only the last one stays", ("for (int i = 0; i < count; i++) bare_text", "for (int i = count - 1; i >= 0 && i == count - 1; i++) bare_text"))]),

("rectangle", """A calculator for rectangles. There are two sliders, both from 0 to 20 in whole numbers. "Width" is the first slider's own
label, the name that a screen reader says for it, and "Height" is the second one's. At the start the width is 4 and the height is 6.
One text shows the width times the height, "Area: 24" at the start. Another shows the length of all four sides together,
"Perimeter: 20" at the start. Both follow at once when a slider moves.
There is also a checkbox "Square", unticked at the start. As soon as it is ticked, the height becomes the same as the width. While it is
ticked, whichever slider is moved, the other one moves with it. When it is unticked, both keep their values, and each moves alone again.""",
"""expect slider "Width" value "4"
expect slider "Height" value "6"
expect text "Area: 24"
expect text "Perimeter: 20"
expect checkbox "Square" unchecked
click slider "Width"
expect text "Area: 60"
expect text "Perimeter: 32"
key end
expect text "Area: 120"
expect slider "Height" value "6"
click checkbox "Square"
expect checkbox "Square" checked
expect text "Area: 400"
expect text "Perimeter: 80"
click slider "Height"
key home
expect slider "Width" value "0"
expect text "Area: 0"
click slider "Width"
key end
expect slider "Height" value "20"
expect text "Area: 400"
click checkbox "Square"
expect text "Area: 400"
click slider "Height"
key home
expect slider "Width" value "20"
expect text "Perimeter: 40"
""",
[r'''#include "bare.h"

int main(void) {
    int width = 4, height = 6;
    bool square = false;

    bare_window(420, 300, "Rectangle");
    while (bare_frame()) {
        bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 24, .gap = 16) {
            if (bare_slider(&width, 0, 20, .label = "Width", .width = 300) && square) height = width;
            if (bare_slider(&height, 0, 20, .label = "Height", .width = 300) && square) width = height;
            if (bare_checkbox("Square", &square) && square) height = width;
            bare_text(bare_fmt("Area: %d", width * height));
            bare_text(bare_fmt("Perimeter: %d", 2 * (width + height)));
        }
    }
    bare_quit();
    return 0;
}
''', r'''#include "bare.h"
#include <math.h>

static float w = 4, h = 6;

static void side(const char *name, float *value) {
    bare_row(.width = BARE_GROW, .gap = 12, .align = BARE_CENTER) {
        bare_text(name);
        bare_slider(value, 0, 20, .label = name, .width = BARE_GROW);
        bare_text(bare_fmt("%.0f", *value));
    }
}

int main(void) {
    bool square = false;
    bare_window(800, 420, "Rectangles");
    while (bare_frame()) {
        float old_w = w, old_h = h;
        bare_row(.width = BARE_GROW, .height = BARE_GROW, .padding = 24, .gap = 24) {
            bare_column(.gap = 10, .width = 200) {
                bare_text(bare_fmt("Perimeter: %.0f", 2 * roundf(w) + 2 * roundf(h)), .size = 20);
                bare_text(bare_fmt("Area: %.0f", roundf(w) * roundf(h)), .size = 20);
                bare_box(.width = w * 6 + 1, .height = h * 6 + 1, .color = bare_theme()->accent);
            }
            bare_column(.style = &bare_theme()->card, .width = BARE_GROW, .gap = 14) {
                bare_checkbox("Square", &square);
                side("Height", &h);
                side("Width", &w);
            }
        }
        if (square && h != old_h) w = h;
        else if (square && w != old_w) h = w;
        else if (square) h = w;
    }
    bare_quit();
    return 0;
}
''', r'''#include "bare.h"
#include <stdio.h>

int main(void) {
    int width = 4, own_height = 6;
    bool square = false;
    char area[32], around[32];

    bare_window(500, 400, "Rectangle");
    bare_continuous(true);
    while (bare_frame()) {
        int height = square ? width : own_height;
        bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 24, .gap = 16, .align = BARE_CENTER) {
            snprintf(area, sizeof area, "Area: %i", width * height);
            snprintf(around, sizeof around, "Perimeter: %i", width + width + height + height);
            bare_text(area);
            bare_text(around);
            bare_slider(&width, 0, 20, .label = "Width", .width = 260);
            if (bare_slider(&height, 0, 20, .label = "Height", .width = 260)) {
                if (square) width = height;
                own_height = height;
            }
            bool before = square;
            bare_checkbox("Square", &square);
            if (before && !square) own_height = width;
        }
    }
    bare_quit();
    return 0;
}
'''],
[("ticking it changes nothing yet", ('bare_checkbox("Square", &square) && square', 'bare_checkbox("Square", &square) && false')),
 ("the width doesn't follow the height", ("&& square) width = height;", "&& square) height = width;")),
 ("the height doesn't follow the width", ('.label = "Width", .width = 300) && square)', '.label = "Width", .width = 300) && false)')),
 ("they stay tied after it is unticked", ("    bool square = false;\n", "    bool square = false, tied = false;\n"),
  ('.label = "Width", .width = 300) && square)', '.label = "Width", .width = 300) && tied)'), ("&& square) width = height;", "&& tied) width = height;"),
  ('&square) && square) height = width;', '&square) && square) { height = width; tied = true; }')),
 ("the area is worked out before the loop", ("int width = 4, height = 6;", "int width = 4, height = 6, area = width * height;"),
  ('"Area: %d", width * height', '"Area: %d", area')),
 ("only two sides count", ("2 * (width + height)", "width + height")),
 ("the sliders start over in every frame", ("    int width = 4, height = 6;\n", ""),
  ("    while (bare_frame()) {\n", "    while (bare_frame()) {\n        int width = 4, height = 6;\n"))]),

("reader", """A reader for a book with five pages. Only the number of the page is shown, as a text, "Page 1 of 5" at the start.
The button "Next" goes to the next page and is disabled on the last one. "Back" goes to the page before and is disabled on the first one.
There is one bookmark. A text says where it is: "Bookmark: none" at the start, and "Bookmark: page 3" when it is on page 3.
The button "Set bookmark" puts it on the page that is shown, also if it was on another one before. This button is never disabled.
The button "Go to bookmark" shows the page with the bookmark. The bookmark stays where it is. While there is none, or its page
is shown already, "Go to bookmark" is disabled.""",
"""expect text "Page 1 of 5"
expect button "Back" disabled
expect text "Bookmark: none"
expect button "Go to bookmark" disabled
click button "Next"
click button "Next"
expect text "Page 3 of 5"
click button "Set bookmark"
expect text "Bookmark: page 3"
expect button "Set bookmark" enabled
expect button "Go to bookmark" disabled
click button "Next"
click button "Next"
expect text "Page 5 of 5"
expect button "Next" disabled
expect text "Bookmark: page 3"
click button "Go to bookmark"
expect text "Page 3 of 5"
click button "Back"
click button "Set bookmark"
expect text "Bookmark: page 2"
click button "Back"
expect text "Page 1 of 5"
expect button "Back" disabled
click button "Go to bookmark"
expect text "Page 2 of 5"
expect text "Bookmark: page 2"
expect button "Next" enabled
""",
[r'''#include "bare.h"

int main(void) {
    int page = 1, bookmark = 0;

    bare_window(420, 300, "Reader");
    while (bare_frame()) {
        bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 24, .gap = 16) {
            bare_text(bare_fmt("Page %d of 5", page), .size = 24);
            bare_row(.gap = 8) {
                if (bare_button("Back", .disabled = page == 1).clicked) page--;
                if (bare_button("Next", .disabled = page == 5).clicked) page++;
            }
            bare_text(bookmark ? bare_fmt("Bookmark: page %d", bookmark) : "Bookmark: none");
            if (bare_button("Set bookmark").clicked) bookmark = page;
            if (bare_button("Go to bookmark", .disabled = bookmark == 0 || bookmark == page).clicked) page = bookmark;
        }
    }
    bare_quit();
    return 0;
}
''', r'''#include "bare.h"

#define PAGES 5
static bool marked[PAGES];
static int at;

static int mark(void) {
    for (int i = 0; i < PAGES; i++) if (marked[i]) return i;
    return -1;
}

int main(void) {
    bare_window(760, 520, "Book");
    while (bare_frame()) {
        const BareTheme *t = bare_theme();
        int m = mark();
        bare_row(.width = BARE_GROW, .height = BARE_GROW) {
            bare_column(.width = 220, .height = BARE_GROW, .padding = 16, .gap = 10, .color = t->surface) {
                if (m < 0) bare_text("Bookmark: none");
                else bare_textf("Bookmark: page %d", m + 1);
                bool go = bare_button("Go to bookmark", .disabled = m < 0 || m == at).clicked;
                bool set = bare_button("Set bookmark").clicked;
                if (go) at = m;
                if (set) for (int i = 0; i < PAGES; i++) marked[i] = i == at;
            }
            bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 30, .gap = 20, .align = BARE_CENTER) {
                bare_text("The book", .style = &t->title);
                bare_column(.style = &t->card, .width = BARE_GROW, .height = BARE_GROW, .align = BARE_CENTER, .justify = BARE_CENTER)
                    bare_text(bare_fmt("Page %d of %d", at + 1, PAGES));
                bare_row(.width = BARE_GROW) {
                    if (bare_button("Back", .disabled = !at).clicked) at--;
                    bare_box(.width = BARE_GROW);
                    if (bare_button("Next", .disabled = at + 1 >= PAGES).clicked) at++;
                }
            }
        }
    }
    bare_quit();
    return 0;
}
''', r'''#include "bare.h"
#include <stdio.h>

int main(void) {
    int page = 1, saved = 1;
    char bookmark[32] = "Bookmark: none";
    bool any = false;

    bare_window(360, 420, "Reader");
    bare_continuous(true);
    while (bare_frame()) {
        BareState set, go, back, next;
        bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 20, .gap = 12) {
            set = bare_button("Set bookmark", .width = BARE_GROW);
            go = bare_button("Go to bookmark", .width = BARE_GROW, .disabled = !any || saved == page);
            next = bare_button("Next", .width = BARE_GROW, .disabled = page > 4);
            back = bare_button("Back", .width = BARE_GROW, .disabled = page < 2);
            bare_text(bookmark, .color = bare_theme()->muted);
            bare_textf("Page %d of 5", page);
        }
        if (next.clicked) page++;
        if (back.clicked) page--;
        if (go.clicked) page = saved;
        if (set.clicked) {
            saved = page, any = true;
            snprintf(bookmark, sizeof bookmark, "Bookmark: page %d", saved);
        }
    }
    bare_quit();
    return 0;
}
'''],
[("the bookmark moves along with the page", ("int page = 1, bookmark = 0;", "int page = 1, bookmark = 0;\n    bool marked = false;"),
  ('bookmark ? bare_fmt("Bookmark: page %d", bookmark)', 'marked ? bare_fmt("Bookmark: page %d", page)'),
  ("bookmark = page;", "{ bookmark = page; marked = true; }")),
 ("the bookmark can't be moved", ('"Set bookmark").clicked)', '"Set bookmark").clicked && !bookmark)')),
 ("Set bookmark is disabled on its page", ('"Set bookmark")', '"Set bookmark", .disabled = bookmark == page)')),
 ("the bookmark is gone once it was used", (".clicked) page = bookmark;", ".clicked) { page = bookmark; bookmark = 0; }")),
 ("Go to bookmark is enabled on its page", ("bookmark == 0 || bookmark == page", "bookmark == 0")),
 ("the last page is never reached", (".disabled = page == 5", ".disabled = page == 4")),
 ("it goes on after the last page", ('"Next", .disabled = page == 5)', '"Next")')),
 ("the bookmark is lost in every frame", ("int page = 1, bookmark = 0;", "int page = 1;"),
  ("    while (bare_frame()) {\n", "    while (bare_frame()) {\n        int bookmark = 0;\n"))]),

("books", """Lending books. There are three books: Dune, Emma and Ulysses. Each has a text that says where it is, "Dune: here", "Emma: here" and
"Ulysses: here" at the start, and one button at a time. While a book is here, that is "Borrow Dune", "Borrow Emma" or
"Borrow Ulysses". A click on it lends the book: then the text is "Dune: lent", and the button "Return Dune" is there instead of
"Borrow Dune". A click on "Return Dune" brings the book back. The other two do the same, with "Return Emma" and "Return Ulysses".
No more than two books can be lent at once. While two are lent, the "Borrow" button of the third one is disabled.
A text says how many are lent, "Lent: 0 of 2" at the start.
A button "Return all" brings back all that are lent. It is disabled while none is.""",
"""expect text "Dune: here"
expect text "Lent: 0 of 2"
expect button "Return all" disabled
click button "Borrow Dune"
expect text "Dune: lent"
expect text "Emma: here"
expect button "Borrow Dune" gone
expect button "Borrow Emma" enabled
click button "Borrow Ulysses"
expect text "Ulysses: lent"
expect text "Lent: 2 of 2"
expect button "Borrow Emma" disabled
click button "Return Dune"
expect text "Dune: here"
expect button "Return Dune" gone
expect text "Lent: 1 of 2"
click button "Borrow Emma"
expect text "Emma: lent"
expect button "Borrow Dune" disabled
click button "Return all"
expect text "Emma: here"
expect text "Ulysses: here"
expect text "Lent: 0 of 2"
expect button "Return all" disabled
click button "Borrow Dune"
expect text "Lent: 1 of 2"
click button "Borrow Emma"
expect button "Borrow Ulysses" disabled
click button "Return Emma"
expect text "Emma: here"
expect text "Dune: lent"
click button "Borrow Ulysses"
click button "Return Ulysses"
expect text "Ulysses: here"
""",
[r'''#include "bare.h"

int main(void) {
    const char *names[3] = { "Dune", "Emma", "Ulysses" };
    bool lent[3] = { false, false, false };

    bare_window(480, 360, "Books");
    while (bare_frame()) {
        int count = lent[0] + lent[1] + lent[2];
        bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 24, .gap = 16) {
            for (int i = 0; i < 3; i++) {
                bare_row(.id = BARE_IDI("book", i), .gap = 8, .align = BARE_CENTER) {
                    bare_text(bare_fmt("%s: %s", names[i], lent[i] ? "lent" : "here"));
                    if (lent[i]) {
                        if (bare_button(bare_fmt("Return %s", names[i])).clicked) lent[i] = false;
                    } else if (bare_button(bare_fmt("Borrow %s", names[i]), .disabled = count == 2).clicked) lent[i] = true;
                }
            }
            bare_text(bare_fmt("Lent: %d of 2", count));
            if (bare_button("Return all", .disabled = count == 0).clicked) lent[0] = lent[1] = lent[2] = false;
        }
    }
    bare_quit();
    return 0;
}
''', r'''#include "bare.h"
#include <stdio.h>

typedef struct { const char *title; bool out; } Book;
static Book books[] = { { "Dune", false }, { "Emma", false }, { "Ulysses", false } };
static int out;

static void card(Book *b) {
    char line[40], action[40];
    snprintf(line, sizeof line, "%s: %s", b->title, b->out ? "lent" : "here");
    snprintf(action, sizeof action, "%s %s", b->out ? "Return" : "Borrow", b->title);
    bare_column(.id = BARE_ID(b->title), .style = &bare_theme()->card, .width = BARE_GROW, .gap = 12) {
        bare_text(b->title, .style = &bare_theme()->heading);
        bare_text(line);
        if (bare_button(action, .disabled = !b->out && out >= 2).clicked) {
            b->out = !b->out;
            out += b->out ? 1 : -1;
        }
    }
}

int main(void) {
    bare_window(800, 400, "Library");
    while (bare_frame()) {
        bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 20, .gap = 20) {
            bare_row(.width = BARE_GROW, .gap = 20, .align = BARE_CENTER) {
                bare_textf("Lent: %d of %d", out, 2);
                if (bare_button("Return all", .disabled = out == 0).clicked) {
                    for (int i = 0; i < 3; i++) books[i].out = false;
                    out = 0;
                }
            }
            bare_row(.width = BARE_GROW, .gap = 20) for (int i = 0; i < 3; i++) card(&books[i]);
        }
    }
    bare_quit();
    return 0;
}
''', r'''#include "bare.h"

static bool dune, emma, ulysses;

static void book(const char *borrow, const char *give_back, const char *here, const char *away, bool *lent, bool full) {
    bool change = false;
    bare_row(.width = BARE_GROW, .padding = 6, .justify = BARE_SPACE_BETWEEN, .align = BARE_CENTER) {
        if (*lent) change = bare_button(give_back).clicked;
        if (!*lent) change = bare_button(borrow, .disabled = full).clicked;
        if (change) *lent = !*lent;
        bare_text(*lent ? away : here);
    }
}

int main(void) {
    bare_window(420, 420, "Books");
    bare_continuous(true);
    while (bare_frame()) {
        int n = dune + emma + ulysses;
        bool full = n > 1;
        bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 24, .gap = 10) {
            if (bare_button("Return all", .disabled = !n).clicked) dune = emma = ulysses = false;
            bare_text(n == 0 ? "Lent: 0 of 2" : n == 1 ? "Lent: 1 of 2" : "Lent: 2 of 2");
            bare_column(.id = BARE_ID("books"), .width = BARE_GROW, .height = BARE_GROW, .scroll = BARE_SCROLL_Y) {
                book("Borrow Ulysses", "Return Ulysses", "Ulysses: here", "Ulysses: lent", &ulysses, full);
                book("Borrow Emma", "Return Emma", "Emma: here", "Emma: lent", &emma, full);
                book("Borrow Dune", "Return Dune", "Dune: here", "Dune: lent", &dune, full);
            }
        }
    }
    bare_quit();
    return 0;
}
'''],
[("a third book can be lent", (", .disabled = count == 2)", ")")),
 ("the third button has no limit", (".disabled = count == 2)", ".disabled = count == 2 && i < 2)")),
 ("each Return brings back the first one", (".clicked) lent[i] = false;", ".clicked) lent[0] = false;")),
 ("all three are one", ("int count = lent[0] + lent[1] + lent[2];", "int count = lent[0];"), ("lent[i] = true;", "lent[0] = lent[1] = lent[2] = true;")),
 ("the count only grows", ("        int count = lent[0] + lent[1] + lent[2];\n", ""), ("    bare_window(480", "    int count = 0;\n    bare_window(480"),
  ("lent[i] = true;", "{ lent[i] = true; count++; }")),
 ("Return all leaves the last one", ("lent[0] = lent[1] = lent[2] = false;", "lent[0] = lent[1] = false;")),
 ("Return all is never disabled", ('"Return all", .disabled = count == 0)', '"Return all")')),
 ("Return is disabled too", ('bare_fmt("Return %s", names[i]))', 'bare_fmt("Return %s", names[i]), .disabled = count == 2)')),
 ("the Borrow button stays", ("                    } else if (bare_button", "                    }\n                    if (bare_button"))]),
]
