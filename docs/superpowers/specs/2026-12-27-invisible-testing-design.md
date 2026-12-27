# Invisible testing: `bare test`, `bare tree`, `bare time`

Status: approved by the owner on 2026-12-27.

## Why

Agents that build UI apps have to open the app, take screenshots and move the real mouse. That is slow and unreliable, and
windows keep popping up over whatever the user is doing. Bare can do better: an agent tests a whole app as text, and nothing
appears on the desktop.

This is the first of three projects, in this order:

1. **Invisible testing** (this document).
2. The guide file for agents, with every example in it tested by project 1.
3. Agents operating live apps (opt-in, probably MCP), reusing this project's commands.

## Goals

- Test a complete Bare app with its source unchanged: its own `main`, either loop style.
- Nothing visible on the desktop: no window, taskbar entry, focus change, sound, or real mouse and keyboard use.
- Tests are lines of text that a weak model can write. No C needed.
- A failure says what was expected, what was found and what is nearby, so the agent can fix it without a picture.
- The same script gives the same result every time.
- Startup timings without opening a window, labelled honestly.
- The same commands on Windows, Linux and macOS, including CI machines with no display.

## Non-goals

- Tests written in C, an MCP server, controlling an app that is already running.
- Testing the operating system's part: window creation, the compositor, real IMEs, native dialogs.
- Picture comparison against stored images. `shot` saves a picture; nothing judges it.
- `bare_rt` apps.

## What would make this a failure

- Anything flashes on the user's screen, even once.
- A test passes although a user couldn't do what it did, such as clicking a covered button.
- Tests that fail at random.
- A timing presented as something it isn't.

## Approaches considered

| Approach | Trade-off |
|---|---|
| **Text commands (picked by the owner)** | Easiest for weak models, no compiling, a crash is just a failed test. We maintain a small command language. |
| Tests in C | More powerful for complex logic, but each test must compile and weak models trip over C. |
| MCP first | Good for exploring live apps, but needs a server and setup, and is awkward for CI. Comes later, on top of these commands. |

## How it looks

```
bare tree build/bin/widgets
bare test build/bin/widgets settings.test
bare test build/bin/widgets -c 'click checkbox "Night mode"; expect checkbox "Night mode" checked'
bare time build/bin/widgets
```

Options for all three (`bare time` draws as described in its own section): `--size 760x560` (default: the size the app asks for), `--scale 1.5`, `--gpu`, `--timeout 30` (real
seconds for one launch), `--keep-profile`, and `-- args for the app`.

Exit codes: 0 passed, 1 a check failed, 2 the test couldn't run (bad script, app didn't start, crashed or timed out).

### `bare tree`

Prints the UI once it has settled, indented by nesting:

```
list-item "Kitchen" #room[1] [52,122 180x41]
checkbox "Night mode" checked [296,143 118x21]
slider "" 40 (0..100) [382,217 240x24]   ! no name: give it .a11y.label
button "Save" [384,467 73x41]
```

- `-c` runs commands first, so an agent can look at any state of the app.
- It also shows, as `box`, elements with no role that have an explicit ID or look clickable (a hover or press look, a cursor,
  focusable). Bare can't know whether the app reads `.clicked`, so this is a hint: `box #row[3] "Inbox" clickable?   ! no role`.
- `--all` adds every other box with its source line, whether it's clipped and what covers it.
- Password values are never printed.

### Commands

| Command | Does |
|---|---|
| `click TARGET`, `double-click`, `right-click`, `hover` | Real mouse events at the target's centre |
| `type "text"` / `type "text" in TARGET` | Text into the focused field, or clicks that field first; fails if no field has focus |
| `key ctrl+s` | A key chord. `shortcut+s` is Cmd on macOS and Ctrl elsewhere |
| `scroll TARGET 300` / `scroll TARGET to 5000` | Wheel by pixels, or to an item of a long list |
| `drag TARGET to TARGET`, `drag TARGET by 40 0` | Press, move over several frames, release |
| `wait 0.5` | Moves the app's clock forward |
| `resize 600x400` | Changes the window's size |
| `drop "path"` | Drops a file on the window |
| `answer-dialog "path"` / `answer-dialog cancel` | The answer for the next file dialog |
| `close` | Presses the window's close button |
| `expect exit` | The app has ended by itself; must be the last command |
| `window "title"` | The following commands are for this window |
| `expect TARGET [state]` | Checks, waiting for it if needed |
| `shot "file.png"` | Saves a picture |
| `tree` | Prints the tree at this point |

One command per line, or separated by `;` in `-c`. `#` followed by a space starts a comment.

