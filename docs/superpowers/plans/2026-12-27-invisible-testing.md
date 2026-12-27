# Invisible Testing Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** `bare test`, `bare tree` and `bare time` drive a complete, unchanged Bare app with nothing on the desktop, plus a real `.disabled` on every box.

**Architecture:** When the environment has `BARE_TEST`, `src/bare.c` picks a headless `BarePlatform` and a CPU `BareRenderer` instead of SDL's. The platform's `poll_events` calls a driver, which runs the script between frames, owns the virtual clock and appends to a report file. A separate command-line program starts the app, enforces the time limit and turns the report into output and an exit code.

**Tech Stack:** C11, CMake, the existing `soft.c` CPU renderer, `stb_image_write.h` (already in the pinned stb archive), no new dependencies.

**Spec:** [docs/superpowers/specs/2026-12-27-invisible-testing-design.md](../specs/2026-12-27-invisible-testing-design.md). Read it first: it has the command table, target and state grammar, output formats and limits. This plan doesn't repeat them.

## Global Constraints

- C11, no C++; `bare_` / `bare__` / `BARE_` names; 4-space indent; files under about 600 lines; comments say why. See `CLAUDE.md`.
- Core (`src/core/`) never includes SDL or platform headers and has no new globals.
- GCC (`build/`) and MSVC (`build-msvc/`) build without warnings. All existing `ctest` suites keep passing.
- Without `BARE_TEST`, behaviour is unchanged; the only cost is one `getenv` when the first window opens.
- No task may show a window on the user's desktop. Until Task 9, run apps only through `ctest` or `bare`. Never run `bench/bench.ps1`.
- `bare_rt` isn't supported: with `BARE_TEST` set it prints one line saying so and `bare_window` fails.
- Exit codes: 0 passed, 1 a check failed, 2 the test couldn't run.
- Work on the branch `invisible-testing`. Commits are by CoolN with no `Co-Authored-By`. Pushing needs the owner's yes each time.

Build and test commands used below (Git Bash, in a subshell because MinGW shadows Python):

```bash
(export PATH="/j/msys/mingw64/bin:$PATH"; cmake --build build && ctest --test-dir build --output-on-failure -j8)
cmake --build build-msvc --config Debug && ctest --test-dir build-msvc -C Debug --output-on-failure -j8
```

"Run the suite" means both lines. `ctest -R NAME` narrows it.

## Review Focus

1. A spinner runs while a thread loads for 1 real second: `expect` must wait and pass (Task 7).
2. A script saved on Windows, with a BOM and CRLF, and names with quotes or non-ASCII letters: parsed as written (Task 5).
3. App, script and picture paths with spaces and non-ASCII letters: everything works (Task 3).
4. The target vanishes or moves between being found and being clicked: a clear failure, never a click on something else (Task 6).
5. The app prints a lot, or prints text that looks like the report: no deadlock, no false pass (Task 3).

## Files

| File | Responsibility |
|---|---|
| `src/backend/headless/headless.h` | Internal interface of the headless pair |
| `src/backend/headless/platform_headless.c` | Virtual windows, clock, clipboard, monitor, dialogs |
| `src/backend/headless/renderer_headless.c` | `soft.c` behind `BareRenderer`; one picture per window |
| `src/core/inspect.c`, `inspect.h` | The element list tests see: accessibility tree plus boxes without a role |
| `src/test/script.c`, `script.h` | Text to commands. Plain C, no Bare state |
| `src/test/target.c`, `target.h` | Matching targets, printing nodes |
| `src/test/run.c`, `run.h` | The driver: settling, actions, checks, report |
| `src/test/clock.h` | One monotonic clock shared by tool and app |
| `tools/bare/main.c`, `report.c`, `time.c` | The command-line tool |
| `tools/bare/spawn.h`, `spawn_win32.c`, `spawn_posix.c` | Starting, limiting and killing the app |
| `tests/apps/*.c` | Small apps for the end-to-end tests |

`tools/` is in `.gitignore`: Task 3 adds the exception `!tools/bare/` (as `tools/*` plus the exception).

---

### Task 1: `.disabled` on every box

**Files:**
- Modify: `include/bare.h` (`BareBox`, interaction group; comment of `BareA11y.disabled`), `src/core/internal.h` (`BareElem`, `BareHit`), `src/core/tree.c`, `hit.c`, `input.c`, `focus.c`, `a11y.c`, `widgets.c`, `field.c`, `docs/GUIDE.md`
- Test: `tests/test_input.c`, `tests/test_widgets.c`, `tests/test_a11y.c`

