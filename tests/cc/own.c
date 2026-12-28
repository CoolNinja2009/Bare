/* The same mistakes in what the app made itself: Bare has nothing to say about them. */
#include "bare.h"

typedef struct Card { int size; } Card;
typedef struct Task { char text[20]; bool done; } Task;

static int count(void) { return 1; }

int main(void) {
    Card card = { .font_size = 3 };
    Task task = { "a", false };
    const Task *first = &task;
    card.background = 2;
    if (count().clicked) card.size = 1;
    if (task) card.size = 2;
    first->text.done = true;
    count() = 4;
    DrawCard(&card);
    card.size = bare_total(&card);
    card.size = UNKNOWN_SIZE;
    bare_paint(&card);
}

static void bare_paint(Card *card) { card->size = 0; }
static int bare_total(Card *card) { return card->size; }
