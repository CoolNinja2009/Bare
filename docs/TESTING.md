# Testing an app with `bare`

`bare` runs a Bare app with nothing on the desktop: no window, no sound, no real mouse. The app isn't changed.
Bare's build makes the tool: `build/bin/bare`. In an app's own build, add `-DBARE_BUILD_CLI=ON`.

## The page to copy from

**1. Get the names.** `bare tree build/bin/widgets` prints what is in the window, a line for each element:

```
list-item "Kitchen" #room[1] [52,122 180x41]
checkbox "Night mode" unchecked [296,143 118x21]
slider "Volume" 40 (0..100) [382,217 240x24]
```

The start of a line is a TARGET: `checkbox "Night mode"`, `#room[1]`. `[x,y WxH]` and what follows `!` are not part of it.

**2. Write a script**, one command on a line, in a file such as `night.test`. A comment is `# ` and text.

**3. Run it:** `bare test build/bin/widgets night.test`. Exit code 0: passed. 1: a check failed, or the app
ended too early. 2: the script has a mistake, the app crashed or didn't start, or the run took longer than `--timeout`. A failure
says what it found and what is near. Fix that line and run it again. A `note` isn't a failure.

| Command | Does |
|---|---|
| `click TARGET` | also `double-click`, `right-click`, `hover` |
| `type "text" in TARGET` | clicks the field, then types. `type "text"` types where the focus is |
| `key enter` | a key or a chord: `key tab`, `key shift+tab`, `key shortcut+a` (Ctrl, on macOS Cmd) |
| `scroll TARGET to 50` | brings item 50 of a list into view, counted from 0. `scroll TARGET 300`: by pixels |
| `drag TARGET to TARGET` | or `drag TARGET by 40 0` |
| `expect TARGET STATE` | checks |
| `answer-dialog "a.txt"` | answers the next file dialog. `answer-dialog cancel` cancels it |
| `drop "a.txt"` | drops a file where the mouse is |
| `window "Title"` | the next commands are for the window with this full title |
| `resize 600x400`, `wait 2` | the window's size; seconds of the app's clock |
| `shot "a.png"`, `tree` | saves a picture; prints the tree |
| `close`, `expect exit` | presses the window's close button; the app has ended, with exit code 0 (only as the last line) |

**TARGET:** `button "Save"` (role and full name), `#save`, or `button "Remove" in #file[2]` when there are several.
It must match one element.

**STATE:** nothing (it is visible), `gone`, `absent`, `checked`, `unchecked`, `selected`, `focused`, `enabled`, `disabled`,
`value "text"`, `contains "text"`, `count 3`.

- `gone`: it was there before, and now it isn't.
- `absent`: it isn't there now. It looks once and doesn't wait. For what must not appear later, put `wait 3` before it.
- `value` is for fields and sliders: `expect slider "Volume" value "40"`.

**Common mistakes**