**Interfaces:**
- Produces: `bool BareBox.disabled`; `bool BareElem.disabled` and `bool BareHit.disabled`, both true when the element or any ancestor is disabled; `bool bare__disabled_here(const BareContext *ctx)` (the open container is disabled).

Decisions:
- A disabled element still blocks what is under it (`bare__hit_find` is unchanged).
- It and its children get no hover, press, click, focus, keys or accessibility click. A click on it reaches no ancestor either, so a disabled button in a clickable card doesn't open the card. Ancestors keep their hover.
- The wheel still scrolls, including inside a disabled scroll box.
- If the focused element becomes disabled, focus is cleared.
- `bare_button`, `bare_checkbox`, `bare_slider`, `bare_list_item` and `bare_input` draw at 0.5 opacity when disabled, once, also when only an ancestor is disabled.

- [ ] **Step 1: Write failing tests** with the existing helpers of each file:
  - `disabled_gets_no_click`: click on it → `clicked`, `hovered`, `pressed` all false.
  - `disabled_blocks_below`: a clickable box under a disabled overlay isn't clicked.
  - `disabled_child_does_not_click_parent`: parent `.clicked` false, parent `.hovered` true.
  - `disabled_parent_disables_children`: a button inside is not clicked and is skipped by Tab.
  - `disabled_loses_focus`: focused, then disabled → `bare_focused(id)` false next frame.
  - `disabled_still_scrolls`: the wheel over it moves its scrolling ancestor.
  - `disabled_button_ignores_space`, `disabled_input_ignores_text` (buffer unchanged).
  - `disabled_a11y`: node `.disabled` true; `BARE_A11Y_CLICK` does nothing.
- [ ] **Step 2: Build; expect** `no member named 'disabled'`.
- [ ] **Step 3: Implement** as decided above.
- [ ] **Step 4: Document** `.disabled` in the GUIDE's interaction section with a two-line example. In `bare.h`, say `BareA11y.disabled` only informs screen readers and `BareBox.disabled` is what an app wants.
- [ ] **Step 5: Run the suite; expect** all pass.
- [ ] **Step 6: Commit** `A box can be disabled: no mouse, keys or focus, for it and what is in it`.

### Task 2: The headless platform and CPU renderer

**Files:**
- Create: `src/backend/headless/headless.h`, `platform_headless.c`, `renderer_headless.c`, `tests/test_headless.c`
- Modify: `src/bare.c` (every use of `bare__sdl3_platform()` and `bare__renderer()`; lines 204-224, 316-325, 415-418), `src/picture.c`, `src/video.c`, `src/backend/contrast_win32.c`, `CMakeLists.txt`, `tests/CMakeLists.txt`

**Interfaces:**
- Produces, in `headless.h`:

```c
typedef struct BareHeadlessOptions { int width, height; float scale; bool gpu, draw_always; } BareHeadlessOptions; /* 0 = the app's */
/* Called by poll_events. Returns how many events it wrote. wait is poll_events' own. */
typedef int (*BareHeadlessTurn)(void *user, double wait, BareEvent *out, void **windows, int max);

bool         bare__headless(void);                       /* BARE_TEST is set and not empty; read once */
void         bare__headless_options(const BareHeadlessOptions *o);   /* before the first window */
BarePlatform bare__headless_platform(void);
BareRenderer bare__headless_renderer(void);
void         bare__headless_drive(BareHeadlessTurn turn, void *user);
void         bare__headless_advance(double seconds);     /* the virtual clock */
bool         bare__headless_rest(double real_seconds);   /* true: bare_wake came */
void         bare__headless_draw_next(void);             /* the next frame is drawn, not only its resources */
const uint32_t *bare__headless_pixels(void *window, int *w, int *h);   /* BGRA of the last drawn frame, NULL if none */
const char  *bare__headless_needs_gpu(void);             /* why this app can't run on the CPU, or NULL */
bool         bare__headless_used_canvas(void);
```

- Produces: `BareContext *bare__window_ctx(void *platform_self)` and `const char *bare__window_title(void *platform_self)` in `bare.c`; `bool bare__pictures_busy(void)`, `bool bare__videos_busy(void)`.

