/* What `bare test` explains: controls that got no room, keys that a focused element took, what is drawn only once. The first argument says which. */
#include "bare.h"
#include <string.h>
#include <time.h>

static float volume = 50;
static char celsius[32], note[64];

static void box(void) { bare_box(.width = 20, .height = 20, .color = BARE_RGB(60, 90, 60)); }

/* The row is as large as its content, so BARE_GROW adds nothing to the slider or the field in it. */
static void cramped(void) {
    static bool muted;
    bare_row(.gap = 16) {
        if (bare_button("Mute").clicked) muted = !muted;
        bare_slider(&volume, 0, 100, .label = "Volume", .width = BARE_GROW);
    }
    bare_row(
        .gap = 16)   /* over several lines: which one is said is the compiler's choice */
    {
        box();
        bare_input(note, sizeof note, .label = "Note", .width = BARE_GROW);
    }
    bare_text(muted ? "Muted" : "Playing", .size = 14);
}

/* Beside a control without room: a key that a field takes from the app. */
static void cramped_and_key(void) {
    static char name[32];
    static bool saved;
    cramped();
    bare_input(name, sizeof name, .label = "Name", .width = 200);
    if (bare_key_pressed(BARE_KEY_S)) saved = true;
    if (saved) bare_text("Saved", .size = 14);
}

/* Plants that Enter should add, but the field takes it: the next one is typed behind the first. `right` reads .submitted. */
static void plants(bool right) {
    static char plant[64], other[32];
    static int count;
    bool enter = bare_input(plant, sizeof plant, .label = "Plant", .width = 200).submitted;
    if (!right) enter = bare_key_pressed(BARE_KEY_ENTER);
    if ((bare_button("Add").clicked || enter) && plant[0]) count++, plant[0] = 0;
    bare_input(other, sizeof other, .label = "Other", .width = 200);
    bare_text(bare_fmt("%d plants", count), .size = 14);
    static bool rare, help;
    bare_checkbox("Rare", &rare);
    if (bare_button("Help").clicked) help = !help;
    if (help) bare_text("Manual", .size = 14);
}

/* Enter works here, though the key is asked for as well, and the text stays in the field. The answer is above it, so it comes a frame later. */
static void finds(bool quiet) {
    static char what[64];
    static int length;
    bare_text(bare_fmt("length %d", quiet ? 0 : length), .size = 14);
    bool enter = bare_input(what, sizeof what, .label = "Find", .width = 200).submitted;
    if (quiet) enter = enter || bare_key_pressed(BARE_KEY_ENTER);
    else if (bare_key_pressed(BARE_KEY_ENTER)) enter = true;
    if (enter || bare_button("Search").clicked) length = (int)strlen(what);
}

/* A name that has to be cut, right behind a quote. */
static void long_name(void) {
    static char text[32], name[200];
    memset(name, 'x', 149);
    strcpy(name + 149, "\"yyyyyyyy");
    bare_input(text, sizeof text, .label = name, .id = BARE_ID("long"), .width = 200);
    if (bare_key_pressed(BARE_KEY_S)) bare_text("Saved", .size = 14);
}

/* Controls that are small for other reasons, or not at all, and things that may well be. */
static void roomy(void) {
    static float balance = 50, tiny = 50, column = 50;
    static char wide[32], hinted[32], tall[64];
    bare_row(.width = BARE_GROW) { bare_slider(&balance, 0, 100, .label = "Balance", .width = BARE_GROW); }
    bare_row(.width = 300) { bare_input(wide, sizeof wide, .label = "Wide", .width = BARE_GROW); }
    bare_row() { bare_input(hinted, sizeof hinted, .label = "Hinted", .width = BARE_GROW, .placeholder = "something long enough"); }
    bare_row() {
        box();
        bare_box(.width = BARE_GROW, .height = 20);   /* a spacer */
    }
    bare_column() { bare_input(tall, sizeof tall, .label = "Tall", .multiline = true, .width = 200, .height = BARE_GROW); }
    bare_slider(&tiny, 0, 100, .label = "Tiny", .width = 10);
    bare_column() { bare_slider(&column, 0, 100, .label = "Column", .width = BARE_GROW); }
}