- The text in a control is its name. Write `click button "Save"`, not `click text "Save"`.
- `answer-dialog` comes before the click that opens the dialog.
- If the app closes, end with `expect exit`.
- `expect` waits by itself, up to 5 seconds (only `absent` doesn't). Don't put `wait` before the others.
- `type` adds to what is in the field. To replace it: `click` the field, `key shortcut+a`, `type "new"`.
- A list has only the rows in view. `scroll` to a row before you use it.
- After an action, `expect` what it changed. A script without `expect` tests almost nothing.

Three complete scripts. The last one saves a file in the folder where you start it.

```
# night.test: bare test build/bin/widgets night.test
expect checkbox "Night mode" unchecked
click checkbox "Night mode"
expect checkbox "Night mode" checked
click list-item "Kitchen"
expect list-item "Kitchen" selected
expect list-item "Living room" count 1
click slider "Volume"
expect slider "Volume" value "50"
expect text "40%" gone
```

```
# signup.test: bare test build/bin/editor signup.test
type "Ada" in edit "Ada Lovelace"
key tab
type "ada"
click box "Sign up"
expect text "Almost: a name, an email with @ and 8+ password characters."
type "@example.com" in edit "ada@example.com"
expect edit "ada@example.com" value "ada@example.com"
type "correct horse" in edit "8 characters or more"
key enter
expect text "Welcome, Ada! (0 characters of bio)"
```

```
# save.test: bare test build/bin/write save.test
type "Hello. " in #editor
answer-dialog "bare-save-example.md"
click #save_btn
expect list-item "bare-save-example.md" selected
close
expect exit
```

## The rest of the tool

Without a script, `bare test APP` only starts the app and lets it settle. `-c` takes commands in place of a file, with `;`
between them. In Windows PowerShell and cmd the quotes in `-c` get lost, so use a file there:

```bash
bare test build/bin/widgets -c 'click button "Save"; expect text "Saved 1 time."'
bare tree build/bin/widgets -c 'click list-item "Kitchen"'
```

| Option | |
|---|---|
| `--size 760x560` | the window's size, in place of the app's own |
| `--scale 1.5` | physical pixels for a logical one |
| `--gpu` | the app's own shaders run too, on this computer's GPU, still without a window |
| `--timeout 60` | real seconds for the whole run, 30 by default |
| `--keep-profile` | the app sees the user's own settings and files |
| `-- a b` | arguments for the app, always last |

A failure saves a picture in the folder `bare-test`, where the command was started. Paths in a script start from there too.
Bare's own complaints fail a test as well: a duplicate ID, an unclosed container, a Bare call outside a frame, an image or
font that can't be loaded, and a file that is loaded in every frame (`bare_image_load`, `bare_font_load`, `bare_doc_load`
or `bare_sound_load` with the same path three frames in a row): load it once, before the loop. Read the notes of a test
that passed: one often says that a check proves less than it seems to.

A check that fails right after `wait` can come with a `hint`: nothing asked for a frame while the script waited. An app
sleeps until there is input, so a clock of its own stands still. `bare_every(1)` or `bare_wake_in(1)` wakes it, and
`bare_time()` is its clock, not `time()`.

`hint     the app asked for the Enter key, but edit "Name" took it`: a focused field or button gets some keys before the app
does, so `bare_key_pressed` said false. For Enter in a one-line field use its `.submitted`; a field keeps what it types with; else `bare_focus(0)` after the click.

`hint     text "Are you sure?" was there for one frame only, right after the click`: `.clicked`, `.submitted`, `.changed` and
`bare_key_pressed` are true in one frame, so what stands inside their `if` is drawn once. Set a bool there, `asking = true;`, and draw the
question under `if (asking)`. The bool is declared before the loop: in the loop it starts over in every frame, which looks the same.
The hint stays away when it isn't sure: if the app itself went on to something else after that frame, or if more than 1,024 elements have a name.

`hint     the window is 300 x 150 and this needs at least 216 of height`: a click or a check is for something past the lower or right
edge. Make the window larger. The number is the least that everything there now has room in, so what is shown later needs more. If that would
be more than 1600 x 900, or the script or `--size` gave the window its size, the hint is to let a box around it scroll:
`.scroll = BARE_SCROLL_Y`. It needs a `.height` for that, as `.height = BARE_GROW`. In nested boxes only the one that the hint names helps.

`hint     it was there until click button "Delete"`: what the check looks for left then. Either that command shouldn't take it away, or
something should have brought it back. `it was there in the first frame, and gone in the next one, without any input`: the app changes
something by itself in every frame, such as `question++` in the loop.

`hint     it stands in two texts: "Milk:" and "0"`: a check is for one text, and a screen reader says one line in one piece too. With
`the only difference: the app's text has "$" before "0"` the text is there but for that sign. Change the app or the script, whichever is wrong.

`hint     slider "Volume" was moved to 50, and then the app itself set its variable to 0`: something in the loop, such as `if (mute) volume = 0;`,
runs in every frame and undoes what the user does. It belongs in the `if` of what it follows from: `if (bare_button("Mute").clicked) volume = 0;`.