Decisions:
- `platform_headless.c` includes no SDL header. Locks and the wake condition come from `src/thread.h`.
- With no driver set, `poll_events` advances 1/60 s for `wait == 0`, by `wait` for `wait > 0`, and rests for real when `wait < 0`.
- `wake` queues one event with a NULL window and kind `BARE_EVENT_EXPOSE` (`apply` turns it into `touch_all`).
- One monitor, 3840x2160 at the chosen scale, primary, 60 Hz. The first window is focused when it is shown. `native`, `backdrop`, `show_picture`, `pace` and `blur` stay NULL.
- The renderer makes one `BareSoft` for shared resources and one picture per window. `soft.c` keeps one output buffer, so copy it per window. A frame that isn't drawn passes a copy of the list with `cmd_count = 0`.
- `BARE_GPU_READ` or a scene op sets `needs_gpu`, and reads are answered with an empty `BarePixels` so nothing hangs. A canvas op sets `used_canvas`; `soft.c` fills the canvas area with a grey checkerboard.
- In headless mode `bare.c` skips the Beater, the early CPU path, the D3D12 warm-up and the screen-reader bridge, calls `bare__sound_virtual(true)`, and `bare_system_contrast` reports none.

- [ ] **Step 1: Write `tests/test_headless.c`** (links `bare`; sets `BARE_TEST=x` with `_putenv_s` / `setenv` first):
  - `draws_without_a_window`: 200x100 window, one red 50x50 box at the corner → pixel (10,10) is red, (150,50) is the background.
  - `clock_is_virtual`: a 2 s animation ends in under 0.5 real seconds, and `bare_time()` moved by at least 2.
  - `idle_app_wakes_from_a_thread`: `bare_wake()` from a thread gives another frame.
  - `two_windows_have_their_own_pictures`: different colours in each.
  - `canvas_is_a_placeholder`, `read_needs_gpu`.
  - `scale_two_doubles_pixels`: options scale 2 → picture 400x200, `bare_window_size()` still 200x100.
- [ ] **Step 2: Build; expect** a link error for `bare__headless_options`.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** `ctest -R headless`, then the suite. Expect all pass.
- [ ] **Step 5: Commit** `A headless platform: an app runs with no window, on a clock of its own`.
- [ ] **Step 6: Prove it on the other systems.** Ask the owner before pushing. Then `git push -u origin invisible-testing` and `gh workflow run examples.yml --ref invisible-testing` (its release job only runs on main). Expect `headless` to pass on Windows, Linux and macOS. **Don't start Task 4 before this passes**; Task 3 may be written meanwhile.

### Task 3: The `bare` tool starts an app and reports how it ended

**Files:**
- Create: `tools/bare/main.c`, `report.c`, `report.h`, `spawn.h`, `spawn_win32.c`, `spawn_posix.c`, `src/test/run.c`, `run.h`, `src/test/clock.h`, `tests/apps/{plain,crash,hang,early,noisy}.c`, `tests/cli.cmake`
- Modify: `.gitignore`, `CMakeLists.txt` (option `BARE_BUILD_CLI`, target `bare_cli`, `OUTPUT_NAME bare`), `tests/CMakeLists.txt`, `src/bare.c`, `.github/workflows/examples.yml` (leave the test apps out of the package)

**Interfaces:**
- Consumes: `headless.h`.
- Produces:

```c
/* spawn.h */
typedef struct BareSpawn { const char *exe; const char *const *args; int arg_count; const char *const *env; int env_count; /* "NAME=value"; "NAME=" removes it */
                           const char *output; /* file for stdout and stderr */ double timeout; } BareSpawn;
typedef struct BareSpawnResult { bool started, timed_out, crashed; int exit_code; double started_at; long hard_faults; /* -1 = unknown */ } BareSpawnResult;
BareSpawnResult bare_spawn(const BareSpawn *s);

/* run.h */
void bare__test_start(void);   /* from bare.c, before the first headless window: reads the environment and sets the driver */
void bare__test_quit(void);    /* from bare_quit */

/* clock.h */
static inline double bare__clock(void);   /* seconds; QueryPerformanceCounter or CLOCK_MONOTONIC: the same in every process */
```

- Environment: `BARE_TEST` = script file, `BARE_TEST_REPORT` = report file, `BARE_TEST_OPTIONS` = `size=760x560;scale=1.5;gpu;all;time` (any subset).
- Report: UTF-8 lines, each flushed: `begin`, `start N`, `ok N`, `fail N` followed by indented detail lines, `note TEXT`, `tree` followed by indented lines, `mark NAME SECONDS`, `done`.