**Targets:** `button "Save"` (role and exact name), `text "Kitchen"`, `#save`, `#room[1]`, or both as the tree prints them:
`edit "Name" #name`. Narrowed with `in`: `click button "Delete" in #todo[3]` (`in` also accepts the element itself). A target must match exactly one element. With several matches the command fails and lists
them. The text inside a control is its name, not a separate `text`: a list item "Kitchen" is `list-item "Kitchen"`. If a `text`
target is only found as a control's name, the failure says which target to write.

**States:** none (it exists and is visible), `gone`, `absent`, `checked`, `unchecked`, `selected`, `focused`, `enabled`, `disabled`,
`value "text"`, `contains "text"`, `count 3`.

`gone` fails if the target was never seen earlier in the run: a wrong target must not pass as "gone". `absent` is for things that
should never have been there, such as an error message.

These rules come from a trial on 2026-12-27 with two local models that got a one-page reference and six tasks. `qwen3:14b` solved
three as the language was then; two more fail only on spellings that are accepted now, and the last was a wrong `gone` that would
have passed unnoticed. `llama3.2:3b` solved none.

### A failure

```
FAIL settings.test:4  expect button "Save" enabled
  found    button "Save" #save disabled [384,467 73x41]
  after    click checkbox "Night mode"
  near     button "Reset" [296,467 78x41]
  picture  bare-test/settings-4.png
```

The first failure ends that script. App mistakes that Bare detects also fail the test: a duplicate ID, an unclosed container, a
Bare call outside a frame, an image or font file that can't be loaded. These few places get their own internal call; Bare's other
messages are printed as notes and don't fail anything. If the app ends by itself with commands left, that is a failure (exit
code 1). If the app crashes, the report names the command that was running and
shows the end of the app's own output.

## How it works

```
bare (command line)                        the app, unchanged
  reads the script, starts the app  ---->  Bare sees BARE_TEST and uses the headless platform
  waits, with a time limit                 runs the commands between frames
  prints the report                 <----  writes the report file, then bare_frame() returns false
```

**The app runs the whole script itself.** `bare` passes the paths of a script and a report file in environment variables. There
is no two-way connection and no open port, and the app's own `printf` can't damage the results. Every run starts from a fresh
app. The report is written line by line, so it survives a crash.

**Headless platform** (`src/backend/headless/`): a `BarePlatform` that never starts SDL's video part, so there is no code path
that could create a window. It has a private clipboard, one virtual monitor of a chosen size and scale, scripted file dialogs,
and several virtual windows. Sound uses the existing virtual playback.

`--gpu` is different: SDL refuses to make a GPU device unless its video part is running. There the platform starts SDL with its
`offscreen` driver, which has no real windows, and the renderer skips the swapchain. In the prototype, D3D12 made no window and
Vulkan's driver made hidden helper windows that were never visible.

**Virtual clock:** the platform's `time` only moves when Bare waits. When a frame is due at once, it moves 1/60 s. When Bare asks
to sleep until a timer, it jumps there. A two-second animation takes milliseconds to test and gives the same result every run.

**Settled** means no frame is due at once, and none of Bare's own background loads (pictures, video) is pending. Timers in the
future, such as a blinking caret, don't count. An animation that never ends is normal in some apps: after 5 virtual seconds the
command goes ahead, and the report notes "still animating".

**Actions** settle first, scroll the target into view, then check that it is enabled, isn't moving, and is really what the mouse
would hit at that point. Only then do they send mouse events through the normal input path. The screen-reader click is not used:
it skips the hit test, so a covered button would pass.

**`expect` waits.** If the check isn't true yet, it lets 5 virtual seconds pass at full speed. If it still isn't true, the app
may be waiting for one of its own threads, perhaps with a spinner on screen. So it goes on for up to 5 real seconds with the clock
at normal speed, and stops as soon as the check is true. `gone` works the same way. This means a wrong `expect` takes about 5
seconds to fail, and that "the same result every time" holds for apps whose own threads and network don't vary.

**`.disabled` (new public API).** Today `disabled` is only a note for screen readers: a button marked with it can still be clicked.
`BareBox` gets a real `.disabled`: the element and everything in it ignores the mouse, keys and focus, still blocks what is under
it, and is reported as disabled to screen readers and tests. The theme dims Bare's own widgets. An element with only the old
`.a11y.disabled` is shown as `disabled?` with a warning, and clicks on it go through, as they do for a user.

**Drawing.** By default the CPU renderer (`soft.c`) draws, on all three systems, only when a picture is needed or `bare time`
measures it. It can't draw canvases, so their area gets a clear placeholder and the report says "use --gpu". An app that reads results
back from the GPU would wait forever, so the first such read fails the test with "this app needs --gpu". `--gpu` draws into a
texture with no window or swapchain.

**The element tree** comes from the existing accessibility tree. `--all` adds the layout elements that have no role. `#room[1]` is
found by hashing the name the way the app does. A name table, filled only in test mode, lets the tree print IDs as names.