`hint     edit "Celsius" took Enter (.submitted was true), and no text on the screen changed`: nothing in the app reads the `.submitted` of
that field, or what it does shows nowhere. `if (bare_button("Convert").clicked || in.submitted)` lets both do the same.

`hint     a text beside a field doesn't name it`: `edit "Celsius"` is found by the field's `.label`, or by its `.placeholder` without one.

`hint     only the numbers differ`: a wrong sum looks like this, and so does a clock that stands still. Look at how the number is
worked out first. If time should change it, call `bare_every(1)` in each frame.

`hint     "Score: 19 of 3" changed in 5 frames after one click`: the loop runs for every frame, so a `score++` in it counts them.
What happens once belongs in `if (bare_button("Paris").clicked) { ... }`.
`"35 of 5" changed in 6 frames without any input` is the same from the start: a count that is made anew in every frame starts with
`count = 0;` inside the loop. It is said only when the number has gone past the wanted one: "Loading 6%" has yet to get to 100.

`hint     only the numbers differ, and frames came`: the app draws, but the number stays. Look at how it is worked out first. If it is a
clock: `time()` and `clock()` go by the real time, and in a test 5 seconds pass in a moment, so use `bare_time()`.

`note only the test drew the frame that shows this`: the check passed, but in the app the text would come late or never. A test draws a
frame when its waiting ends, and the app had asked for none: call `bare_every(1)` in each frame, or `bare_wake_in(3)` for one moment. It is
said only of an app that calls `bare_time` or `bare_dt`: in others the change can come from a thread that is about to call `bare_wake`.

`BARE_CAPTURE`, `BARE_RECORD`, `BARE_EVENTS` and the variables that go with them don't reach the app. A note says so. Use `shot`.

**What a user can't do fails.** A click goes to the middle of the element as real mouse input. It is refused if the element is
disabled, covered there or out of reach. Bare scrolls to an element that is out of view by itself.

**Time.** The app's clock is virtual: two seconds of animation take milliseconds, and the same script gives the same result.
Before each command Bare waits until nothing moves and nothing loads. An `expect` that isn't true takes about 5 real seconds to
fail, because the app may be waiting for a thread of its own. Only `absent` doesn't wait: it looks once, and a `note` says so if that
was right after an action. It doesn't check either that the target was never there.

### `bare tree --all`

It adds every other box as `(box)`, with the line of the source it comes from, and marks what looks like a mistake in the layout:

| Mark | Means |
|---|---|
| `clipped 40%` | that share of it is cut off, by a box around it or by the window |
| `cut` | letters are missing: an ellipsis, `.max_lines`, or a text wider than its box. One that is too tall for its box is `clipped` |
| `overflows by 24 px` | what is in it sticks out of it |
| `covered by ...`, `out of sight`, `only a 2 px strip in view`, `has no size`, `fully transparent` | nobody can see it, or hardly |

`bare tree` without `--all` prints the last row's marks too, and `no name`, `no role` and `.a11y.disabled doesn't stop clicks`: what a
script or a screen reader can't find or use. `! no name: give it .label` is for controls: `bare_slider(&volume, 0, 100, .label = "Volume")`.
`! only 18 wide, can't be moved` (a slider) or `only 24 wide while empty` (an input) is often `.width = BARE_GROW` in a row
that has no `.width`: a row is as large as its content, so there is nothing to grow into. A failure that has to do with the
control says it too, as a `hint`.

A mark is a hint. Bare can't know that an ellipsis is meant, or that a wallpaper is larger than the window on purpose.

### Hints after a failed build

An app made with `bare_add_app` is compiled through `bare cc`. When the compiler fails, up to three lines follow its own output,
with the names that `bare.h` really has:

```
hint     main.c:10: BareTextStyle has no "font_size": use .size. It has: size id style font weight ...
hint     main.c:12: Bare has no "bare_label": use bare_text(str, ...)
hint     main.c:29: "muted" is a colour, not a style. Write .color = bare_theme()->muted
```