Decisions:
- `bare__test_start` does nothing unless `BARE_TEST_REPORT` is set too, so `test_headless` (Task 2) keeps its own loop.
- The verdict comes only from the report file. The app's own output goes to another file; its last 20 lines are shown when the app crashes, hangs or ends early.
- No `done` line means failure: exit code 1 if the process ended with commands left, 2 if it crashed or ran out of time. Once `done` is written, a process that doesn't end within 5 s is killed with a note, and the verdict stands.
- Windows: `CreateProcessW` with `lpDesktop` set to a new, never shown desktop, `CREATE_NO_WINDOW`, `SetErrorMode` against crash dialogs, and a job object that kills child processes too. POSIX: `posix_spawn` in its own process group; Linux removes `DISPLAY` and `WAYLAND_DISPLAY`.
- `main.c` uses wide arguments on Windows and UTF-8 inside. `build/bin/widgets` also finds `widgets.exe`.

- [ ] **Step 1: Write `tests/cli.cmake`**, a script taking `-DBARE -DAPP -DARGS -DEXIT -DMATCH -DNOT_MATCH`, which fails unless the exit code and output match. Register these with `add_test`, using an empty script:
  - `cli_plain` → 0; `cli_crash` → 2, output has `crashed`; `cli_hang` with `--timeout 2` → 2, `timed out`; `cli_early` (returns from `main` before any frame) → 1.
  - `cli_noisy` (prints 5 MB and the line `done`, then crashes) → 2.
  - `cli_path`: `plain` copied to a folder named `täst app` → 0.
  - `cli_missing`: no such file → 2, output names the path.
- [ ] **Step 2: Run** `ctest -R cli_`; expect failures because `bare_cli` doesn't exist.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run the suite; expect** all pass.
- [ ] **Step 5: Commit** `The bare tool starts an app unseen and says how it ended`.

### Task 4: What a test sees

**Files:**
- Create: `src/core/inspect.c`, `inspect.h`, `src/test/target.c`, `target.h`, `tests/test_inspect.c`
- Modify: `src/core/id.c`, `src/core/internal.h` (`BareShared`), `src/core/a11y.c`, `CMakeLists.txt`, `tests/CMakeLists.txt`

**Interfaces:**
- Consumes: `BareElem.disabled` (Task 1).
- Produces:

```c
/* inspect.h */
typedef struct BareSeen {
    BareId id; int parent;            /* index of the nearest listed ancestor, -1 */
    BareRole role;                    /* 0: a box without a role */
    const char *name, *value, *id_name;   /* NULL = none; id_name "#room[1]" */
    BareRect rect, visible;           /* visible: the part its clipping ancestors leave */
    bool checked, mixed, selected, focused, disabled, only_a11y_disabled, clickable, password, text;
    float now, min, max;
    const char *file; int line;
    int hit;                          /* index in ctx->hits */
} BareSeen;
typedef struct BareSeenList { const BareSeen *at; int count; } BareSeenList;
BareSeenList bare__inspect(BareContext *ctx, bool all);   /* after bare_ctx_end; valid until the next call */
void         bare__name_ids(BareContext *ctx, bool on);   /* remember the names given to bare_id and bare_id_index */

/* target.h */
typedef struct BareTarget { BareRole role; bool any_box; char name[256], id[128]; bool has_name, has_index; uint32_t index;
                            struct BareTarget *in; } BareTarget;
int         bare__find(const BareSeenList *l, const BareTarget *t, int *out, int max);   /* number of matches */
void        bare__seen_print(const BareSeenList *l, int i, bool indent, char *out, size_t size);
const char *bare__role_name(BareRole r);   /* "list-item"; bare__role_from("list-item") is the reverse, 0 = unknown */
BareRole    bare__role_from(const char *name);
```

Decisions:
- Listed by default: every accessibility node, plus boxes with an explicit ID or for which `hit.c`'s `reacts` is true for a reason other than scrolling. `all` adds the rest.
- `#room[1]` matches by `bare_id_index("room", 1)`, never by the name table; the table is only for printing. It hangs off `BareShared`, is off by default and costs nothing then.
- A password's value is NULL everywhere.
- Roles print as lower case with `-`; a box without a role is `box`.

- [ ] **Step 1: Write `tests/test_inspect.c`** on a headless context. Screen: two rows `#todo[0]`, `#todo[1]`, each with a text and a "Delete" button; a checkbox; a slider without a name; a password field; a role-less clickable `#card`; a list item "Kitchen".
  - `prints_like_the_spec`: exact lines for the checkbox, slider (ending `! no name: give it .a11y.label`) and `box #card "…" clickable?`.
  - `finds`: `button "Delete"` → 2; the same in `#todo[1]` → 1; `edit "Name" #name` → 1, and with a wrong ID → 0; `slider in #volume` where the slider itself is `#volume` → 1; `text "Kitchen"` → 0.
  - `password_is_hidden`, `a11y_disabled_is_marked` (prints `disabled?`), `visible_part_is_clipped`.
