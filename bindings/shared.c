/* shared.c: bare_shared is made of the static libraries (bindings/CMakeLists.txt), and has no code of its own.
 * This is here because a target needs a source and C needs a declaration in it. */
typedef int bare__shared;