They know mistakes with Bare's names, styles and answers, and C's own functions without their `#include` (one line more for all of
those), in the English messages of GCC, Clang and Visual Studio's compiler. No hint says nothing about the build. `-DBARE_HINTS=OFF`
turns them off. They need CMake 3.25 and a Ninja or Makefiles generator: Visual Studio's own has no place for it. For another build
system: `bare cc --header path/to/bare.h -- gcc -c main.c`.
On Windows a command line has room for 32,767 characters, and the part up to `--` counts too.

### `bare time`

`bare time build/bin/widgets` says how long the app takes to its first finished frame, without a window:

```
startup  widgets  release  windows  12 runs
  bare_window called            30 ms   (27-35)
  first finished frame (CPU)    32 ms   (30-38)   warm
  first finished frame (GPU)   354 ms   (305-453)   warm (2 disk reads)
```

This is shortened: below the numbers it says what isn't in them. They are the median and the range, from just before the process
starts. On Windows the CPU draws the first frames while the GPU starts, so both are shown; on Linux and macOS the app waits for the GPU.

The end of a row says where the app's files came from, by the median of its starts:

- `warm`: from memory, with at most 4 reads from the disk;
- `partly cached (N disk reads)`: more than that. Run it again;
- `cache state unknown`: the system doesn't say.

| Option | |
|---|---|
| `--runs 12` | starts that count. One more goes first and doesn't |
| `--max 100` | exit code 1 if the median of the app's real first finished frame is above 100 ms, 2 if it can't be measured. With `--cpu` or `--gpu` it judges that number |
| `--cpu`, `--gpu` | only what the CPU, or only what the GPU, draws |
| `--cold` | empties the file cache of the **whole computer** before every start that counts: 3 for the CPU's time and 3 for the GPU's, or `--runs` for each, 10 at most. Every program is slower for a while. Needs administrator or root rights |

It is not the time until a user sees something. It leaves out the system's window support, creating the window, the compositor
and the monitor, and the picture of the last run that Bare can show until then. Measure a release build; it warns about a debug one. `release` and `debug` say how Bare was built, not the app.

## Limits

**What counts as visible.** At least a strip of a few pixels is in view, it isn't fully transparent, and no single opaque box is
over all of it. These are not noticed, and pass:

- it is covered by several boxes together, by an image, by glass or by something translucent;
- its text has the colour of its background, or ends in an ellipsis.

**Long lists.** A list made with `bare_visible` has only the rows in view. So `count` doesn't count the others, and `gone` and
`absent` prove nothing about them. A note says so.

**Windows don't overlap.** A click reaches a window that another one would cover on a real desktop. A window with `.parent` can't be
opened, as there is no other program's window to put it into.

**What `--all` leaves unmarked on purpose**, because it is usually meant:

- a box with `.offset`, or an absolute one without children, that hangs over an edge and has no text, role or click: a glow, a carousel.
  A carousel at its first page has no offset yet, so it is still called `clipped`;
- a small box that sticks out equally on both sides of a thin one, as the knob of a slider does;
- a box that another layer of the same thing covers, an empty box that only makes room, a text without letters, Bare's own scrollbars.

A value that is too long for its field has no mark either.

**Apps that fade.** Each command first waits, for up to 5 seconds, until the app is still. What is over by then can't be checked
or photographed. An animation that never ends only gets a note.

**Not tested at all:** the system's own part, such as creating windows, the compositor, native dialogs, input methods and a
real screen reader. Nothing compares pictures. Without `--gpu` a canvas is only marked in pictures,
and an app that reads one back (`bare_canvas_read`) fails with "this app needs --gpu".

**`bare_rt`.** Apps that link it can't be tested or timed yet: `bare` says so, with exit code 2.

**Apps that are shipped.** Anyone who can set `BARE_TEST` for an app can run it hidden. Build Bare with `-DBARE_TESTABLE=OFF` to leave all of
this out of the app: then the variable does nothing, and `bare` can't test it. On Linux and macOS a setuid or setgid program ignores
`BARE_TEST` in any case.