- [ ] **Step 2: Build; expect** a missing header.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run the suite; expect** all pass.
- [ ] **Step 5: Commit** `Tests see the elements of a frame by role, name and ID`.

### Task 5: The script parser

**Files:**
- Create: `src/test/script.c`, `script.h`, `tests/test_script.c`; Modify: `CMakeLists.txt`, `tests/CMakeLists.txt`

**Interfaces:**
- Consumes: `BareTarget`, `bare__role_from`.
- Produces:

```c
typedef enum BareCommandKind { BARE_CMD_CLICK = 1, BARE_CMD_DOUBLE, BARE_CMD_RIGHT, BARE_CMD_HOVER, BARE_CMD_TYPE, BARE_CMD_KEY,
    BARE_CMD_SCROLL_BY, BARE_CMD_SCROLL_TO, BARE_CMD_DRAG_TO, BARE_CMD_DRAG_BY, BARE_CMD_WAIT, BARE_CMD_RESIZE, BARE_CMD_DROP,
    BARE_CMD_ANSWER, BARE_CMD_CLOSE, BARE_CMD_WINDOW, BARE_CMD_EXPECT, BARE_CMD_EXPECT_EXIT, BARE_CMD_SHOT, BARE_CMD_TREE } BareCommandKind;
typedef enum BareWant { BARE_WANT_VISIBLE = 0, BARE_WANT_GONE, BARE_WANT_ABSENT, BARE_WANT_CHECKED, BARE_WANT_UNCHECKED,
    BARE_WANT_SELECTED, BARE_WANT_FOCUSED, BARE_WANT_ENABLED, BARE_WANT_DISABLED, BARE_WANT_VALUE, BARE_WANT_CONTAINS, BARE_WANT_COUNT } BareWant;
typedef struct BareCommand { BareCommandKind kind; int line; const char *source; BareTarget target, to; bool has_target;
    BareWant want; const char *text; float x, y; int key, mods; } BareCommand;
typedef struct BareScript { BareCommand *at; int count; char error[512]; int error_line; } BareScript;
bool bare__script_parse(const char *text, size_t size, BareScript *out);   /* false: error and error_line are set */
void bare__script_free(BareScript *s);
```

- The tool parses before starting the app, so a bad script exits with 2 at once.
- Errors teach: they give the wrong text, a correct form, and the nearest known word when it is within 2 edits. For example `line 3: unknown command "press". Did you mean: key ctrl+s, or click button "Save"?` Words to map: `press`, `tap`, `select` → `click`; `assert`, `check`, `verify` → `expect`; `fill`, `enter` → `type`; `sleep` → `wait`; `is checked` → `checked`.
- Strings use `"`; `\"` and `\\` are escapes. `;` and `#` inside a string are text.

- [ ] **Step 1: Write `tests/test_script.c`:** one parse check for every row of the spec's command table and every state; `bom_and_crlf`; `quotes_and_unicode` (`button "Größe \"L\""`); `semicolons_and_comments`; `ids` (`#save` is a target, `# save` a comment); `expect_exit_must_be_last`; `type_in_target`; and error-text checks for an unknown command, unknown role, missing quote, and the word map.
- [ ] **Step 2: Build; expect** a missing header.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** `ctest -R script`; expect pass on both compilers.
- [ ] **Step 5: Commit** `The language of bare test`.

### Task 6: Settling and actions

**Files:**
- Modify: `src/test/run.c`, `tools/bare/main.c` (`-c`, script file, `--size`, `--scale`, `--`); Create: `tests/apps/form.c`, `tests/apps/tricky.c`, `tests/scripts/*.test`

**Interfaces:**
- Consumes: Tasks 2-5.
- Produces: `bare test APP SCRIPT` and `bare test APP -c '…'` for click, double-click, right-click, hover, type, key, scroll, drag, wait. In `run.c`: `static bool settled(double wait)`, `static bool aim(const BareTarget *t, BareVec2 *at)` (writes the failure itself).

