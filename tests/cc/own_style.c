#include "bare.h"
/* Not a case of its own: test_cc.c asks about these lines. A style without its &, and calls that share a line. */
static const BareBox card = { .radius = 8 };
static struct { BareBox card; } app;
static BareBox make(void) { return card; }
int main(void) {
    int t = 0;


    bare_box(.style = card);









    bare_box(.width = 10, .style = app.card);









    bare_box(.style = bare_theme()->card);









    bare_box(.style = make());









    bare_box(.style = t ? card : app.card);









    t++; bare_input("", 0, .on_submit = 0);
    bare_row(.on_click = 0) { bare_text("Hi", .on_click = 0); } }