**The exit code of the app.** If the app ends with another code than 0 after its script is done, the test passes with a note. Only
`expect exit` needs 0.

**Passwords.** `tree` never prints the value of a password field. But the text of a script's own `type` command is shown when
that line, or the one after it, fails. Don't put a real password in a script.

**Ending by `_exit`** or `TerminateProcess`: a mistake that Bare found in the very last frame can go untold.

**Before the first window.** A failed load is only a line in the app's output there, it doesn't fail the test. With MSVC's debug
runtime an `abort()` that early reads as "timed out", not as "crashed".

**Dragging.** If the tool can't tell whether a thing under the mouse is carried along or is in the way, it refuses the drop and
says so. Then use `drag TARGET by X Y`.

**Pictures of failures** are named after the script and the line, so two scripts with the same name overwrite each other's.

**The user's files.** The app gets a new, empty home folder, which is deleted afterwards: `HOME`, `USERPROFILE`, `APPDATA`,
`LOCALAPPDATA` and `XDG_...` lead there. It can still reach what it finds in another way:

- absolute paths, the folder it is started in, the registry and the network;
- Windows' known folders, if it asks the system for them. A Documents folder that the user moved, to OneDrive or another
  drive, is then the real one;
- the system's thumbnail cache on Windows: `bare_picture` may add to it;
- on Linux and macOS the real home, if it asks `getpwuid` or, on macOS, Apple's own calls.

**`bare time`.** `--cold` has never been run with the rights it needs: only its refusal is tested. The graphics driver's own
shader cache isn't emptied by it. An app whose first frame has a canvas has no
CPU number, and one that calls `bare_prepare` gets a GPU number that is too high. An app with `bare_window_cpu(true)` still gets a GPU row,
though its users never wait for the GPU.

**Per system**

| | Windows | Linux | macOS |
|---|---|---|---|
| `bare test`, `bare tree` | works | works | works |
| `--gpu` | works, D3D12 and Vulkan | works, needs Vulkan: run only on Mesa's software driver | not supported yet: exit code 2 |
| `bare time` | works | works | only the CPU number |
| A window that the app makes itself, without Bare | can't appear: hidden desktop | can't appear: no display | **could appear** |

On Windows a `waitfor.exe` can stay for up to 5 minutes after a run. It keeps the hidden desktop for the next one, and can be ended at any time.

Every test passes on Windows 11 (GCC, MSVC), Arch Linux (GCC, clang) and macOS 26 on an Intel processor, where those of `--gpu` are
skipped (2026-12-29). Not run yet on Apple silicon, on a Mac's or a Linux computer's own graphics card, or on Ubuntu.

## How weak models do with it

### Writing tests

`tests/models/trial.py` measures it, with `qwen3:14b` and `llama3.2:3b` on local Ollama. A model gets the page above and the output of
`bare tree`, and writes scripts for six tasks. It may correct each script twice, from what `bare test` printed. A script counts
only if it passes on the app, and fails on copies of the app in which that thing is broken.

One run of each, 2026-12-27, temperature 0:

| Solved after | 1 try | 2 tries | 3 tries |
|---|---|---|---|
| `qwen3:14b` | 2 of 6 | 5 of 6 | 5 of 6 |
| `llama3.2:3b` | 1 of 6 | 2 of 6 | 2 of 6 |

- `qwen3:14b` wrote `visible` or `present` after a target three times. The message says to leave it out, and the next script ran.
- Its miss passes, but tests too little: the script checks that a text comes after two seconds, not that it isn't there before.
- `llama3.2:3b` mostly misread the task, such as deleting all three items, and repeated a script that had failed.

Six tasks on one small app say little about others. Read what a weak model writes: a script that passes can still test nothing.

### Writing apps

`tests/models/apps.py` measures [the guide for agents](../agents%20please%20read%20this%20file%20and%20do%20what%20it%20tells.md). A model reads it, and
writes a whole app from a description. It has three tries: after each it gets what the compiler or `bare test` printed. An app counts if
it passes a script that the model never sees. To compare, the same with only [README.md](../README.md).

