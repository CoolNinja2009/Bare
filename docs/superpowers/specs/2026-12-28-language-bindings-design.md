# Bare in C++, Rust, Python and Go: design

Status: waiting for approval. Items marked **(call)** were chosen by the author of this document, not by the owner.

## What and why

The owner wants Bare usable from the major languages, starting with C++, Rust, Python and Go. Who will write these apps
has not been said. This design therefore builds everything from this repo and leaves publishing out **(call)**; nothing
in it blocks publishing later.

Success: the first program in `CLAUDE.md` is as short in each language as in C, and the same example app behaves the
same in all of them.

## Goals

1. One compiled Bare that every language calls.
2. A friendly layer per language that feels native there and keeps Bare's rules: 0 or unset means default, no handles in
   the common case, automatic IDs from the call site.
3. A change to `bare.h` reaches all languages by running one script. A layer that is out of date fails a test.
4. Apps in every language can be tested with `bare test`.

## Not in this version

- pip, crates.io, Go module or vcpkg / Conan publishing, and prebuilt binaries.
- Friendly layers for the user's own GPU shaders: `bare_shader`, `bare_pass`, `bare_draw`, `bare_compute`, scenes and
  `bare_denoise`. The raw calls exist. The shader build step (`bare_add_shaders`) writes a C header, which only C++ can use.
- `bare_rt`.
- Other languages.

What would make this a failure: a second API that drifts from `bare.h`, or a C API made worse to suit the bindings.

## Approaches

| | Trade-off |
|---|---|
| **A. A shared library, generated raw bindings, handwritten friendly layers. Picked by the owner.** | Five surfaces to test. Direct calls, one API |
| B. An interpreter that the layers send commands to | Fewer border crossings, but a second API to design, version and debug. Results and callbacks need a way back |
| C. Every binding by hand | First language soonest. Each change to `bare.h` is then four manual fixes. Same speed as A when it runs |

## Facts about Bare that shape this

- The macros end in ordinary functions: `bare_box_(const BareBox *, const char *file, int line)`. Those are what the
  bindings call. `bare_textf_` is variadic and is not bound: each language formats its own strings.
- **Automatic IDs hash the address of `file`, not its text** (`src/core/tree.c`, `make_id`), and elements keep the
  pointer for messages. A layer must pass the same pointer for the same file on every frame and never free it.
- Bare is only built as static libraries today (`bare_core`, `bare`), so Python has nothing to load.
- `bare_text_pixels` and `bare_image_decode` return memory for the caller's `free()`. Across a DLL that can be another C
  runtime's heap, which corrupts memory.
- Some callbacks run inside a Bare call, on the thread that called it. Before binding each callback type, check its thread.
- The window belongs to one thread. macOS requires the main one. `bare_wake` can be called from any thread.
- `bare_frame` sleeps while the app is idle.
- `bare test APP script -- args` passes arguments, so a Python app is tested as `bare test C:/full/path/python script --
  app.py`. The full path is needed: the tool doesn't search `PATH`. It also gives the app an empty home folder, so
  packages installed per user may be missing. Neither this nor `BARE_TEST` in a shared library was tried. **Try both first.**
- `bare_quit` doesn't free documents (`BareDoc`), and there is no call that frees one font.
- The value macros (`BARE_RGB`, `BARE_SHADOW_SOFT`, `BARE_SPRING_SNAPPY`, ...) are C compound literals. MSVC rejects them in C++.

## The shared base

**Library.** New option `BARE_BUILD_SHARED`, OFF by default, makes the target and file `bare_shared` (`bare_shared.dll`,
`libbare_shared.so`, `libbare_shared.dylib`). It can't be called `bare`: with MSVC its import library would overwrite the
static `bare.lib`. SDL3 is linked in. Only the functions of `bare.h` are exported, through a generated export list, so
`bare.h` gets no `BARE_API` markers. C apps keep linking the static library, unchanged.

**One new C function:** `void bare_free(void *p)`, which frees what `bare_text_pixels` and `bare_image_decode` return.

**Generator.** `bindings/generate.py` reads `bare.h` and writes, for Python, Rust and Go: structs, enums, constants and
function declarations; plus the export list and an ABI test. C++ includes `bare.h` for the structs and functions, and
gets only the constants generated (`bare::rgb`, `bare::shadow_soft`), so `bare.h` stays as it is **(call)**. The output is committed, so
users never run the generator. It may use `pycparser` and a C preprocessor (developer-only). Macros that hold values
(`BARE_GROW`, `BARE_SPRING_SNAPPY`, `BARE_SHADOW_SOFT`) are not visible to a parser, so they come from a small table in
the generator, checked by the ABI test. A macro that is in neither the table nor an ignore list is an error.

**ABI test.** The size of every struct, the offset of every field and the value of every constant, as the C compiler
sees them, compared with each language's.

## The layers

Names follow each language's habits, without the `bare_` prefix. Field names are those of `bare.h`, in the language's
case. Where a name is taken **(call)**:

- **Rust:** `box` and `use` are reserved, so `bare_box` is `box_` and `bare_use` is `use_window`.
- **Go:** a function and a type can't share a name. Functions that draw keep it (`Box`, `Text`, `Input`), and their options
  end in `Opts` (`BoxOpts`, `TextOpts`). Things you keep are types (`Sound`, `Image`, `Doc`) made by `New...` or `Load...`.

**First version covers:** windows (several too) and both loop styles, all containers, boxes, text, paragraphs and spans,
`visible` lists, every widget, `input`, images and pictures, fonts, styles, themes, animation, glass, keys, mouse,
clipboard, file dialogs and drops, sounds, video, documents and the editor with its callbacks, accessibility options.

