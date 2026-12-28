# Guide for agents Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** One file from which even a weak model can build, test and repair a Bare app, with every program in it tested, and seven changes that remove traps from Bare.

**Architecture:** First the changes to Bare, then the machinery that holds the guide honest: a starting app, a checker that builds and tests every program out of the pages, and twelve tasks for local models. The guide is written on top of that, measured and repaired on six tasks, and judged once on the other six. The topic files come last.

**Tech Stack:** C11, CMake 3.24+, the `bare` tool, Python 3 with only its standard library (`tests/models/`), Ollama.

**Spec:** [docs/superpowers/specs/2026-12-28-agent-guide-design.md](../specs/2026-12-28-agent-guide-design.md). It is the authority where this plan is silent.

## Global Constraints

- The project's `CLAUDE.md` holds: C11, 4 spaces, `bare_` / `bare__` names, no allocation in a steady frame except from the frame arena, no globals in `src/core/`, files under about 600 lines, comments that say why.
- The guide's file is named exactly `agents please read this file and do what it tells.md`, at the top of the repository: at most **600 lines and 32 KB** (32,768 bytes). Topic files: at most 200 lines each.
- At most **twelve** rules, **eight** complete programs in the guide, four in `docs/agents/programs.md`.
- **Nothing old is removed, renamed or marked as outdated** (the owner has many apps that use it): `bare_textf`, `bare_wake_in`, `bare_wake`, `bare_slider` with a `float *`, `.a11y.label` and all the rest compile and behave as before, beside the new ones. Each has a test that says so.
- An app that works today keeps working. The only new complaint is about loading a file in every frame, and the app still runs.
- GCC and MSVC build Bare without new warnings, and every existing test passes on both.
- Nothing opens a window. Apps run only through `bare test`, `bare tree` or `bare time`, with `SDL_VIDEO_DRIVER=dummy`. Never run `bench/bench.ps1`.
- Temporary files go into a folder of your own, never straight into the system's temp folder.
- Commits are local, on the branch `agent-guide`, by CoolN, without a `Co-Authored-By` line. Nothing is pushed.
- No private name, path or address in a file that is committed.
- **Nobody who writes or repairs the guide reads the held-back tasks** (`tests/models/held_back.py`) or their results before Task 9.

Commands, from the top of the worktree. Give each build a `TMP` and `TEMP` of its own:

- GCC: `(export PATH="/j/msys/mingw64/bin:$PATH"; cmake --build build -j8 && ctest --test-dir build --output-on-failure -j8 --timeout 50)`
- MSVC: `cmake --build build-msvc --config Debug -- -m:8 -v:m && ctest --test-dir build-msvc -C Debug --output-on-failure -j8 --timeout 50`

## Review Focus

1. A laptop sleeps for an hour while `bare_every(1)` runs: one `true` afterwards, not 3,600. (Task 1)
2. An `int` that a slider holds is larger than a `float` can hold exactly, or outside the range: a frame without input doesn't change it, except to bring it into the range as today. (Task 2)
3. An app tries to load a missing file in every frame until it appears: it gets the complaint once, not in every frame. (Task 3)
4. The path of Bare or of the app has a space in it: `starter/` still configures, builds and passes its test. (Task 4)
5. A page is saved with Windows line ends, or a program in it contains `;`, `[` or `\`: the checker extracts it unchanged. (Task 5)

---

### Task 1: `bare_fmt` and `bare_every`

**Files:**
- Create: `src/core/handy.c` (both functions), `tests/test_handy.c`
- Modify: `include/bare.h` (declarations beside `bare_textf` and `bare_wake_in`, macro internals at the end), `src/core/internal.h`, `src/core/context.c` (free the state), `CMakeLists.txt`, `tests/CMakeLists.txt`, `docs/GUIDE.md` (§7, §10)

**Interfaces:**
- Produces: `const char *bare_fmt(const char *fmt, ...);` with the `printf` format attribute where `bare_textf_` has it.
- Produces: `#define bare_every(seconds) bare_every_((seconds), __FILE__, __LINE__)` and `bool bare_every_(float seconds, const char *file, int line);`

