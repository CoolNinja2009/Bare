# Bindings: Shared Base and Python Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Bare as one shared library with generated raw bindings, and a complete, tested Python layer on top.

**Architecture:** `bare_shared` links the existing static libraries into a DLL / .so / .dylib. `bindings/generate.py` reads `include/bare.h` once into a model, and small writers turn the model into export lists, a layout checker and Python's raw module. The Python layer is handwritten over that module with `ctypes`.

**Tech Stack:** C11, CMake 3.24, Python 3.10+ (`ctypes`, `unittest`), `pycparser` for the generator only.

**Spec:** [docs/superpowers/specs/2026-12-28-language-bindings-design.md](../specs/2026-12-28-language-bindings-design.md). Read it first. This plan covers steps 1 and 2 of its order. C++, Rust and Go each get their own plan after this one, on the generator as it ends up here.

## Global Constraints

- Everything outside `bindings/` stays C11. `bare.h` gains `bare_free` and nothing else. Existing apps and the static libraries don't change.
- The shared target and file are called `bare_shared`; `BARE_BUILD_SHARED` is OFF by default.
- The Python package needs no compiler and no third-party package. Python 3.10 or later.
- Generated files are committed and start with a line that says so. Running the generator again changes no file.
- 0 or unset means default. `bare.ZERO` is `-0.0`.
- Automatic IDs hash the **address** of the file name: one C string per file name, kept for the life of the process.
- No test may show a window: run apps only through `ctest` or `bare test`. Never run `bench/bench.ps1`.
- GCC and MSVC build without new warnings. All existing `ctest` suites keep passing.
- Work in a worktree on the branch `language-bindings`. Commits are by CoolN with no `Co-Authored-By`. Never push without the owner's yes.

Build and test (Git Bash; the subshell matters because MinGW shadows the Windows Python):

```bash
(export PATH="/j/msys/mingw64/bin:$PATH"; cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_C_COMPILER=gcc -DBARE_BUILD_SHARED=ON \
  -DPython3_EXECUTABLE="C:/Users/cooln/AppData/Local/Programs/Python/Python312/python.exe"; cmake --build build && ctest --test-dir build --output-on-failure -j8)
```

Known from a trial on 2026-12-28: a DLL of the static libraries works from `ctypes`, `bare tree` and `bare test` drive
`python.exe` through it (`bare test FULL/PATH/python.exe my.test -- app.py`), and 1,000 boxes took about 2 ms.

## Review Focus

1. Ctrl+C in the terminal while the app is idle: `bare.frame` sleeps in C, so Python would not see it until the mouse moves. It must stop at once (Task 6).
2. An exception, `return` or `break` inside `with bare.row():`: the container closes and the next frame is intact (Task 4).
3. Code typed in a REPL or run with `exec`, where the file name is `<stdin>` or `<string>`: stable IDs, no crash (Task 4).
4. Paths with spaces and non-ASCII letters, for the library, images and documents (Tasks 3 and 6).
5. A misspelt option, or a wrong type (`width="300"`): an error that names the option, never a silent default (Task 4).

## Files

```
bindings/generate.py             command line: writes everything below; --check only compares
bindings/generator/model.py      bare.h -> Model (structs, enums, constants, functions, callbacks)
bindings/generator/constants.py  the table of value macros, and the ignore list
bindings/generator/exports.py    -> bindings/exports/bare_shared.{def,map,exp}
bindings/generator/abi.py        -> bindings/abi/abi.c
bindings/generator/python.py     -> bindings/python/bare/_raw.py, _options.py
bindings/shared.c                the shared target's own source (a comment and one declaration)
bindings/tests/test_generator.py
bindings/python/bare/__init__.py the public names
bindings/python/bare/_lib.py     finds and loads the library
bindings/python/bare/_call.py    options, call sites, callbacks
bindings/python/bare/elements.py boxes, containers, text, visible
bindings/python/bare/widgets.py  button, checkbox, slider, list_item, input, editor
bindings/python/bare/window.py   windows, loops, input state, clipboard, dialogs
bindings/python/bare/media.py    fonts, images, sounds, video
bindings/python/bare/doc.py      Doc
bindings/python/examples/        hello.py, widgets.py
bindings/python/tests/           test_*.py, apps/*.py, scripts/*.test
bindings/python/README.md, pyproject.toml
```