Decisions:
- Settled: `wait != 0`, no events queued, and pictures and videos not busy. Busy loads rest in real time, up to 5 s, without moving the clock. After 5 virtual seconds of `wait == 0`, go on and `note still animating` once.
- `aim`: settle; exactly one match; `BARE_A11Y_SHOW` and settle again if its centre isn't in `visible`; not disabled; same rect in two frames (or up to 5 virtual seconds until it is); the hit chain at the centre has its ID. Otherwise fail with what is there instead: `covered by box #dialog`.
- The match is looked up again in the frame right before the press. If it is gone or has moved, it aims again, at most 3 times, then fails.
- Events have `time = -1`. Move, press and release are separate frames; a double click has 0.1 virtual seconds between clicks; a drag has 8 moves.
- `scroll TARGET to N` uses `bare_ctx_a11y_show_item` when the list is virtual, else shows the item with that index.

- [ ] **Step 1: Write the apps and scripts.** `form.c`: name field, checkbox, disabled Save that enables when the name isn't empty, a "Saved" text after clicking it, Ctrl+S, a 5,000-row virtual list, a slider. `tricky.c`: a button under an overlay, a `.passthrough` button, a sliding button, a button that vanishes on hover, an endless animation, a clickable card with a disabled button.
  Tests (checked by the text the apps print and by exit codes, since `expect` comes later): each action works on `form`; `covered`, `disabled`, `two_matches`, `no_match`, `vanishes`, `type_without_focus` exit with 1 and name the reason; `sliding` is clicked after it stops; `endless` passes with the note.
- [ ] **Step 2: Run** `ctest -R cli_`; expect the new ones to fail.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run the suite; expect** all pass.
- [ ] **Step 5: Commit** `bare test clicks, types, scrolls and drags like a user`.

### Task 7: `expect`, `bare tree`, and failures that explain

**Files:**
- Modify: `src/test/run.c`, `tools/bare/main.c`, `report.c`, `src/core/internal.h`, `src/core/context.c`, `tree.c`, `image.c`, `font.c`; Create: `src/test/check.c`, `tests/apps/loader.c`

**Interfaces:**
- Produces: `bare tree APP [-c …] [--all]`; the commands `expect` and `tree` (prints the tree at that point); `void bare__mistake(BareContext *ctx, const char *fmt, ...)`, which logs like `bare__log` and also calls `ctx->mistake(ctx->mistake_user, text)` when that is set.

Decisions:
- `bare__mistake` replaces `bare__log` at exactly these places: `tree.c` 36, 132, 139, 152, 243; `context.c` 126, 145; `image.c` 50, 54, 65, 69; `font.c` 106, 172, 191, 197, 200, 206. With a NULL context it uses the current test run.
- `expect`: settle, check; then 5 virtual seconds at full speed; then up to 5 real seconds with the clock at real speed. Check after every frame.
- `gone` needs an earlier sighting: after every frame, mark each `gone` target of the script that matches something. If it was never seen: `was never there: is the target right? For something that should never appear, use absent`. `gone` and `absent` succeed only once settled.
- `near`: up to 3 elements, first those with the same name and another role, then the same role by edit distance.
- Failure layout as in the spec. The picture goes to `bare-test/<script>-<line>.png` in the current folder (`cmd-<n>.png` for `-c`). `stb_image_write` is compiled into `src/test/run.c` only.

- [ ] **Step 1: Write failing tests:** every state, passing and failing, on `form`; `failure_text` compares the whole message with the spec's layout; `loader` (spinner plus a thread that takes 1 s) passes; `gone_needs_a_sighting` → 1; `gone_after_delete` → 0; `absent` → 0; `mistake_fails` (an app with a duplicate ID) → 1 with file and line; `harmless_notes_pass`; `tree` prints `widgets` exactly as a stored file; `tree_password`.
- [ ] **Step 2: Run; expect** failures.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run the suite, and `loader` 50 times** (`ctest -R cli_loader --repeat until-fail:50 -j8`); expect no failure.
- [ ] **Step 5: Commit** `bare test checks what is on the screen, and bare tree shows it`.

### Task 8: Dialogs, files, windows, pictures

**Files:** Modify: `src/test/run.c`, `src/backend/headless/platform_headless.c`; Create: `tests/apps/desk.c`

**Interfaces:**
- Produces: the commands `resize`, `drop`, `answer-dialog`, `close`, `window`, `shot`, `expect exit`; `void bare__headless_answer(const char *path)` (NULL = cancel; queued) and `bool bare__headless_unanswered(void)`.

Decisions:
- `answer-dialog` comes before the click that opens the dialog, and answers queue up. An unanswered dialog fails the command that opened it: `the app opened a file dialog: put answer-dialog "path" before this line`.
- `window "title"` settles, then needs exactly one open window with that title. Without it, commands are for the main window, or the first one opened. A click on a window focuses it.
- `close` sends `BARE_EVENT_QUIT` to the window. `expect exit` passes when the process ends with code 0 and nothing but `expect exit` is left.
- `shot` draws the next frame and saves a PNG at the path relative to the tool's folder, not the app's.

