# The guide for agents: design

Status: approved by the owner on 2026-12-28. Nothing in it is built.

## Why

Bare should be the framework that agents build apps with, bad agents included ("even a bad agent like deepseek 4 flash (old one) shud be
able to write code with this"). Models know React well and Bare not at all. One file has to close that gap, and Bare itself has to
stop punishing the habits that models bring with them.

This is part 2 of 3. Part 1, testing without a window ([its design](2026-12-27-invisible-testing-design.md)), is done and is what
proves this part. Part 3, agents that operate a running app, comes later.

## Goals

1. A file named exactly `agents please read this file and do what it tells.md`, at the top of the repository. An agent that has read only
   it can build a complete Bare app, test it without a window and repair it.
2. It covers the build, how Bare thinks, React and CSS to Bare, the mistakes that models make, complete programs, testing, and the
   less obvious techniques. Special subjects are in files of their own, which it points to.
3. Every complete program in it, and in the topic files, is compiled and tested by `ctest` straight from the page, with plain Bare on Windows, Linux and macOS.
4. The worst traps are removed from Bare, not described.
5. It is measured on weak local models, with apps that the guide doesn't show.

**Not goals:** replacing `docs/GUIDE.md` (the tutorial for people) or `docs/TESTING.md`; an MCP server (part 3); new layout
features such as grid or wrapping; a package that agents install.

**It has failed if** it grows until nobody reads it, if an example in it doesn't work, or if the numbers are measured on the guide's own examples.

## Approaches

| | For | Against |
|---|---|---|
| **A. Short file, topic files, small fixes in Bare (chosen by the owner)** | few rules to remember; the traps are gone for people too | the public API grows a little |
| B. The same files, Bare unchanged | quick | the guide has to warn of every trap, and weak models drop rules from long lists |
| C. One file with everything | closest to "explains it all" | day one's research found that exhaustive documents made agents slightly worse and focused ones much better (we haven't read those papers ourselves) |

## What we measured first

A rough page of about 50 lines, and six small apps that it doesn't show (2026-12-28). Each app was compiled and then tested with `bare test`.
A model got the compiler's output or the failed test back, up to three tries. `qwen3:14b` solved **1, 1 and 2 of 6** after one, two and three
tries, and `llama3.2:3b` **none**. The page has none of the changes below. One run at temperature 0, so this is a direction, not a precise number.

By the end `qwen3:14b` got all six apps to compile. What it did wrong, and what answers it:

| What happened | Answer |
|---|---|
| `.label` on a slider: a compile error, and then a slider without a name | Bare: `.label` on every box |
| the clock stood still: it read `time()` and nothing asked for a frame. Three tries didn't repair it | Bare: `bare_every`. The tool: a hint. The guide: rule and program |
| Enter in a field did nothing; only the button worked. Three tries didn't repair it | guide: rule and program for `.submitted` |
| two buttons "Add", though "Add Apples" was asked for: a label made of a name needs `snprintf` | Bare: `bare_fmt` |
| `.padding` on a text: a compile error, twice | guide: which fields a text has |
| a filter that only looks at the start of a word | plain C logic. Nothing to do with Bare |

`llama3.2:3b` gave sliders an `int *` in all three tries, as `qwen3:14b` did in an earlier trial: Bare will take both. It also invented fields.
We don't expect that model to get far.

## Where an agent's app lives

In a folder of its own, outside Bare's repository. **`starter/`** at the top of the repository is that folder, ready to copy: `CMakeLists.txt`,
`main.c` and `app.test`. It finds Bare through `BARE_DIR` (the path of a copy of Bare, which the agent sets once) and uses `add_subdirectory`.
It also builds the `bare` tool, which Bare leaves out when it is part of another project today, and puts both programs in `build/bin`. So the
commands in the guide are the same as in `docs/TESTING.md`. `ctest` copies `starter/` somewhere else, builds it and runs its test.

## The files

| File | What is in it |
|---|---|
| `agents please read this file and do what it tells.md` | the guide, **at most 600 lines and 32 KB** (about 8,000 to 10,000 tokens) |
| `AGENTS.md` | a few lines: writing an app with Bare, read that file; working on Bare itself, read `CLAUDE.md`. Many agents open this name by themselves, and none opens the other |
| `docs/agents/*.md` | the topic files, at most 200 lines each: `glass`, `animation`, `programs` (more complete programs), `shaders` (canvases, compute), `windows` (several windows, overlays), `media` (pictures, video, sound), `editor` (`bare_editor`, `BareDoc`), `accessibility`, `ray-tracing` (`bare_rt`, the denoiser) |

`README.md` and `docs/GUIDE.md` each get one line that points to it. `docs/TESTING.md` stays the reference for tests.

### The guide, in this order

1. **What to do.** Five steps: copy the starting app, write the UI, build, `bare tree`, `bare test`; repeat until it passes. Never open the app to look at it.
2. **Build and test** on Windows, Linux and macOS: the commands to copy.
3. **One complete app** and how Bare thinks, in about ten lines: the loop is the render, state is C variables before the loop.
4. **The rules**, at most twelve, the most harmful first.
5. **Eight complete programs**, each with its test script: a form with Enter, a list with add, tick and delete, a sidebar with screens and
   shortcuts, a component used several times, a long list with a filter, a dialog, a clock, themes and styles. Four more are in
   `docs/agents/programs.md`: data from a thread, files, drag to sort, a dashboard. If the file gets too long, programs move there. The limit stays.