---

### Task 1: The header model and the generator's checks

**Files:** Create `bindings/generate.py`, `bindings/generator/{__init__,model,constants}.py`, `bindings/tests/test_generator.py`.

**Interfaces:**
- Produces: `parse(header: str) -> Model`. `Model` has `structs: list[Struct]`, `enums: list[Enum]`, `functions: list[Function]`, `callbacks: list[Callback]`, `aliases: dict[str, str]`, `constants: list[Constant]`. `Struct(name, fields: list[Field], opaque: bool)`, `Field(name, type: Type)`, `Enum(name | None, values: list[tuple[str, int]])`, `Function(name, result: Type, params: list[Field])`, `Callback` the same. `Type(kind, name, to: Type | None, count: int)` with `kind` one of `void bool int float enum struct pointer array callback`.
- `CONSTANTS: list[Constant(name, type, value)]`, where `value` is a number, or a dict of fields for struct constants. `IGNORED: set[str]`.
- `generate.py [--check]`: writes the outputs, or exits 1 and names each file that differs.

- [ ] **Step 1: Write the failing tests** in `test_generator.py` (`unittest`):

```python
def test_box(self):
    box = next(s for s in M.structs if s.name == "BareBox")
    self.assertEqual([f.name for f in box.fields[:4]], ["id", "style", "width", "height"])
    self.assertEqual(box.fields[1].type.to.name, "BareBox")
def test_array_sizes_come_from_macros(self):
    f = {f.name: f for f in next(s for s in M.structs if s.name == "BarePass").fields}
    self.assertEqual(f["inputs"].type.count, 16)
def test_opaque(self): self.assertTrue(next(s for s in M.structs if s.name == "BareDoc").opaque)
def test_variadic_functions_are_left_out(self): self.assertNotIn("bare_textf_", {f.name for f in M.functions})
def test_unknown_value_macro_is_an_error(self):
    with self.assertRaisesRegex(ValueError, "BARE_NEW_THING"):
        parse(HEADER.replace("#define BARE_WHITE", "#define BARE_NEW_THING 7\n#define BARE_WHITE"))
def test_check_passes_on_the_committed_files(self): self.assertEqual(generate.main(["--check"]), 0)
```

- [ ] **Step 2:** Run `python -m unittest bindings/tests/test_generator.py -v`. Expected: import error.
- [ ] **Step 3: Implement.** The generator needs no compiler: strip comments, `#include`s, `#ifdef __cplusplus` blocks and macros, substitute integer macros in array sizes, prepend `typedef`s for `bool`, `size_t` and the `stdint` types, then parse with `pycparser`. Every object-like `BARE_` macro must be in `CONSTANTS`, `IGNORED` or be an integer literal that is picked up by itself. Function-like macros are listed in `IGNORED` too; an unknown one is an error. `BARE__` names are skipped.
- [ ] **Step 4:** Run the tests again. Expected: all pass.
- [ ] **Step 5: Commit** `Bindings: bare.h as a model`, with the spec and this plan.

### Task 2: The shared library and the layout checker

**Files:** Create `bindings/shared.c`, `bindings/generator/{exports,abi}.py` and their outputs, `bindings/CMakeLists.txt`. Modify `CMakeLists.txt`, `include/bare.h` and `src/core/text.c` (`bare_free`), `tests/test_text.c`.

**Interfaces:**
- Consumes: `Model`.
- Produces: C function `void bare_free(void *p)` (NULL is fine). CMake target `bare_shared`. Program `bare_abi`, which prints one line per fact: `size BareBox 0`, `offset BareBox.width 0`, `value BARE_GROW -1`, `value BARE_SHADOW_SOFT.blur 24`, with the real numbers. `bare_abi` prints floats with `%.9g`.