/* A stopwatch, as a model writes it: nothing draws a frame when a second has passed. */
static void timer(bool wakes) {
    static time_t start;
    if (wakes) bare_every(1);
    if (bare_button("Start").clicked) start = time(NULL);
    bare_text(bare_fmt("Time: %d s", start ? (int)(time(NULL) - start) : 0), .size = 14);
    static float v = 50;
    bare_row() { bare_slider(&v, 0, 100, .label = "Volume", .width = BARE_GROW); }
}

/* A quiz, as a model writes it: `runaway` adds to the score in every frame after the answer. */
static void quiz(const char *how) {
    static bool answered;
    static int score, shown, frames;
    static double start;
    bool runaway = !strcmp(how, "runaway") || !strcmp(how, "runaway-every"), stopwatch = !strcmp(how, "stopwatch");
    bool clicked = bare_button("Paris").clicked;
    (void)bare_button("Skip");
    if (clicked) answered = true, start = bare_time();
    if (!strcmp(how, "score") && clicked) score++;
    if (runaway && answered) score++;
    if (!strcmp(how, "score-every") && clicked) score++;           /* worked out wrong, and another thing wakes the app */
    if (!strcmp(how, "score-every")) bare_every(1);
    if (!strcmp(how, "runaway-every")) bare_every(1);
    if (!strcmp(how, "always")) score++, bare_wake();              /* moves without a click too */
    if (!strcmp(how, "counts-up") && answered && shown < 40) score = ++shown, bare_wake_in(0);   /* an animation of the app's own */
    if (!strcmp(how, "started") && frames++ < 6) score++;          /* before anything was clicked */
    if (stopwatch) bare_text(bare_fmt("Time: %.2f s", answered ? bare_time() - start : 0), .size = 14);   /* nothing asks for its frames */
    else bare_text(bare_fmt("Score: %d of 3", score), .size = 14);
    bare_text("Score: none of 3", .size = 14);
    bare_slider(&volume, 0, 100, .label = "Volume", .width = 200);
    bare_text(bare_fmt("Volume: %d", (int)volume), .size = 14);
    bare_input(note, sizeof note, .label = "Note", .width = 200);
    bare_text(bare_fmt("%d letters", (int)strlen(note)), .size = 14);
}

/* Three seconds after the click it says so, and one thing or another brings the frame that shows it, or nothing does. */
static bool time_is_up;

static void alarm_clock(const char *how) {
    static double start = -1;
    static bool plain;
    if (bare_button("Start").clicked) start = bare_time();
    bool over = time_is_up = start >= 0 && bare_time() - start > 3;
    if (!strcmp(how, "every")) bare_every(1);
    if (!strcmp(how, "wake-in") && start >= 0 && !over) bare_wake_in(3.1f);
    if (!strcmp(how, "continuous")) bare_continuous(true);
    if (!strcmp(how, "late-every") && over) bare_every(1);   /* asked for only by the frame that nobody asked for */
    if (!strcmp(how, "woken") && start >= 0) {   /* half a second after the click there is a wake, as from a thread that has done its part */
        static bool done;
        if (!done && bare_time() - start > 0.5) done = true, bare_wake();
        bare_text(done ? "Done" : "Working", .size = 14);
    }
    if (over) bare_text("Time is up", .size = 14);
    else bare_text("Running", .size = 14);
    bare_box(.width = 100, .height = 20, .color = over ? BARE_RGB(200, 60, 60) : BARE_RGB(60, 60, 60), .animate = BARE_EASE(0.3f, BARE_EASE_OUT));
    bare_input(note, sizeof note, .label = "Note", .width = 200);
    if (bare_button("Switch").clicked) plain = !plain;
    bare_text(plain ? "Plain" : "Bright", .size = 14);
}

