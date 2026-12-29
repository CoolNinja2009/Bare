/* cc.c: `bare cc --header PATH/bare.h -- COMPILER ARGS...` runs the compiler. If that works, nothing else happens. If not, it runs once more
 * into a file, and hints with the names that bare.h really has follow what it printed (advice.c). A model that is told only "no member
 * named 'warning'" invents the next name.
 *
 * Twice, because a compiler that writes to a pipe instead of the terminal prints without colours, and in another order. */
#include "cc.h"
#include "advice.h"
#include "names.h"
#include "spawn.h"
#include <stdlib.h>
#include <string.h>

/* `gcc -x c -`: the source comes from stdin, and the first run has read it. A second one would build an empty file, and leave what comes of it.
 * Not recognised: a - inside a response file (@args), and /dev/stdin as the name of a file. */
static bool from_stdin(int compiler, char **argv) {
    for (int i = compiler + 1; argv[i]; i++) if (!strcmp(argv[i], "-")) return true;
    return false;
}

static void tell(int compiler, char **argv, const char *header) {
    char folder[4096], file[4200];
    bool stopped = false;
    if (!header || from_stdin(compiler, argv) || !bare_is_file(header) || !bare_make_folder(folder, sizeof folder)) return;
    snprintf(file, sizeof file, "%s/output.txt", folder);
    char *output = bare_run_rest(compiler, argv, file, &stopped) && !stopped ? bare_read_text(file) : NULL;
    bare_delete_folder(folder);
    if (output) bare_advise(stderr, output, header, argv + compiler);
}

int bare_cc(int argc, char **argv) {
    const char *header = NULL;
    int at = 2;
    if (at + 1 < argc && !strcmp(argv[at], "--header")) header = argv[at + 1], at += 2;
    if (at + 1 >= argc || strcmp(argv[at], "--")) {
        fputs("usage: bare cc --header PATH/bare.h -- COMPILER ARGUMENTS...\n", stderr);
        return 2;
    }
    bool stopped = false;
    int code = bare_run_rest(at + 1, argv, NULL, &stopped);
    if (!code || code == 127 || stopped) return code;
    bare_names_give_up(code);
    tell(at + 1, argv, header);
    return code;
}
