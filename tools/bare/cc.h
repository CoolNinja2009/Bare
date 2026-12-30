/* cc.h: `bare cc`, which bare_add_app (cmake/BareApp.cmake) puts before the compiler. */
#pragma once

/* argv as in main, with "cc" at 1. Returns the compiler's exit code; 127: it couldn't be started. */
int bare_cc(int argc, char **argv);