- [ ] **Step 1: Write the failing tests** in `tests/test_handy.c`, on a headless context with a clock of the test's own, as `tests/test_widgets.c` does it:

| Test | Asserts |
|---|---|
| `fmt_makes_text_that_lives_for_the_frame` | `a = bare_fmt("%d", 1)`, `b = bare_fmt("%d", 2)`: `"1"` and `"2"`, both still right at the end of the frame |
| `fmt_takes_long_text` | `bare_fmt("%s", s)` with 5,000 characters gives all of them |
| `fmt_without_a_window` | no context: returns `""` and logs `bare_fmt called before bare_window` |
| `fmt_of_null_is_empty` | `bare_fmt(NULL)` is `""` |
| `every_is_true_once_a_period` | a frame each 0.1 s from t = 0 to 3.05, `bare_every(1)` in each: `true` exactly 3 times |
| `every_wakes_the_app` | after the first call at t = 0, `bare_ctx_wake_time(ctx)` is 1.0 |
| `every_starts_over_when_not_called` | called at 0 and 0.5, a frame without it at 0.9, called at 1.0: `false`; the next `true` comes at 2.0 |
| `every_makes_up_nothing` | called at 0, then at 3600.0 and 3600.1: `true`, `false` |
| `every_of_two_components_are_apart` | a helper with one `bare_every(1)`, called in two columns, one of them from t = 0.5: they are true at their own times |
| `every_needs_a_positive_time` | `bare_every(0)` is `false` and logs a mistake with file and line once |
| `every_steady_frame_allocates_nothing` | after the first frames, 100 frames make no call to the context's allocator |

- [ ] **Step 2: Run** `ctest -R handy`. Expected: it doesn't compile, `bare_fmt` is unknown.
- [ ] **Step 3: Implement.** `bare_fmt` allocates from `ctx->frame`, also between frames (it lives until the next `bare_ctx_begin`). `bare_every_`:
  its key is made like an automatic ID (`make_id` in `src/core/tree.c`): the open container's ID, file, line, and the count of that site in this frame. The state is `{ key, last, seconds told, frame_index }` in a small array on the context. An entry whose `frame_index` isn't the last frame's starts over with `last = ctx->time`. Then:

```c
double due = last + seconds;
bool now = ctx->time + 1e-4 >= due;
if (now) last = ctx->time - due < seconds ? due : ctx->time;   /* keeps the beat, but makes up nothing */
bare__want_frame_at(ctx, last + seconds);
```

- [ ] **Step 4: Run** the tests on both compilers. Expected: PASS.
- [ ] **Step 5:** Two examples in `docs/GUIDE.md`: `bare_text(bare_fmt("Total: %d", n), .size = 20)` in §7, and `if (running && bare_every(1)) seconds++;` in §10. Commit: `bare_fmt and bare_every: text with numbers anywhere, and a clock in one line`.

### Task 2: A slider for whole numbers, and `.label` on every box

**Files:**
- Modify: `include/bare.h` (`BareBox`, `bare_slider`, comments), `src/core/widgets.c`, `src/core/tree.c` (`bare__tree_push`, before the `a11y.role` block), `src/core/style.c`, `src/test/target.c:181`, `src/test/words.c:275`, `docs/TESTING.md`, `docs/GUIDE.md`
- Test: `tests/test_widgets.c`, `tests/test_a11y.c`, `tests/test_inspect.c`, `tests/CMakeLists.txt` (the `cli_*` texts that change)

**Interfaces:**
- Produces: `const char *label;` as the last field of `BareBox`. It isn't inherited through `.style`, like `.a11y`.
- Produces: `bool bare_slider_int_(int *value, float lo, float hi, const BareBox *box, const char *file, int line);`

- [ ] **Step 1: Write the failing tests.**