**The tool** is a small C program, CMake target `bare_cli` with the output name `bare` (the library already owns the target name
`bare`). It builds by default when Bare is the top-level project, and with `-DBARE_BUILD_CLI=ON` in an app's build.

## Nothing on the screen

- Without `--gpu`, no code in Bare that runs can open a window. With it, see the note on helper windows above.
- Bare never opens a native dialog in test mode. A file dialog without an `answer-dialog` fails the test.
- On Windows, `bare` also starts the app on a private desktop that is never shown and with no console. Even a message box made
  by the app itself can't appear. Such an app would hang, and the time limit then ends it.
- On Linux the app gets no `DISPLAY` or `WAYLAND_DISPLAY`. macOS has no equivalent, so a window that an app creates itself,
  outside Bare, could appear there. This is documented.
- Crash and assert dialogs are turned off.

Tests must not change the user's data either. The environment variables for home, app data and config point to a temporary
folder unless `--keep-profile` is given. Bare can't redirect absolute paths, network use, or Windows apps that ask the system for
known folders; the docs say so.

## `bare time`

By default it times what the app really does on that system. On Windows the CPU draws the first frame while the GPU starts, so both
are shown. On Linux and macOS the app waits for the GPU, so the first frame is the GPU's.

```
startup  widgets  release  windows  12 runs
  bare_window called            29 ms   (28-33)
  first finished frame (CPU)    33 ms   (31-38)   warm
  first finished frame (GPU)   297 ms   (290-340)   warm (2 disk reads)
not measured: starting the system's window support, creating a window, the compositor, the monitor
cold start: not measured (needs --cold with administrator rights)
```

(The layout is an example. The CPU and GPU times come from one prototype run each.)

- `--cpu` times CPU drawing only. If the GPU can't be used on a machine, the CPU number is shown with "not what users get here".
- An app whose first frame has a canvas has no CPU number: a placeholder doesn't count as a finished frame.
- Numbers are the median and range, in real time, counted from just before the process is started.
- Default 12 runs after one that is discarded. `--runs N` changes it. Runs go one after another so they don't disturb each other.
- Each of the two rows says how warm its starts were, by the median of the times that a start waited for the disk: 0 is `warm`, 1 to 4
  `warm (2 disk reads)`, more `partly cached (N disk reads)`. A few are normal on the GPU: Direct3D makes small files of its shader
  cache again at every start. If the number isn't known, it says `cache state unknown`.
- It says "first finished frame", never "time to visible". It names the build type, and warns about a Debug build.
- `--cold` empties the system's file cache before every start that counts, 3 for each row, or `--runs` up to 10. This
  needs administrator or root rights and slows the whole computer for a while, so it only happens when asked for. `bare` never asks
  for the rights itself: without them it says "not measured" and exits with 2. It leaves the graphics driver's shader cache alone and says so.
- `--max 100` fails when the median of the app's real first finished frame is above 100 ms. If that can't be measured on the
  machine, it exits with 2 instead of passing on another number. With `--cpu` it checks the CPU number.

## Platforms

| | Windows | Linux | macOS |
|---|---|---|---|
| CPU mode | Prototype works | Must be proven on CI | Must be proven on CI |
| `--gpu` | Prototype works on D3D12 and Vulkan | Needs Vulkan (Mesa's software one on CI) | Uncertain: SDL wants a Metal view. May ship as "not supported yet" |
| `--cold` | Administrator | Root | Root |

CPU mode on all three systems is required to call this finished. `--gpu` on macOS isn't; without it, `bare time` on macOS can only
give the CPU number, labelled as such.

## Order of work

1. Headless platform, virtual clock and CPU drawing. Prove it on all three systems in CI before going further.
2. `.disabled`, then the script runner, targets (boxes without a role included), `bare tree` and `bare test`.
3. `--gpu`.
4. `bare time`, which needs both ways of drawing.
5. `tree --all` and its layout checks.

## How we know it works

- Headless unit tests for the script parser, target matching, the virtual clock and settling.
- End-to-end tests in `ctest` that run `bare test` on the existing examples: `widgets`, `editor`, `scroll`, `windows`.
- Tests that must fail, and do: a covered button, a disabled button, two matches, a missing dialog answer, a crash, a hang,
  an app that ends too early.
- A test app that loads on a thread behind a spinner passes 50 times in a row.
- On Windows, a test that watches every desktop while a script runs and finds no visible window of the app.
- The same script run 50 times gives the same report.
- The trial with `qwen3:14b` and `llama3.2:3b` is repeated with the real tool, letting the models read its error messages and try
  again. It is a measurement, not a pass mark.
- GCC and MSVC build without warnings. Normal apps behave as before, and pay only one environment check at startup.

## Left to the builder

File names inside `src/`, the report file's format, exact wording of messages, the drag's number of steps, how page faults are
used to label runs, and how the CPU renderer is shared with the SDL3 backend.
