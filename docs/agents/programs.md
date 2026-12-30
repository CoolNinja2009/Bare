# More programs to copy
First read [the guide](../../agents%20please%20read%20this%20file%20and%20do%20what%20it%20tells.md). These four are complete and tested like the ones there: the second part is the `app.test`.

**Work in a thread.** What takes longer than a few milliseconds, such as a download, would stop the window. Do it in a thread. Only `main` calls Bare: the thread writes its result, sets `state`, and calls `bare_wake()`, the one call that a thread may make. Change `work`, and keep the rest.
```c
/* thread.c */
#include "bare.h"
enum { IDLE, WORKING, DONE };
static int result;   /* the thread writes it before DONE, the window reads it after DONE */
static void work(void);
#ifdef _WIN32
#include <windows.h>
static volatile LONG state;
static void set_state(int now) { InterlockedExchange(&state, now); }
static int  get_state(void) { return (int)InterlockedCompareExchange(&state, 0, 0); }
static DWORD WINAPI entry(void *unused) { (void)unused; work(); return 0; }
static bool start_thread(void) { return CloseHandle(CreateThread(NULL, 0, entry, NULL, 0, NULL)) != 0; }
#else
#include <pthread.h>
static int  state;
static void set_state(int now) { __atomic_store_n(&state, now, __ATOMIC_RELEASE); }
static int  get_state(void) { return __atomic_load_n(&state, __ATOMIC_ACQUIRE); }
static void *entry(void *unused) { (void)unused; work(); return NULL; }
static bool start_thread(void) {
    pthread_t thread;
    return pthread_create(&thread, NULL, entry, NULL) == 0 && pthread_detach(thread) == 0;
}
#endif
/* Runs in the thread. */
static void work(void) {
    int primes = 0;
    for (int n = 2, d; n < 100000; n++) {
        for (d = 2; d * d <= n && n % d; d++) {}
        primes += d * d > n;
    }
    result = primes;
    set_state(DONE);
    bare_wake();
}

int main(void) {
    bare_window(420, 240, "Primes");
    while (bare_frame()) {
        int now = get_state();
        bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 24, .gap = 16) {
            bare_text(now == IDLE ? "Not counted yet" : now == WORKING ? "Counting..." : bare_fmt("%d primes", result), .size = 28);
            if (bare_button("Count", .style = &bare_theme()->primary, .disabled = now == WORKING).clicked) {
                set_state(WORKING);
                if (!start_thread()) set_state(IDLE);
            }
        }
    }
    bare_quit();
}
```
```
# thread.test
expect text "Not counted yet"
click button "Count"
expect text "9592 primes"
expect button "Count" enabled
```
**Opening and saving a file.** The dialog doesn't stop the app: its answer comes in a later frame, from `bare_file_chosen`. `BareDoc` is a text that `bare_editor` edits, with undo and search. Change the document before `bare_editor` is called, as here. Open throws the old text away: in your app, ask first if `bare_doc_modified(doc)`.
```c
/* files.c */
#include "bare.h"

int main(void) {
    BareDoc *doc = bare_doc_create();
    const char *message = "New file";
    bare_window(640, 480, "Notes");
    while (bare_frame()) {
        const char *open = bare_file_chosen(BARE_ID("open")), *save = bare_file_chosen(BARE_ID("save"));
        if (open && *open) {   /* "" is a dialog that was canceled */
            BareDoc *loaded = bare_doc_load(open);
            message = loaded ? "Opened" : "Can't open this file";
            if (loaded) { bare_doc_free(doc); doc = loaded; }
        }
        if (save && *save) message = bare_doc_save(doc, save) ? "Saved" : "Can't save there";
        bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 16, .gap = 12) {
            bare_row(.width = BARE_GROW, .gap = 8, .align = BARE_CENTER) {
                if (bare_button("Open").clicked) bare_file_dialog(BARE_ID("open"), BARE_FILE_OPEN, "Text:txt;md", NULL);
                if (bare_button("Save").clicked) bare_file_dialog(BARE_ID("save"), BARE_FILE_SAVE, "Text:txt;md", "note.txt");
                bare_text(bare_doc_modified(doc) ? "Not saved" : message, .color = bare_theme()->muted);
            }
            bare_editor(doc, .label = "Note", .font = BARE_SANS, .size = 16, .wrap = true);
        }
    }
    bare_doc_free(doc);
    bare_quit();
}
```
```
# files.test
type "Milk" in edit "Note"
expect text "Not saved"
answer-dialog "note.txt"
click button "Save"
expect text "Saved"
type " and bread" in edit "Note"
answer-dialog "note.txt"
click button "Open"
expect text "Opened"
expect edit "Note" value "Milk"
```
**Dragging to sort.** While a row is held, its new place comes from the mouse. Each row has an id of its own, so it glides there.
```c
/* sort.c */
#include "bare.h"

#define ROWS 5
#define HEIGHT 44

int main(void) {
    const char *names[ROWS] = { "Anna", "Ben", "Cleo", "Dan", "Emma" };
    int order[ROWS] = { 0, 1, 2, 3, 4 };   /* which name is at each place */
    bare_window(360, 340, "Sort");
    while (bare_frame()) {
        int from = -1, to = -1;
        bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 24, .gap = 16) {
            bare_text(bare_fmt("%s is first", names[order[0]]), .style = &bare_theme()->heading);
            bare_column(.width = BARE_GROW) {
                float top = bare_this().rect.y;
                for (int place = 0; place < ROWS; place++) {
                    int i = order[place];
                    if (bare_list_item(names[i], false, .id = BARE_IDI("name", i), .height = HEIGHT, .cursor = BARE_CURSOR_MOVE,
                                       .press = { .color = bare_theme()->surface }, .animate_layout = BARE_SPRING_SNAPPY).pressed) {
                        from = place;
                        to = (int)((bare_mouse().y - top) / HEIGHT);
                    }
                }
            }
        }
        if (to >= ROWS) to = ROWS - 1;
        for (int step = to > from ? 1 : -1; from >= 0 && to >= 0 && from != to; from += step) {
            int moved = order[from];
            order[from] = order[from + step], order[from + step] = moved;
        }
    }
    bare_quit();
}
```
```
# sort.test
expect text "Anna is first"
drag list-item "Anna" by 0 88
expect text "Ben is first"
drag list-item "Emma" by 0 -176
expect text "Emma is first"
```
**A dashboard.** There is no grid: the window's width gives the number of columns, and a loop makes a `bare_row` for each line.
```c
/* dashboard.c */
#include "bare.h"

typedef struct { const char *name; int days[7]; } Metric;

static void card(const Metric *m) {
    const BareTheme *t = bare_theme();
    int sum = 0, most = 1;
    for (int d = 0; d < 7; d++) sum += m->days[d];
    for (int d = 0; d < 7; d++) if (m->days[d] > most) most = m->days[d];
    bare_column(.id = BARE_ID(m->name), .style = &t->card, .width = BARE_GROW) {
        bare_text(m->name, .color = t->muted);
        bare_text(bare_fmt("%d", sum), .style = &t->title);
        bare_row(.width = BARE_GROW, .height = 72, .gap = 6, .align = BARE_END) {
            for (int d = 0; d < 7; d++)
                bare_box(.width = BARE_GROW, .height = 72.0f * m->days[d] / most, .radius = 3,
                         .color = d == 6 ? t->accent : t->border, .animate = BARE_SPRING_SMOOTH);
        }
    }
}

int main(void) {
    Metric metrics[] = {
        { "Orders", { 12, 18, 9, 22, 17, 25, 21 } }, { "Visitors", { 310, 280, 350, 400, 390, 420, 450 } },
        { "Returns", { 2, 1, 0, 3, 1, 2, 1 } },      { "Messages", { 8, 5, 9, 4, 7, 6, 3 } },
    };
    bare_window(900, 520, "Dashboard");
    while (bare_frame()) {
        int columns = bare_window_size().x < 700 ? 1 : 2;
        bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 24, .gap = 16, .scroll = BARE_SCROLL_Y) {
            if (bare_button("New order", .style = &bare_theme()->primary).clicked) metrics[0].days[6]++;
            for (int first = 0; first < 4; first += columns)
                bare_row(.width = BARE_GROW, .gap = 16) {
                    for (int i = first; i < first + columns; i++) card(&metrics[i]);
                }
        }
    }
    bare_quit();
}
```
```
# dashboard.test
click button "New order"
expect text "125"
resize 420x1000
expect text "Messages"
```