| Test | Asserts |
|---|---|
| `slider_takes_an_int` | `int v = 40; bare_slider(&v, 0, 100)`: a click in the middle gives 50 and returns `true` |
| `int_slider_moves_by_at_least_one` | range 0 to 10, focused: Right gives +1, Left gives -1 |
| `int_slider_leaves_a_large_value_alone` | `v = 16777217`, range 0 to 20000000, no input: still 16777217, returns `false` |
| `int_slider_comes_into_its_range` | `v = 500`, range 0 to 100: 100, as the `float` one does |
| `slider_still_takes_float_pointers` | `&f`, `float *p`, `&s->f` compile and work, with and without options |
| `label_names_a_slider` | `bare_slider(&v, 0, 100, .label = "Volume")`: the tree has a slider named `Volume` |
| `label_makes_a_button_of_what_reacts` | `bare_row(.label = "Back", .hover = {.scale = 1.1f})`: role button, name `Back` |
| `label_makes_a_group_of_the_rest` | `bare_row(.label = "Tools")` with a button in it: a group named `Tools`, and the button is still in the tree |
| `a11y_wins_over_label` | `.label = "A", .a11y = { .role = BARE_ROLE_LINK, .label = "B" }`: a link named `B` |
| `a11y_label_alone_is_as_before` | `.a11y = { .label = "B" }` without a role: not in the accessibility tree |
| `a_style_passes_no_label_on` | a style with `.label`: the element has no name |

- [ ] **Step 2: Run** them. Expected: compile errors for `.label` and the `int *`.
- [ ] **Step 3: Implement.** The macro uses `_Generic` only where the compiler is in C11 mode, so that an MSVC project without `/std:c11` keeps today's macro:

```c
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#  define BARE__SLIDER(v) _Generic((v), int *: bare_slider_int_, default: bare_slider_)
#else
#  define BARE__SLIDER(v) bare_slider_
#endif
```

  In `bare__tree_push`, after the style: a `.label` goes to `a11y.label` if that is NULL; if there is no role, it becomes `BARE_ROLE_BUTTON` when `bare__reacts(e)`, else `BARE_ROLE_GROUP`. A checkbox's own label must not hide a given `.label`.
- [ ] **Step 4:** The tool's remark becomes `! no name: give it .label` for every element. Update `words.c`, the tests' expected texts and the docs that show it. `words.c` still reads the old remark.
- [ ] **Step 5: Run both full suites.** Expected: PASS. Commit: `Sliders take whole numbers, and .label names any box`.

### Task 3: Two mistakes that Bare now explains

**Files:**
- Create: `tests/apps/reload.c`
- Modify: `src/core/internal.h`, `src/core/handy.c`, `src/core/image.c`, `src/core/font.c`, `src/core/doc.c`, `src/backend/sdl3/sound_sdl3.c`, `src/test/check.c`, `docs/TESTING.md`
- Test: `tests/test_handy.c`, `tests/CMakeLists.txt`

**Interfaces:**
- Consumes: `src/core/handy.c` from Task 1.
- Produces: `void bare__loading(const char *function, const char *path);` in `src/core/internal.h`, called first in the four loaders. It does nothing outside a frame.

- [ ] **Step 1: Write the failing tests.** In `test_handy.c`: `a_file_loaded_in_every_frame_is_told_once` (`bare_doc_load` of the same path in 10 frames in a row: one mistake, in the third frame), `loading_twice_in_one_frame_is_fine`, `loading_with_a_frame_between_is_fine` (frames 1, 3, 5, 7), `a_missing_file_tried_every_frame_is_told_once`, `loading_before_the_loop_is_fine`, `two_files_in_turn_are_both_told`. The text: `bare_doc_load loads "a.txt" again in every frame: load it once, before the loop`.
  As `cli_*` tests: `reload.c` loads a picture, a font, a document or a sound in each frame (`-- image`, `font`, `doc`, `sound`), and each exits with 1 and that text.