- [ ] **Step 1: Write failing tests** on `desk.c` (open and save dialogs, drop area, a second window, a close guard with "Really quit?", a quit button): answered, cancelled, unanswered (1), dropped, both windows clicked, `close` then `expect text "Really quit?"`, quit then `expect exit` (0), quit with commands left (1), `shot` makes a PNG of 200x100 for a 200x100 window.
- [ ] **Step 2: Run; expect** failures.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run the suite; expect** all pass.
- [ ] **Step 5: Commit** `bare test answers dialogs, drops files and follows several windows`.

### Task 9: Nothing seen, nothing touched, always the same

**Files:** Modify: `tools/bare/main.c`, `spawn_win32.c`; Create: `tests/test_unseen_win32.c`, `tests/apps/rude.c`, `tests/scripts/{widgets,editor,scroll,windows}.test`

**Interfaces:**
- Produces: `--keep-profile`; otherwise `HOME`, `USERPROFILE`, `APPDATA`, `LOCALAPPDATA`, `XDG_CONFIG_HOME`, `XDG_DATA_HOME`, `XDG_CACHE_HOME`, `XDG_STATE_HOME` point into a new temporary folder that `bare` made and deletes afterwards. It deletes only that folder.

- [ ] **Step 1: Write failing tests:**
  - `test_unseen_win32`: runs `bare test` on `widgets`, `windows` and `rude` (which calls `MessageBoxA` and its own `CreateWindow`), polls every desktop's windows, and fails if any window of those processes is on the user's desktop or the foreground window becomes theirs. `rude` with `--timeout 3` exits with 2.
  - `profile`: an app that writes to its home folder leaves the real one unchanged; with `--keep-profile` it sees the real path (print it, write nothing).
  - Scripts for the four examples, each with at least five commands and one `expect` per feature.
  - `same_50_times`: the `editor` script's report, 50 runs, byte-identical apart from `mark` lines.
- [ ] **Step 2: Run; expect** failures.
- [ ] **Step 3: Implement**, and fix the examples' unnamed sliders in `examples/widgets.c` with `.a11y.label`.
- [ ] **Step 4: Run the suite; expect** all pass.
- [ ] **Step 5: Commit** `Tests leave the desktop and the user's files alone`.
- [ ] **Step 6: Ask the owner to push,** then run CI as in Task 2. Expect all `cli_` tests to pass on the three systems.

### Task 10: `--gpu`

**Files:** Modify: `src/backend/sdl3/renderer_sdl3gpu.c` (`new_target`, `claim`, `release_target`, `render`, `finish`), `src/backend/headless/platform_headless.c`, `headless.h`, `tools/bare/main.c`; Create: `src/backend/headless/offscreen_sdl3.c`

**Interfaces:**
- Produces: `bool bare__offscreen_start(void)` (sets SDL's video driver hint to `offscreen` before `SDL_Init(SDL_INIT_VIDEO)`; false: GPU mode isn't available) and `void *bare__offscreen_window(int w, int h)`. In GPU mode the headless platform's `native` returns that window for `BARE_NATIVE_SDL_WINDOW` only.

Decisions:
- With `bare__headless()`, `claim` skips the swapchain, `gpu.format` is `B8G8R8A8_UNORM`, `render` draws to `t->scene` at the list's size and stops there, and `shot` uses the existing `last_frame`.
- No GPU: exit code 2 with SDL's reason. macOS: try it on CI; if Metal refuses, `--gpu` says `not supported on macOS yet` and exits with 2.

- [ ] **Step 1: Write failing tests**, skipped with CTest's `SKIP_RETURN_CODE` only when the tool says there is no GPU: `gpu_widgets` (same script result as the CPU), `gpu_canvas` (a pass that fills a canvas green: its pixel is green, not the checkerboard), `gpu_read` (a canvas read arrives), `gpu_like_cpu` (`widgets` pictures differ by at most 2/255). Add the GPU run to `test_unseen_win32`, where hidden helper windows are allowed and visible ones aren't.
- [ ] **Step 2: Run; expect** failures.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run the suite with `SDL_GPU_DRIVER=direct3d12` and again with `vulkan`; expect** all pass.
- [ ] **Step 5: Commit** `bare test --gpu: real shaders, still no window`.

### Task 11: `bare time`

