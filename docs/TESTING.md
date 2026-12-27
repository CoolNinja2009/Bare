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

**3. Run it:** `bare test build/bin/widgets night.test`. Exit code 0: passed. 1: a check failed. 2: the script has a mistake,
or the app crashed or didn't start. A failure says what it found and what is near. Fix that line and run it again.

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
| `window "Title"` | the next commands are for this window |
| `resize 600x400`, `wait 2` | the window's size; seconds of the app's clock |
| `shot "a.png"`, `tree` | saves a picture; prints the tree |
| `close`, `expect exit` | presses the window's close button; the app has ended (only as the last line) |

**TARGET:** `button "Save"` (role and full name), `#save`, or `button "Delete" in #todo[1]` when there are several.
It must match one element.

**STATE:** nothing (it is visible), `gone`, `absent`, `checked`, `unchecked`, `selected`, `focused`, `enabled`, `disabled`,
`value "text"`, `contains "text"`, `count 3`.

- `gone`: it was there before, and now it isn't. `absent`: it was never there.
- `value` is for fields and sliders: `expect slider "Volume" value "40"`.

**Common mistakes**

- The text in a control is its name. Write `click button "Save"`, not `click text "Save"`.
- `answer-dialog` comes before the click that opens the dialog.
- If the app closes, end with `expect exit`.
- `expect` waits by itself, up to 5 seconds. Don't put `wait` before it.
- `type` adds to what is in the field. To replace it: `click` the field, `key shortcut+a`, `type "new"`.
- A list has only the rows in view. `scroll` to a row before you use it.
- After an action, `expect` what it changed. A script without `expect` tests almost nothing.

Three complete scripts:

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
answer-dialog "hello.md"
click #save_btn
expect list-item "hello.md" selected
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
font that can't be loaded. A `note` in the output doesn't fail it, but read it: it often says that a check proves less than it
seems to.

**What a user can't do fails.** A click goes to the middle of the element as real mouse input. It is refused if the element is
disabled, covered there or out of reach. Bare scrolls to an element that is out of view by itself.

**Time.** The app's clock is virtual: two seconds of animation take milliseconds, and the same script gives the same result.
Before each command Bare waits until nothing moves and nothing loads. An `expect` that isn't true takes about 5 real seconds to
fail, because the app may be waiting for a thread of its own.

### `bare tree --all`

It adds every other box as `(box)`, with the line of the source it comes from, and marks what looks like a mistake in the layout:

| Mark | Means |
|---|---|
| `clipped 40%` | that share of it is cut off, by a box around it or by the window |
| `cut` | letters are missing: an ellipsis, `.max_lines`, or a text wider than its box |
| `overflows by 24 px` | what is in it sticks out of it |
| `covered by ...`, `out of sight`, `has no size`, `fully transparent` | nobody can see it |

A mark is a hint. Bare can't know that an ellipsis is meant, or that a wallpaper is larger than the window on purpose. A value
that is too long for its field has no mark.

### `bare time`

`bare time build/bin/widgets` says how long the app takes to its first finished frame, without a window:

```
startup  widgets  release  windows  12 runs  partly cached (2 disk reads)
  bare_window called            30 ms   (27-35)
  first finished frame (CPU)    32 ms   (30-38)
  first finished frame (GPU)   354 ms   (305-453)
```

These are the median and the range, from just before the process starts. On Windows the CPU draws the first frames while the GPU
starts, so both are shown; on Linux and macOS the app waits for the GPU.

| Option | |
|---|---|
| `--runs 12` | starts that count. One more goes first and doesn't |
| `--max 100` | exit code 1 if the median of the app's real first finished frame is above 100 ms, 2 if it can't be measured |
| `--cpu`, `--gpu` | only what the CPU, or only what the GPU, draws |
| `--cold` | empties the file cache of the **whole computer** before each of 3 runs. Needs administrator or root rights |

It is not the time until a user sees something. It leaves out the system's window support, creating the window, the compositor
and the monitor, and the picture of the last run that Bare can show until then. Measure a release build; it warns about a debug one.

## Limits

**What counts as visible.** At least a strip of a few pixels is in view, it isn't fully transparent, and no single opaque box is
over all of it. These are not noticed, and pass:

- it is covered by several boxes together, by an image, by glass or by something translucent;
- its text has the colour of its background, or ends in an ellipsis.

**Long lists.** A list made with `bare_visible` has only the rows in view. So `count` doesn't count the others, and `gone` and
`absent` prove nothing about them. A note says so.

**Windows don't overlap.** A click reaches a window that another one would cover on a real desktop.

**Apps that fade.** Each command first waits, for up to 5 seconds, until the app is still. What is over by then can't be checked
or photographed. An animation that never ends only gets a note.

**Not tested at all:** the system's own part, such as creating windows, the compositor, native dialogs, input methods and a
real screen reader. Nothing compares pictures. `bare_rt` apps don't run. Without `--gpu` a canvas is only marked in pictures,
and an app that reads results back from the GPU fails with "this app needs --gpu".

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
CPU number, and one that calls `bare_prepare` gets a GPU number that is too high.

**Per system**

| | Windows | Linux | macOS |
|---|---|---|---|
| `bare test`, `bare tree` | works | see below | see below |
| `--gpu` | works, D3D12 and Vulkan | needs Vulkan; not run yet | not expected to work: SDL needs a real window for Metal |
| `bare time` | works | not run yet | only the CPU number expected |
| A window that the app makes itself, without Bare | can't appear: hidden desktop | can't appear: no display | **could appear** |

**Not checked on Linux and macOS yet.** Their last CI run had only the start of this: an app that starts, draws, and ends or
crashes. The commands, `expect`, `bare tree`, file dialogs, `--gpu` and `bare time` haven't been built there since.

## How weak models do with it

`tests/models/trial.py` measures it, with `qwen3:14b` and `llama3.2:3b` on local Ollama. A model gets the page above and the output of
`bare tree`, and writes scripts for six tasks. It may correct each script twice, from what `bare test` printed. A script counts
only if it passes on the app, and fails on copies of the app in which that thing is broken.

**There are no numbers yet:** the finished tool hasn't been through this trial. In an earlier one, before the tool was built,
`qwen3:14b` wrote three of six scripts as the language then was, and `llama3.2:3b` none.