- [ ] **Step 2: Run** them. Expected: FAIL, nothing is told.
- [ ] **Step 3: Implement.** A list of 16 on `BareShared`: hash of function and path, the frame it was last seen in, how many in a row, and whether it was told. When full, the oldest goes. No allocation.
- [ ] **Step 4: Write the failing tests for the hint.** With `tests/apps/form.c`: `wait 3; expect text "Never"` prints, after the failure, `  hint     nothing asked for a frame while the script waited: an app sleeps until there is input. bare_every(1) or bare_wake_in(1) wakes it, and bare_time() is its clock, not time()`. The same `expect` without `wait` before it doesn't print the hint. An app that draws all the time (`tests/apps/lively.c`) doesn't get it either.
- [ ] **Step 5: Implement** in `src/test/check.c`: only when the check waited for something to appear, the command before it was `wait`, and no frame was wanted from the start of that `wait` until the failure.
- [ ] **Step 6:** Both kinds go into `docs/TESTING.md`, in the paragraph on Bare's own complaints. Run both suites. Commit: `Bare says when a file is loaded in every frame, and bare test when the app slept`.

### Task 4: `bare_add_app` and the starting app

**Files:**
- Create: `cmake/BareApp.cmake`, `starter/CMakeLists.txt`, `starter/main.c`, `starter/app.test`, `starter/.gitignore` (`build/`), `tests/starter.cmake`, `tests/apps/wrong_padding.c`, `tests/apps/wrong_color.c`
- Modify: `CMakeLists.txt` (include it beside `BareShaders.cmake`), `tests/CMakeLists.txt`, `docs/GUIDE.md` (§1)

**Interfaces:**
- Produces: `bare_add_app(NAME source...)`: `add_executable`, links `bare`, `C_STANDARD 11`.
- Produces: `starter/`, configured with `-DBARE_DIR=<path>` or the environment variable `BARE_DIR`. The app is `myapp`. It and `bare` land in `build/bin` with every generator, Visual Studio's folders per configuration included.

- [ ] **Step 1: Write the failing tests.** `starter` (label `slow`, timeout 900): `tests/starter.cmake` copies `starter/` to `<build>/starter test/my app` (a space in both), configures it with `BARE_DIR` and the parent build's sources of SDL and stb (no download), builds, and runs `bin/bare test bin/myapp app.test`; exit code 0. Its build folder is kept between runs, so that only the first is slow. `starter_without_bare`: no `BARE_DIR`: the configure fails and names the variable. `app_wrong_padding` and `app_wrong_color`: builds that must fail (`WILL_FAIL`), with `.padding = {8, 16}` and `.color = 0xFF0000`.
- [ ] **Step 2: Run** them. Expected: FAIL.
- [ ] **Step 3: Implement the warnings.** GCC gives the warning about `{8, 16}` no name, so it can't be picked out. But GCC's and Clang's warnings without `-Wall` are few and mean bugs: `-Werror -Wformat -Wreturn-type -Wno-error=deprecated-declarations`, and `-Wno-c2y-extensions` where `BARE_KNOWS_C2Y`. No `-Wall`: an unused variable must not stop a build. MSVC: `/W3 /we4133 /we4477 /we4013 /we4715`. Not `/we4305`: it would also stop `.opacity = 0.5`. So a wrong colour stays a warning on MSVC, `{8, 16}` is an error there already, and `app_wrong_color` isn't registered for MSVC.
- [ ] **Step 4: Write `starter/`.** `main.c` is a counter with a title, `Count: 0`, and the buttons `Add` and `Reset`, under 30 lines, using `bare_fmt`. `app.test` clicks both and expects the texts. `CMakeLists.txt`: under 25 lines, turns on `BARE_BUILD_CLI`, and stops with `Set BARE_DIR to your copy of Bare: cmake -S . -B build -DBARE_DIR=/path/to/Bare`.
- [ ] **Step 5: Run** on both compilers. Expected: PASS. §1 of `docs/GUIDE.md` starts from `starter/` and has the commands for Linux and macOS too. Commit: `starter/: an app to copy, and bare_add_app, which stops at wrong colours and paddings`.

### Task 5: The checker for the pages

**Files:**
- Create: `tests/guide.cmake` (extracts at configure time, makes the targets and tests), `tests/guide_text.cmake` (limits, links, names), `tests/guide/piece.h`, `tests/guide/sample.md`, and the guide with only its title and the program `clock`
- Modify: `tests/CMakeLists.txt`