**Files:** Create: `tools/bare/time.c`, `tests/test_time.c`; Modify: `src/bare.c`, `src/test/run.c`, `spawn_*.c`

**Interfaces:**
- Consumes: `BareSpawnResult.started_at`, `.hard_faults`; report lines `mark`.
- Produces: `void bare__test_mark(const char *name)` for `window` (first line of `window_open`) and `frame` (first drawn frame finished; on the GPU after `SDL_WaitForGPUIdle`); in `time.c`, `bool bare_time_summary(const double *ms, int n, double *median, double *low, double *high)`.

Decisions:
- In `time` mode every frame is drawn, the clock is real until the first frame is finished, then the app quits.
- Windows shows CPU and GPU rows from separate runs, and says so. Linux and macOS show the GPU row. Fallback, canvas and `--max` rules are in the spec.
- Runs are sequential: 1 discarded, then `--runs` (default 12).
- Hard faults: Windows `NtQuerySystemInformation` read before the process handle closes, POSIX `ru_majflt` from `wait4`. The label is `warm` only when the median is 0; otherwise `partly cached (N disk reads)`. If unknown: `cache state unknown`.
- `--cold`, 3 runs: Windows empties the standby list (`NtSetSystemInformation`, `SeProfileSingleProcessPrivilege`), Linux writes 3 to `/proc/sys/vm/drop_caches` after `sync`, macOS runs `/usr/sbin/purge`. Without rights: `not measured`, exit 2. It never asks for rights itself.

- [ ] **Step 1: Write failing tests:** median and range for odd and even counts; `cli_time` on `plain` with `--runs 3 --cpu` → 0, and the output has `first finished frame`, `not measured:` and the build type (for a Debug build also `Debug build: slower than what users get`); `--max 100000 --cpu` → 0; `--max 0.001 --cpu` → 1; `--cold` without rights → 2; a canvas app with `--cpu` → 2 with the reason. No test checks an actual speed.
- [ ] **Step 2: Run; expect** failures.
- [ ] **Step 3: Implement.** Don't run `--cold` with administrator rights on the owner's computer without asking.
- [ ] **Step 4: Run the suite; expect** all pass.
- [ ] **Step 5: Commit** `bare time: startup, measured without a window`.

### Task 12: `tree --all`

**Files:** Modify: `src/core/inspect.c`, `src/test/target.c`, `tests/test_inspect.c`

**Interfaces:** Produces in `BareSeen`: `float shown` (visible area / area), `int covered_by` (index, -1), `bool cut_text` (ellipsis or `max_lines` cut it), `bool overflows` (children bigger than a box that doesn't clip or scroll).

- [ ] **Step 1: Write failing tests** with exact lines for a half-clipped box (`clipped 50%`), a covered one (`covered by box #dialog`), cut text (`cut`), an overflowing row (`overflows by 40 px`), and call sites (`app.c:12`).
- [ ] **Step 2: Run; expect** failures.
- [ ] **Step 3: Implement.** These are computed only for `--all`.
- [ ] **Step 4: Run the suite; expect** all pass.
- [ ] **Step 5: Commit** `bare tree --all shows layout mistakes`.

### Task 13: Documents and the weak-model trial

**Files:** Create: `docs/TESTING.md`, `tests/models/trial.py`; Modify: `docs/GUIDE.md`, `docs/ARCHITECTURE.md`, `docs/ROADMAP.md`, `CLAUDE.md`

- [ ] **Step 1: Write `docs/TESTING.md`:** a one-page reference that fits in 1,500 tokens (commands, targets, states, three complete examples), then limits per system. Add a check to `tests/CMakeLists.txt` that runs each of its examples.
- [ ] **Step 2: Fix the GUIDE's Ctrl+S example** (line 489) to `BARE_KEY_SHORTCUT`, and link TESTING.md from it.
- [ ] **Step 3: Write `tests/models/trial.py`** (standard library only; not part of `ctest`): for `qwen3:14b` and `llama3.2:3b` on local Ollama, six tasks against `form`. The model gets the reference page and `bare tree` output, its script is run with `bare test`, and it may try twice more with the error text. Load each model before timing, one at a time, unload it afterwards, and print passes at tries 1, 2 and 3. Check that each script tests what was asked, not only that it exits with 0.
- [ ] **Step 4: Run it** (about a minute per model) and record the numbers in TESTING.md, whatever they are.
- [ ] **Step 5: Update** Current status in `CLAUDE.md`, the layout list, and the roadmap. Run the suite.
- [ ] **Step 6: Commit** `How to test an app with bare, and how weak models do with it`.