- [ ] **Step 1: Failing test** in `tests/test_text.c`: `bare_free(NULL)` returns, and `bare_free` takes the result of `bare_text_pixels("A", 0, 20, ...)`. Build; expected: `bare_free` undeclared.
- [ ] **Step 2: Add `bare_free`** beside `bare_text_pixels`. Its comment says why: a caller in another C runtime can't use its own `free`. Point the two "free() it" comments in `bare.h` at it; plain `free()` stays valid for static linking.
- [ ] **Step 3: Write the exports.** All of `Model.functions` plus `bare_textf_`. A `.def` for Windows (GCC and MSVC both read it), a version script for Linux (`local: *;`), a symbol list with leading underscores for macOS.
- [ ] **Step 4: Add the target.** `BARE_BUILD_SHARED` sets `CMAKE_POSITION_INDEPENDENT_CODE ON` before SDL is fetched. Link `$<LINK_LIBRARY:WHOLE_ARCHIVE,bare>` and `bare_core` the same way. With MinGW, link `-static-libgcc` and winpthread statically, so the DLL needs only system DLLs. No `lib` prefix on Windows.
- [ ] **Step 5: Tests in ctest:** `bindings_exports` (the library exports exactly the list: load it with `ctypes`, look up every name, and check that `SDL_Init` is absent), `bindings_generator` (Task 1's tests; skipped if `pycparser` is missing). When Python isn't found, add the tests with the `DISABLED` property so they show as not run.
- [ ] **Step 6:** Build with GCC and with MSVC, and run `ctest -R "bindings|text" -j8` in both. Expected: pass, and `bare.lib` in the MSVC build is still the static library.
- [ ] **Step 7: Commit** `Bare as a shared library`.

### Task 3: Python's raw module

**Files:** Create `bindings/generator/python.py`, `bindings/python/bare/{_raw,_options}.py` (generated), `bindings/python/bare/_lib.py`, `bindings/python/tests/{test_abi,test_lib}.py`.

**Interfaces:**
- Produces: `_lib.load() -> ctypes.CDLL`, `_lib.find() -> str`. `_raw` has one `ctypes.Structure` per struct under its C name, `CFUNCTYPE`s for callbacks, enum values and constants without `BARE_` (`GROW`, `KEY_A`, `SHADOW_SOFT`), and `lib` with `argtypes` and `restype` set for every function. `_options` has a `TypedDict(total=False)` per options struct, used only by type checkers.

- [ ] **Step 1: Failing tests.** `test_abi.py` runs the program named by `BARE_ABI` and compares every `size`, `offset` and `value` line with `_raw`; it also asserts that more than 500 lines were compared. `test_lib.py`: `find()` prefers `BARE_LIBRARY`, then the package folder; a missing library raises `ImportError` whose text has every path tried and the CMake command that builds it; a copy of the library in `ü folder/` loads.
- [ ] **Step 2:** Run through ctest (`python_abi`, `python_lib`). Expected: fail on import.
- [ ] **Step 3: Implement** the writer and `_lib.py`. `CDLL`, not `PyDLL`: Python's lock must be free while `bare_frame` sleeps. `char *` results are `c_char_p`, except those with a length (`bare_doc_text`, `bare_doc_line`, `bare_doc_selected`), which are `POINTER(c_char)`.
- [ ] **Step 4:** Run again. Expected: pass on GCC's and MSVC's library.
- [ ] **Step 5: Commit** `Python: the raw module`.

### Task 4: Python elements

**Files:** Create `bindings/python/bare/{_call,elements,__init__}.py`, `bindings/python/tests/{test_call,test_elements}.py`, `tests/apps/{ids,broken,repl}.py`, `tests/scripts/*.test`.

**Interfaces:**
- Produces, `_call`: `options(cls, kwargs) -> Structure`; `site(depth: int) -> tuple[c_char_p, int]`; `callback(ctype, fn)`; `check() -> None`, which raises what a callback raised.
- Produces, public: `box(**o) -> State`; `row, column, stack(**o)` and `glass_layer(preset, **o)`, context managers that give a `Container` with `.state`; `glass_surface(preset, **o) -> State`; `text(s, **o) -> State`; `paragraph(**o)`; `span(s, **o)`; `visible(count, size) -> Iterator[int]`; `this() -> State`; `id(name, index=None) -> int`; `scroll_to`. Styles `Box(**o)`, `TextStyle(**o)`, `Look`, `Shadow`, `Glass`, `Anim`, `Edges`, `A11y`. Helpers `rgb, rgba, hex, percent, ease, spring`. `State` has the fields of `BareState`, copied, read-only.

- [ ] **Step 1: Failing unit tests** (`test_call.py`, no window):

```python
def test_unknown_option(self):
    with self.assertRaisesRegex(TypeError, "paddin.*did you mean 'padding'"): options(R.BareBox, {"paddin": 4})
def test_wrong_type_names_the_option(self):
    with self.assertRaisesRegex(TypeError, "width"): options(R.BareBox, {"width": "300"})
def test_nested(self): self.assertEqual(options(R.BareBox, {"hover": {"scale": 1.5}}).hover.scale, 1.5)
def test_site_is_one_pointer_per_file(self):
    a, b = here(), here()
    self.assertEqual(addressof_string(a[0]), addressof_string(b[0]))
```

- [ ] **Step 2: Failing app tests**, each an app driven by `bare test`:
  - `ids.py`: the same helper called twice, a loop of three buttons, and buttons on two lines each count their own clicks. After a row above them appears, a pressed counter keeps its place.
  - `broken.py`: a button raises inside `with bare.row()`, the app catches it outside; another uses `return` and one `break`. The next frame's tree is complete, and nothing about an unclosed container is logged.
  - `repl.py`: runs its UI with `exec(code, {})`; the button works.
- [ ] **Step 3:** Run `ctest -R python -j8`. Expected: the new ones fail.
- [ ] **Step 4: Implement.** Options accept structs, dicts for nested structs, sequences for `Edges`, `Vec2` and colours, and `None` for "not given". Strings become UTF-8 and are kept alive by the struct. `.style` takes a `Box`. The call site is the first frame outside the package, found with `sys._getframe`. `with` closes in `__exit__` and never swallows the exception. `visible` is a generator over `bare_visible_` and `bare_visible_more_`.
- [ ] **Step 5:** Run again. Expected: pass.
- [ ] **Step 6: Commit** `Python: boxes, containers and text`.

### Task 5: Python widgets, fields, documents and the editor

**Files:** Create `bindings/python/bare/{widgets,doc}.py`, `tests/{test_widgets,test_doc}.py`, `tests/apps/{form,editor}.py` and scripts.

**Interfaces:**
- Consumes: Task 4's `_call` and `State`.
- Produces: `button(label, **o) -> State`; `checkbox(label, value: bool, **o) -> bool`; `slider(value: float, lo, hi, **o) -> float`; `list_item(label, selected, **o) -> State`; `input(text: str, *, limit=4096, **o) -> InputState` (`State` plus `.text`); `Doc(text="")`, `Doc.load(path)`, with every `bare_doc_*` call as a method or property, `.watch(fn)`, `.close()` and `with` support; `editor(doc, **o) -> State`, where `highlight(line: str, state: int) -> (spans, state)`, `spans(doc, line)`, `indent(line, col) -> str` and `finder` are Python callables or objects; `edit, edit_bind, edit_select, focus, focused, editor_open`.

- [ ] **Step 1: Failing tests:**
  - `form.py`: type `héllo 🙂` into a field and see it in a label; click a checkbox; click the slider's middle and see 50; Enter gives `.submitted`.
  - Limit: with `limit=8`, typing stops at 7 bytes and never splits a character. A field given 5,000 bytes shows and returns all 5,000, and Backspace still works.
  - `editor.py`: a highlighter that raises: the exception comes out of `bare.editor(...)`, the app catches it, and the next frame works. A watcher sees one change per keystroke.
  - `test_doc.py` (no window): `Doc("a\nb").line(1) == "b"`; undo and redo; load and save in `ü folder/`; closing twice is fine; use after `close()` raises `ValueError`.
- [ ] **Step 2:** Run. Expected: fail.
- [ ] **Step 3: Implement.** `input` allocates `max(limit, len(text) + 1)` bytes per call. Highlight columns are bytes in C and characters in Python; convert both ways, with a fast path for ASCII lines. Callbacks are kept on the `Doc` until replaced. `_call.check()` follows each call that can run a callback.
- [ ] **Step 4:** Run. Expected: pass. **Commit** `Python: widgets, fields and the editor`.

### Task 6: Python windows, loops, input and media

**Files:** Create `bindings/python/bare/{window,media}.py`, `tests/{test_window,test_media}.py`, `tests/apps/{two_windows,media,interrupt}.py` and scripts.

**Interfaces:**
- Produces, `window`: `window(w, h, title, **o) -> bool`, `window_new(**o)`, `use`, `frame() -> bool`, `run(fn)`, `quit`, `quit_loop`, themes (`theme, set_theme, theme_dark, theme_light`), and every remaining window, mouse, key, clipboard, dialog, monitor, time and accessibility function of `bare.h` under its name without `bare_`.
- Produces, `media`: `Font` functions, `Image`, `Sound`, `Video` with `.close()`, `picture`, `text_pixels`, `image_decode` returning `bytes` (through `bare_free`), `window_frames(fn)`.
- Raw calls only, as the spec says: shaders, passes, draws, compute, scenes and `denoise`, reached through `bare.raw`.

- [ ] **Step 1: Failing test for coverage:** every function in `_raw.lib` is used by the package or is in a list `RAW_ONLY` in the test. Nothing can be forgotten silently.
- [ ] **Step 2: Failing app tests:** two windows with a button each; `run(fn)` where `fn` raises ends the loop and the exception reaches the caller; a dialog answered with `answer-dialog "ü file.txt"`; an image from `ü folder/a.png` has its size; `Image` garbage-collected after `quit()` does nothing; calling `box()` from a second thread raises `RuntimeError` naming the thread rule.
- [ ] **Step 3: Failing test for Ctrl+C** (`interrupt.py`): the app goes idle, a second thread calls `signal.raise_signal(SIGINT)`, and `KeyboardInterrupt` leaves `frame()` within 1 real second.
- [ ] **Step 4: Implement.** Ctrl+C: when `frame` is first called on the main thread and no wakeup descriptor is set, pass one end of a `socket.socketpair()` to `signal.set_wakeup_fd`; a daemon thread reads the other end and calls `bare_wake`. That costs nothing while idle. `quit` undoes it. The thread rule: `window` remembers its thread, and calls from others raise; `wake` is exempt.
- [ ] **Step 5:** Run. Expected: pass. **Commit** `Python: windows, input and media`.

### Task 7: Examples, parity, speed and docs

**Files:** Create `bindings/python/examples/{hello,widgets}.py`, `bindings/python/{README.md,pyproject.toml}`, `bindings/tests/widgets.test`, `bindings/tests/parity.cmake`, `bindings/python/tests/speed.py`. Modify `CLAUDE.md`, `docs/ROADMAP.md`, `README.md`, `.gitignore`.

- [ ] **Step 1: Failing parity test.** `parity.cmake` runs `bare tree` on the C `widgets` and on `widgets.py` and compares the output exactly, then runs `widgets.test` on both. The script clicks Night mode, picks Kitchen, moves the volume to 50, saves twice and expects "Saved 2 times."
- [ ] **Step 2: Port `widgets.c`** line for line, and write `hello.py`: the spec's first program with a blue box. Expected: parity passes.
- [ ] **Step 3: Measure speed.** `speed.py` prints the median of 60 frames of 1,000 `bare.box(width=3, height=3, color=...)` on a Release library, best of three runs. It isn't a ctest. Write the number in the README. Over 4 ms: report it to the owner and propose a batch call; don't build one.
- [ ] **Step 4: Docs.** The README has: build, run, the first program, what differs from C (`slider` and `checkbox` return values, `.text`), testing with `bare test`, and what is raw only. In `CLAUDE.md`: "C11, no C++" now says that `bindings/` is the exception, the layout gains `bindings/`, a rule says to run `python bindings/generate.py` after a change to `bare.h`, and Current status is updated. Tick nothing in the roadmap that isn't done.
- [ ] **Step 5: Everything.** The GCC and MSVC suites, run at the same time in separate build folders. Then the Arch VM and the macOS VM, both suites at once; write down what ran and what didn't.
- [ ] **Step 6: Commit** `Python bindings: examples, parity with C and docs`.

## After this plan

C++, then Rust, then Go, each with its own short plan. They reuse `Model`, `bare_abi`, `widgets.test` and `parity.cmake`. The last one adds `docs/BINDINGS.md`.