**Interfaces:**
- Consumes: `bare_add_app`, `bare_every`, `bare_fmt`.
- Produces, for the pages:
  - a complete program is a fence ` ```c ` whose first line is `/* NAME.c */`, NAME of `[a-z_]+`. The next fence is its test, with the first line `# NAME.test`. The tests are `guide_NAME`.
  - a piece is any other ` ```c ` fence. It is compiled inside a frame, in a target `guide_pieces`, with the variables of `tests/guide/piece.h`. If its first line is `/* outside */`, it is compiled at file level. If it is `/* wrong */`, it isn't compiled.
- Produces: `bare_check_page(FILE LINES BYTES)`. A page is an entry in one list in `tests/CMakeLists.txt`.

- [ ] **Step 1: Write the failing tests** on `tests/guide/sample.md`, which has a program with `;`, `[`, `]`, `\n`, `"\\"` and `#` in it: `guide_sample` passes; `guide_extracts_exactly` compares the extracted file with `tests/expected/sample.c`, byte for byte, from the page with LF and from a copy with CRLF. `guide_text_*`, each on a small bad page: a program without a script, an unknown name (`bare_nope`), a dead link, one line too many, one byte too many. Each must fail and name the page and the line.
- [ ] **Step 2: Run** them. Expected: FAIL.
- [ ] **Step 3: Implement.** Extract with `string(FIND)` and `string(SUBSTRING)`, never through lists, which `;` and `[` break. Pages are `CMAKE_CONFIGURE_DEPENDS`. Names: every `bare_[a-z_]+` and `BARE_[A-Z0-9_]+` on a page must be in `include/*.h`, `include/bare/*.h`, `cmake/*.cmake`, `CMakeLists.txt` or the environment variables of `docs/TESTING.md`.
- [ ] **Step 4: Run** on both compilers. Expected: PASS, `guide_clock` included. Commit: `Every program in the agents' guide is built and tested from the page`.

### Task 6: Twelve tasks for weak models

The tasks come before the guide, so that the guide can't shape them. Task 7's writer must not be this task's implementer.

**Files:**
- Create: `tests/models/apps.py` (the runner), `tests/models/open_tasks.py`, `tests/models/held_back.py`
- Modify: `tests/models/trial.py` (only so that `ask`, `needs` and `why_not_now` can be imported)

**Interfaces:**
- Consumes: `starter/`.
- Produces: `python tests/models/apps.py [--model NAME] [--with guide|readme] [--held-back] [--check]`. `--check` needs no model. It prints a line per try and `solved within 1 / 2 / 3 tries: a, b, c of 6`, and keeps each try's program and output in the folder of `--out`.
- Each task: `(name, text, script, solution, broken)`, where `broken` has two or more wrong versions, as replacements in the solution.

- [ ] **Step 1: Write the open tasks.** Volume (slider, text, Mute), confirm (Delete, Are you sure?, Yes, No), search (five fruits, any case, a count), two counters from one function with a total, Celsius to Fahrenheit (button and Enter), a stopwatch that counts by itself.
- [ ] **Step 2: Write the held-back tasks.** A tip calculator (field Bill, slider Tip, a total with two decimals), a quiz (three questions, a score, Again), a shopping list (plus and minus for each item, a total price), notes with Undo (disabled when there is nothing to undo), a countdown (a field for the seconds, Start, `Time is up`), a profile form (Save disabled until something changed, Reset). Each text names every label and text that its script looks for.
- [ ] **Step 3: Write `--check`** and run it. Expected: all 12 solutions pass, and every broken version fails with exit code 1, not 2.
- [ ] **Step 4: Write the runner.** One build folder made from `starter/`; each try only replaces `main.c`. Before a build, the program is refused if it includes anything but `bare.h` and C11's standard headers, or names a function that starts processes, reads the environment, opens or removes files, or loads libraries (list in the file, with tests under `--check`). `temperature 0`, `num_ctx 20480`, `num_predict 2500`. A repair sends the guide, the task, the last program and its error, cut to 2,500 characters. The model is unloaded at the end. The runner refuses to start while others use the GPU, as `trial.py` does.
- [ ] **Step 5: Run once** with `--with readme` on both models, open tasks only. Record the numbers. Commit: `Twelve apps for weak models to write, six of them held back`.