/* Bare's own fields, in the find bar of an editor. */
static void editor(void) {
    static BareDoc *doc;
    static int found;
    if (!doc) doc = bare_doc_create();
    bare_editor(doc, .width = 500, .height = 300);
    if (bare_key_pressed(BARE_KEY_ENTER)) found++;
    bare_text(bare_fmt("found %d", found), .size = 14);
}

/* A converter, as a model writes it: Enter, or the button. */
static void keys(const char *how) {
    static char answer[64] = "nothing";
    static int deleted;
    BareState in = bare_input(celsius, sizeof celsius, .label = "Celsius", .width = 200, .read_only = !strcmp(how, "readonly"));
    bare_input(note, sizeof note, .label = "Note", .multiline = true, .width = 200);
    bool go = bare_button("Convert").clicked;
    if (!strcmp(how, "enter") && bare_key_pressed(BARE_KEY_ENTER)) go = true;
    if (!strcmp(how, "letter") && bare_key_down(BARE_KEY_S)) go = true;
    /* asks both ways: the second one gets it */
    if (!strcmp(how, "both") && (bare_key_pressed(BARE_KEY_ENTER) || bare_key_down(BARE_KEY_ENTER))) go = true;
    if (in.submitted && !strcmp(how, "submitted")) go = true;
    /* works, though the key is asked for in vain first */
    if (!strcmp(how, "either") && (bare_key_pressed(BARE_KEY_ENTER) || in.submitted)) go = true;
    if (!strcmp(how, "readonly") && bare_key_pressed(BARE_KEY_ENTER)) go = true;
    if (!strcmp(how, "comma") && bare_key_pressed(BARE_KEY_COMMA)) go = true;
    if (!strcmp(how, "tab") && bare_key_pressed(BARE_KEY_TAB)) go = true;
    if (go) strcpy(answer, "converted");
    if (bare_button("Delete all").clicked) deleted++;
    if (!strcmp(how, "escape") && bare_key_pressed(BARE_KEY_ESCAPE)) strcpy(answer, "closed");
    bare_slider(&volume, 0, 100, .label = "Level", .width = 200);
    bare_text(answer, .size = 14);
    bare_text(bare_fmt("deleted %d", deleted), .size = 14);
}

/* What is drawn for one frame by mistake, as a model writes it, and what leaves at once for another reason. */
static void once(void) {
    static bool kept, loading, saved, news, left;
    static char word[32], name[32];
    static double toast = -1;
    bool local = false;   /* starts over in every frame */
    if (bare_button("Delete").clicked) {
        bare_text("Are you sure?", .size = 14);
        bare_row(.gap = 8) {
            if (bare_button("Yes").clicked) kept = true;
            (void)bare_button("No");
        }
    }
    if (bare_button("Local").clicked) local = true;
    if (local) bare_text("Local question", .size = 14);
    if (bare_input(name, sizeof name, .label = "Name", .width = 200).submitted) bare_text("Sent", .size = 14);
    if (bare_input(word, sizeof word, .label = "Word", .width = 200).changed) bare_text("Edited", .size = 14);
    if (!strcmp(word, "a")) bare_text("Ant", .size = 14);
    if (bare_checkbox("News", &news)) bare_text("Changed", .size = 14);
    if (bare_key_pressed(BARE_KEY_F5)) bare_text("Refreshed", .size = 14);
    if (bare_key_down(BARE_KEY_F6)) bare_text("Scores", .size = 14);
    BareState hold = bare_button("Hold");
    if (hold.pressed) bare_text("Held", .size = 14);
    if (hold.hovered) bare_text("A tip", .size = 14);
    if (bare_button("Toast").clicked) toast = bare_time();
    if (toast >= 0 && bare_time() - toast < 2) bare_text("Copied", .size = 14), bare_wake_in(0.1f);
    if (bare_button("Leave").clicked) left = true;
    if (!left) bare_text("Until then", .size = 14);
    /* the frame after the one that says so does the work */
    if (loading) loading = false, saved = true;
    if (bare_button("Load").clicked) loading = true;
    bare_text(loading ? "Loading" : saved ? "Loaded" : "Nothing yet", .size = 14);
    bare_text(kept ? "Yes was clicked" : "Waiting", .size = 14);
}