Measured 2026-12-29 and 30: the average of three runs at temperature 0.4, solved within three tries, of 6 (in brackets: at the first try).
Context 20,480 tokens, thinking off where a model allows it, on an RTX 5070 with 12 GB. The time is for one app with all its tries and builds.

| Model | Size | On the GPU | Tokens a second | Time | Held-back apps | Used apps | Open apps | Held-back, README only |
|---|---|---|---|---|---|---|---|---|
| `gemma4:12b` | 8.0 GB | 100 % | 172 | 9 s | **5.3** (2.7) | 5.0 (2.3) | 5.3 (5.3) | 0.0 (0.0) |
| `gpt-oss:20b` | 13 GB | 70 % | 69 | 19 s | **5.0** (3.3) | 5.0 (3.3) | 6.0 (3.7) | 0.3 (0.0) |
| `gemma4:e4b` | 6.6 GB | 100 % | 262 | 12 s | **3.0** (2.7) | 2.7 (1.7) | 3.7 (3.7) | 0.0 (0.0) |
| `qwen3:14b` | 9.3 GB | 80 % | 14 | 75 s | **3.0** (2.7) | 2.7 (0.7) | 4.0 (2.7) | 0.0 (0.0) |
| `ministral-3:8b` | 6.0 GB | 100 % | 86 | 18 s | **2.3** (1.0) | 3.3 (0.7) | 4.3 (3.0) | |
| `qwen2.5-coder:14b` | 9.0 GB | 78 % | 12 | 75 s | **1.7** (0.7) | 3.3 (1.7) | 5.0 (3.0) | |
| `qwen2.5-coder:7b` | 4.7 GB | 100 % | 109 | 18 s | **1.0** (0.3) | 1.3 (0.3) | 3.3 (2.3) | |
| `qwen3.5:9b` | 6.6 GB | 100 % | 97 | 26 s | **0.7** (0.0) | 1.3 (0.0) | 3.0 (1.0) | |
| `qwen3.5:4b` | 3.3 GB | 100 % | 146 | 19 s | **0.7** (0.0) | 0.7 (0.0) | 3.0 (1.3) | |
| `deepseek-coder-v2:16b` | 8.9 GB | 67 % | 53 | 30 s | **0.0** (0.0) | 0.7 (0.7) | 2.3 (1.3) | |
| `llama3.2:3b` | 2.0 GB | 100 % | 153 | 21 s | **0.0** (0.0) | 0.0 (0.0) | 0.0 (0.0) | |

**Which cheap model to use:**

- **`gemma4:12b` is the sweet spot.** It solves the most held-back apps, takes the least time for one, and fits on a graphics card with 12 GB.
- `gpt-oss:20b` is as good, as far as three runs can tell, and takes twice as long on this card, where a third of it doesn't fit.
- `gemma4:e4b` is for smaller cards. It solves half. When its first program fails, more tries seldom help.
- The others aren't worth it. Size says little: `qwen3:14b` and `qwen2.5-coder:14b` are bigger than `gemma4:12b`, slower and worse.
- Give a model a second try with what `bare test` printed: for most it brings the most. The third brings little.

How to read the table:

- **The held-back apps are the result; the aim was 4 of 6.** `gemma4:12b` and `gpt-oss:20b` reach it. `qwen3:14b`, with which the guide was
  first tried, doesn't. Nobody who repaired the guide or the messages had seen these apps. They were repaired with the open and the used
  ones, so those numbers flatter them.
- With only the README these models solve next to nothing: the guide makes the difference. The other seven weren't tried without it this time.
- Three runs of six apps are few: the runs of one model differ by up to three apps. A difference of one between two models means nothing.
- The used apps were the held-back ones of 2026-12-28. The new ones check more, so numbers of that day can't be compared.
- A program can be right and still fail, when it does what was asked in a way that the script doesn't expect.
- The apps were built with GCC and Ninja, with the hints of `bare cc`. Afterwards some hints and one line of the guide were corrected.

Hosted models weren't measured.