### Task 7: The guide

**Files:**
- Modify: `agents please read this file and do what it tells.md`
- Create: `AGENTS.md`, `docs/agents/programs.md`

**Interfaces:**
- Consumes: everything above except `tests/models/held_back.py`, which its writer must not open.
- Produces: the ten sections of the spec, in its order. Section headings are for later links: `## 1. What to do` to `## 10. More pages`.

- [ ] **Step 1: Write the eight programs** first, each with its script, each under 45 lines with the script, and make `guide_NAME` pass: `form`, `todo`, `screens`, `parts` (one component, used four times), `rows` (10,000 rows, a filter, `bare_visible`), `dialog`, `clock` (from Task 5), `themes`.
- [ ] **Step 2: Write the rest around them.** The rules, most harmful first, start from these: state before the loop; no `return`, `break` or `continue` out of a container; `BARE_IDI` with the item's own number; the app sleeps, so `bare_every`; load before the loop; 0 means default, `BARE_ZERO` is zero; Enter is `.submitted`; give every control a name; text has no width or padding. Section 8 quotes real messages of GCC, Clang, MSVC and `bare test`.
- [ ] **Step 3: Write `AGENTS.md`**, at most 10 lines: to write an app with Bare, read the guide (with a link that works, `%20` for the spaces); to change Bare, read `CLAUDE.md`.
- [ ] **Step 4: Write `docs/agents/programs.md`:** data from a thread (`bare_wake`, with the thread call of each system behind one small function), opening and saving a file, dragging to sort, a dashboard. Each has a script.
- [ ] **Step 5: Run** `ctest -R guide` on both compilers. Expected: PASS, with the limits kept. Commit: `The guide for agents`.

### Task 8: Measure and repair

The controller does this task, not a subagent.

- [ ] **Step 1:** `apps.py --with guide` on both models, open tasks.
- [ ] **Step 2:** Read every failed program. Sort each failure: the guide, Bare, the tool's message, or plain logic. Repair the first three. Don't put a task, or a program much like it, into the guide.
- [ ] **Step 3:** Repeat, at most three rounds in all. The checks of Task 5 stay green in each. Commit each round, with the numbers in the message.

### Task 9: The held-back tasks, once

- [ ] **Step 1:** `apps.py --with guide --held-back` and `--with readme --held-back` on both models, once each. A run that broke off for reasons outside the model (Ollama, the GPU) may be repeated, and that is written down.
- [ ] **Step 2:** The numbers go into `docs/TESTING.md`, beside those of `trial.py`, whatever they are: solved within 1, 2 and 3 tries, the models, the date, and that it is one run at temperature 0. Target: `qwen3:14b` solves 4 of 6. If it is missed, nothing is repaired against these tasks, and the owner gets the number. Commit: `What weak models can build with the guide`.

### Task 10: The topic files, and the end

**Files:**
- Create: `docs/agents/glass.md`, `animation.md`, `shaders.md`, `windows.md`, `media.md`, `editor.md`, `accessibility.md`, `ray-tracing.md`
- Modify: the guide (§10), `README.md`, `docs/GUIDE.md`, `docs/ROADMAP.md`, `CLAUDE.md` (layout, status)

- [ ] **Step 1: Write the pages**, at most 200 lines each: what it is for, one complete program with a script (all but `shaders` and `ray-tracing`), pieces, what works on which system, and the traps. `shaders` points to `examples/draw/`, `examples/compute/` and `examples/fluid/`; `ray-tracing` to `examples/pathtrace/`, and says that nothing in it was tested here.
- [ ] **Step 2: Run** `ctest -R guide`. Expected: PASS.
- [ ] **Step 3:** One line in `README.md` and one in `docs/GUIDE.md` that point to the guide. Roadmap and status as they are, with what wasn't checked.
- [ ] **Step 4: Run both full suites**, and both again on the Arch VM and the macOS VM. Expected: PASS, with the tests of `--gpu` skipped on macOS. Commit: `Pages on glass, windows, media and the rest, for agents`.
