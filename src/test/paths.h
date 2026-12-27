/* paths.h: files of a test, all names UTF-8. A path in a script is relative to the folder where the tool was started, wherever the
 * app has gone since. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

#define BARE_PATH_BYTES 4096        /* the longest path that Bare hands to an app is shorter by the 0 */

typedef enum BarePathKind { BARE_PATH_NONE, BARE_PATH_FILE, BARE_PATH_FOLDER } BarePathKind;

bool         bare__path_env(const char *name, char *out, size_t size);   /* an environment variable. false: not set, empty or too long */
/* BARE_TEST_REPORT (run.h). false: this app was started without one on purpose. If it is missing, this says so and ends the process. */
bool         bare__path_report(char *out, size_t size);
void         bare__path_start(void);                /* before the app does anything: takes the tool's folder from BARE_TEST_FOLDER */
/* The whole path, as a file dialog gives it: with \ on Windows, and no . or .. in it. false: it is too long, or the folder isn't known. */
bool         bare__path_full(const char *path, char *out, size_t size);
BarePathKind bare__path_kind(const char *path);
bool         bare__path_folder(const char *path, char *out, size_t size);   /* the folder it is in. false: it has none */
const char  *bare__path_name(const char *path);     /* what is after the last slash */
bool         bare__path_ends_as_folder(const char *path);   /* in a slash, . or ..: no file is called that */
bool         bare__path_loses_end(const char *path);        /* a name in it ends in a dot or a space, which Windows leaves out: another name */
bool         bare__path_can_be_named(const char *path);   /* a new file can have this name here */
void         bare__path_make_folders(const char *path);   /* those that it is in and that are missing. fopen says if that worked */
FILE        *bare__path_open(const char *path, const char *mode);