6. **React and CSS to Bare**: the table, and what doesn't exist (`margin`, `z-index`, grid, wrapping, gradients, rotation) with what to do instead.
7. **Fields and values** that are used most, for boxes, text and fields: a short table.
8. **When it goes wrong:** the message or what you see, and the repair.
9. **The techniques nobody expects:** `.animate_layout`, glass, `bare_visible`, `bare_picture` each frame, idle at 0 % CPU, `bare time`.
10. **Topic files:** one line each, with when to read it.

Written for the weakest reader: short sentences, one way to do a thing, the program before the explanation. It is written by hand. The names
in it are checked against `bare.h`.

## Changes to Bare

Each removes a trap that was seen in a trial or confirmed in the code. All are additions. An app that works today keeps working; one that loads a file in every frame gets a complaint.

| Change | The trap it removes |
|---|---|
| **`bare_fmt("%d items", n)`** returns a text that lives until the end of the frame: `bare_text(bare_fmt("Total: %d", n), .size = 20)`, `bare_button(bare_fmt("Add %s", name))` | `bare_textf` takes no size or colour, and every label with a number needs a buffer |
| **`bare_every(seconds)`** is true once each time so many seconds have passed since it was first called, and wakes the app for it: `if (running && bare_every(1)) n++;`. If a frame goes by without the call, it starts over. Missed periods aren't made up | an idle app sleeps, so a clock stands still |
| **`bare_slider` takes `int *` too**, and then moves in whole numbers. (`_Generic`; tried with GCC and MSVC. A compiler that isn't in C11 mode keeps today's macro) | a compile error that models don't get out of |
| **`.label` on every box**: its name, for tests and screen readers. A box without a role gets one from it: button if it reacts to the mouse (the rule that `bare tree` has for `clickable?`), group otherwise. `.a11y` wins where it is set, and `.a11y.label` alone does what it does today | the name of a slider or an icon button is hidden in `.a11y`, so it is left out |
| **A complaint when the same file is loaded in one frame after another**: `bare_image_load`, `bare_font_load`, `bare_doc_load` and `bare_sound_load`, once, at the third frame in a row. `bare test` fails on it | memory grows every frame, and nothing says so |
| **`bare_add_app(myapp main.c)`** in CMake: makes the program, links Bare, sets C11, and turns the warnings that mean a certain bug into errors (a wrong colour, `.padding = {8, 16}`, a wrong pointer, a wrong `printf` format) | `.color = 0xFF0000` is black, `.padding = {8, 16}` is 8, and the compiler only warns |
| **A hint from `bare test`** when an `expect` fails and the app was asleep the whole time: it draws again only after input, `bare_wake_in` or `bare_every`, and `time()` isn't the app's clock | the failure doesn't say why nothing changed |

`return` or `break` out of a container needs no change: Bare names the line, and `bare test` fails on it. The message also names `return` already.

We leave these out for now, and the guide explains them: IDs that count only inside their component, a container for overlays, a way to use up a click, and a
portable thread. Each is a bigger decision about the API, and no trial has needed one yet.

## Tests

- **`tests/guide.cmake`** takes each complete program out of the pages (a fence whose first line is `/* name.c */`), builds it with Bare's strict
  warnings, and runs the script that follows it (`# name.test`) with `bare test`. A program without a script fails the check. As `docs_*` does
  for TESTING.md, so that a page can't get out of date.
- Shorter pieces of code are marked as pieces and are compiled inside a frame.
- The size limits of the files, their links, and every `bare_` / `BARE_` name in them are checked against the headers.
- Each change to Bare has headless tests, and both compilers stay free of warnings.
- **`shaders` and `ray-tracing` have no complete programs.** Shaders need generated headers, and `bare test` can't run a `bare_rt` app. Their pages
  show pieces, and point to the examples in the repository that are built already (`draw`, `compute`, `fluid`, `pathtrace`). Pieces of C are compiled
  with plain Bare. Pieces of GLSL aren't checked, and `ray-tracing` says that nothing in it was tested here.

## The measurement

`tests/models/apps.py`, run by hand like `trial.py`. A model gets the guide and a task, answers with one C file, and gets the compiler's
output or the failed test back, up to three tries.

- **Twelve tasks that the guide doesn't show**, each with a hidden test. Each test has a solution of ours that passes, and broken versions that it must reject.
- **Six are for the repairs, six are held back.** We read the failures of the first six and improve the guide or Bare. The other six run once, at the end,
  and only they count for the target. The rough page's six tasks are among the first six.
- **Models:** `qwen3:14b` and `llama3.2:3b` on the owner's Ollama, with the guide, and with only `README.md` (what a visitor has today), both with three tries. A repair gets the last program and its error, not the whole history, so that the guide fits into the context.
- **The code of a model is checked before it runs:** only standard headers and `bare.h`, no files, processes or system calls. Then it runs in `bare test`.
- **Target:** `qwen3:14b` solves 4 of the 6 held-back tasks within three tries. If it doesn't, we report that number and decide with the owner what
  to do. We don't repair against those tasks. `llama3.2:3b` is reported without a target.
- What stays unknown is said: DeepSeek itself isn't tried, because it would need the owner's account.

## Order

1. The changes to Bare, each with tests.
2. The checker for the pages, with the first program.
3. `starter/`, the guide, then `AGENTS.md`.
4. The measurement: at most three rounds of repairs on the first six tasks, then the six held back, once.
5. The topic files, then the old docs' links and the roadmap.

All commits stay on the local branch `agent-guide`. Nothing is pushed without the owner's yes.

## Left to the builder

The wording, the apps in the examples and their look, the choice of rules once the trials show which matter, how the checker is split, and helper names inside Bare.