/* What the app itself takes back in its next frame: nothing here is drawn once by mistake. */
static void steps(void) {
    static bool computer, saving, saved, second, other;
    static char item[32];
    if (computer) computer = false;
    if (bare_button("Move").clicked) computer = true;
    bare_text(computer ? "Computer's turn" : "Your turn", .size = 14);
    if (second) second = false;
    if (bare_button("Pass").clicked) second = true;
    bare_text(second ? "Player 2" : "Player 1", .size = 14);
    if (other) other = false;
    if (bare_button("Swap").clicked) other = true;
    bare_text(other ? "b" : "a", .size = 14);
    if (saving) saving = false, saved = true;
    if (bare_button("Save").clicked) saving = true;
    if (saving) bare_text("Saving...", .size = 14);
    bare_box(.width = 10, .height = 100);
    if (saved) bare_text("All saved", .size = 14);
    if (bare_key_down(BARE_KEY_SHIFT)) bare_text("Shift is held", .size = 14);
    if (bare_input(item, sizeof item, .label = "Item", .width = 200).submitted) bare_text("Added", .size = 14);
}

/* Boxes in boxes. `scroll`: with the .scroll that the hint asks for. false: it is none of these. */
static bool small_nested(const char *how, bool scroll) {
    BareScroll y = scroll ? BARE_SCROLL_Y : BARE_SCROLL_NONE, x = scroll ? BARE_SCROLL_X : BARE_SCROLL_NONE;
    if (!strncmp(how, "pages", 5)) {   /* a sidebar and a page */
        bare_row(.width = BARE_GROW, .height = strcmp(how, "pages-fit") ? BARE_GROW : 0) {
            bare_column(.width = 100, .height = BARE_GROW) { bare_text("Notes", .size = 14); }
            bare_column(.width = BARE_GROW, .height = BARE_GROW, .gap = 10, .scroll = y) {
                bare_box(.width = 60, .height = 200);
                (void)bare_button("Convert", .height = 40);
            }
        }
    } else if (!strncmp(how, "toolbar", 7)) {
        bare_column(.width = BARE_GROW, .height = BARE_GROW) {
            bare_row(.width = BARE_GROW, .gap = 10, .scroll = x) {
                for (int i = 0; i < 3; i++) (void)bare_button(bare_fmt("Tool %d", i), .width = 90);
                (void)bare_button("Convert", .width = 90);
            }
            bare_text("Page", .size = 14);
        }
    } else if (!strncmp(how, "group", 5)) {   /* the inner column is as large as its content */
        bare_column(.width = BARE_GROW, .height = BARE_GROW, .scroll = y) {
            bare_column(.gap = 10) {
                bare_box(.width = 60, .height = 200);
                (void)bare_button("Convert", .height = 40);
            }
        }
    } else if (!strcmp(how, "low")) {   /* its content sticks out of the inner column, below the box that comes next */
        bare_column(.width = BARE_GROW, .height = BARE_GROW) {
            bare_column(.height = 60) {
                bare_box(.width = 60, .height = 200);
                (void)bare_button("Convert", .height = 40);
            }
            bare_box(.width = 60, .height = 300);
        }
    } else if (!strcmp(how, "middle")) {   /* the upper part of a centred child can't be scrolled to */
        bare_row(.width = BARE_GROW, .height = BARE_GROW, .align = BARE_CENTER) {
            bare_column() {
                bare_box(.width = 60, .height = 160);
                (void)bare_button("Convert", .height = 40);
                bare_box(.width = 60, .height = 500);
            }
        }
    } else return false;
    return true;
}