**Rules for all four:**

- Containers close themselves, also when the app's code throws, panics or returns early.
- Text is passed as the language's string. A NUL inside a string is cut there, never undefined behaviour.
- `input` edits the language's own string. The layer copies it to a buffer and back. Typing stops at 4096 bytes unless the
  call gives another limit **(call)**. Text that is already longer is never cut: the buffer grows to hold it.
- Exceptions and panics never cross C. The layer catches them in the callback and raises them again after the Bare call
  returns.
- Borrowed results (`bare_clipboard`, `bare_doc_text`) are copied into the language's own values.
- Images and sounds: `bare_quit` frees what is left, so a type that frees itself must do nothing after it. Documents are
  freed on their own, before or after `bare_quit`. Fonts live until `bare_quit`.

### Python 3.10 and later **(call)**, `ctypes`, no compiler needed

```python
import bare
bare.window(1920, 1080, "My App")
volume = 40.0
while bare.frame():
    with bare.row(gap=8, padding=16):
        if bare.button("Save").clicked:
            save()
        volume = bare.slider(volume, 0, 100)
bare.quit()
```

Options are keyword arguments; an unknown one raises `TypeError` with the nearest name. Python values can't be changed in
place, so `slider` and `checkbox` return the new value, and `input` returns a state with `.text`. The call site comes from
the caller's frame, with one kept C string per file name. The package has type hints. It finds the library beside itself,
then through `BARE_LIBRARY`.

### C++20, one header `bare.hpp`

```cpp
#include "bare.hpp"
int main() {
    bare::window(1920, 1080, "My App");
    float volume = 40;
    while (bare::frame()) {
        bare::row({.gap = 8, .padding = 16}, [&] {
            if (bare::button("Save").clicked) save();
            bare::slider(volume, 0, 100);
        });
    }
    bare::quit();
}
```

Call sites come from `std::source_location`. C++ requires `.fields` in the order `bare.h` declares them; C does not. That
is a compile error, not a silent bug, and it is the price of keeping the C look. Works with the static or shared library.
Tested with GCC and MSVC. `input` takes a `std::string &`.

### Rust, crates `bare-sys` (generated) and `bare`

```rust
use bare::*;
fn main() {
    window(1920, 1080, "My App");
    let mut volume = 40.0;
    while frame() {
        row(Style { gap: 8.0, padding: 16.0, ..default() }, || {
            if button("Save", default()).clicked { save(); }
            slider(&mut volume, 0.0, 100.0, default());
        });
    }
    quit();
}
```

The struct is `Style`, because `Box` is Rust's own. Call sites come from `#[track_caller]`. The friendly crate has no
`unsafe` in its public API, and window calls from a second thread panic with a clear message. `build.rs` builds Bare with
CMake and links it statically, so an app stays one file; `BARE_LIB_DIR` uses a library that is already built.

### Go, `cgo`

```go
package main

import bare "github.com/CoolNinja2009/Bare/bindings/go"

func main() {
    bare.Window(1920, 1080, "My App")
    volume := float32(40)
    for bare.Frame() {
        bare.Row(bare.BoxOpts{Gap: 8, Padding: 16}, func() {
            if bare.Button("Save").Clicked { save() }
            bare.Slider(&volume, 0, 100)
        })
    }
    bare.Quit()
}
```

`cgo` needs a C compiler on the developer's PC (on Windows, MinGW), not on the user's **(call)**. The way without one
can't pass Bare's float arguments and returned structs reliably on every system. Options after the required arguments
may be left out. The package locks the main goroutine to its thread in `init`. Call sites come from `runtime.Caller`,
cached. Pointers inside options follow cgo's pointer rules.

`go build` can't run CMake, so a CMake target, `bare_go`, builds the static library with GCC or clang and puts it and its
link flags in `bindings/go/lib/<system>_<arch>/` (not committed). Apps then stay one file **(call)**. Until the module is
published, an app's `go.mod` has a `replace` line with the path of this repo.

## Where it lives

```
bindings/generate.py, export lists     bindings/python/   bindings/cpp/   bindings/rust/   bindings/go/
```

Each language folder has its layer, its examples (`hello`, `widgets`) and a short README. `CLAUDE.md` says "C11, no C++.
Shaders are the only non-C code." Approval of this design changes that to: everything outside `bindings/` stays C11.

## Tests

- The ABI test, per language.
- **The same app everywhere.** `examples/widgets.c` is ported to all four. One existing-style `bare test` script must pass
  on each, and `bare tree` must print the same tree as the C version.
- Per layer: call sites give stable, separate IDs in loops and helpers; an exception inside a container leaves the next
  frame intact; text with accents and emoji; `input` at its limit; a callback that throws.
- They run in `ctest` when the language's tools are found, else they show as skipped. Regenerating must change no file.
- **Python's speed:** a frame of 1,000 boxes, measured. Over 4 ms **(call)**, report it and propose a batch call as a
  separate piece of work.

Windows is the first target. Linux and macOS are run on the owner's virtual machines before their support is claimed.

## Order

1. Shared library, generator, ABI test. 2. Python. 3. C++. 4. Rust. 5. Go. 6. `docs/BINDINGS.md`, then `CLAUDE.md` and
the roadmap. Each step is finished and tested before the next, so stopping after any of them leaves something usable.

## Left to the builder

File layout inside each folder, how the generator is built, internal names, how callbacks are kept alive, and anything
else not named above, as long as the examples in this document compile as written.