/* A window that is too small for what is in it. */
static void small(const char *how) {
    static char text[32];
    size_t n = strlen(how);
    if (small_nested(how, n > 7 && !strcmp(how + n - 7, "-scroll"))) return;
    float grow = strcmp(how, "fit") ? BARE_GROW : 0;
    if (!strcmp(how, "wide")) {
        bare_row(.width = BARE_GROW, .height = BARE_GROW, .padding = 24, .gap = 16) {
            bare_box(.width = 270, .height = 40, .color = BARE_RGB(60, 60, 60));
            (void)bare_button("Convert", .width = 90);
        }
        return;
    }
    if (!strcmp(how, "drawer")) {   /* put there on purpose */
        bare_column(.position = BARE_ABSOLUTE, .y = 160) { (void)bare_button("Convert"); }
        return;
    }
    if (!strcmp(how, "window-high")) bare_box(.width = 20, .height = bare_window_size().y);   /* no window is large enough */
    if (!strcmp(how, "percent")) bare_box(.width = 20, .height = BARE_PERCENT(100));
    bool clip = !strcmp(how, "clip");
    bare_column(.width = BARE_GROW, .height = grow, .padding = 24, .gap = 16, .clip = clip,
                .scroll = !strcmp(how, "scroll") ? BARE_SCROLL_Y : BARE_SCROLL_NONE) {
        bare_box(.width = 100, .height = !strcmp(how, "huge") ? 3000.0f : !strcmp(how, "tall") ? 764.0f : 60.0f, .color = BARE_RGB(60, 60, 60));
        bare_input(text, sizeof text, .label = "Celsius", .width = 200, .height = 40);
        (void)bare_button("Convert", .height = 40);
        bare_text("Result", .size = 20, .line_height = 1);
    }
}

int main(int argc, char **argv) {
    const char *how = argc > 1 ? argv[1] : "";
    bool is_small = !strncmp(how, "small-", 6);
    if (!bare_window(is_small ? 300 : 600, is_small ? 150 : 700, "Hints")) return 1;
    BareWindow second = strcmp(how, "alarm-windows") ? 0 : bare_window_new(.width = 200, .height = 100, .title = "Second");
    while (bare_frame()) {
        if (is_small) { small(how + 6); continue; }
        bare_column(.padding = 20, .gap = 10) {
            if (!strcmp(how, "cramped")) cramped();
            else if (!strcmp(how, "roomy")) roomy();
            else if (!strcmp(how, "cramped-key")) cramped_and_key();
            else if (!strncmp(how, "plants", 6)) plants(!strcmp(how, "plants-right"));
            else if (!strncmp(how, "finds", 5)) finds(!strcmp(how, "finds-quietly"));
            else if (!strcmp(how, "long-name")) long_name();
            else if (!strcmp(how, "broken")) {   /* Bare complains after Mute */
                static bool muted;
                cramped();
                if (bare_button("Break").clicked) muted = true;
                if (muted) for (int i = 0; i < 2; i++) bare_box(.id = BARE_ID("twice"), .width = 4, .height = 4);
            }
            else if (!strcmp(how, "timer") || !strcmp(how, "ticking")) timer(how[1] == 'i' && how[2] == 'c');
            else if (!strcmp(how, "once")) once();
            else if (!strcmp(how, "steps")) steps();
            else if (!strcmp(how, "editor")) editor();
            else if (!strncmp(how, "quiz-", 5)) quiz(how + 5);
            else if (!strncmp(how, "alarm-", 6)) alarm_clock(how + 6);
            else keys(how);
        }
        if (bare_use(second)) bare_text(time_is_up ? "Time is up" : "Waiting", .size = 14), bare_text("Steady", .size = 14);
    }
    bare_quit();
    return 0;
}
