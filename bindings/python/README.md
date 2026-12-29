# Bare for Python

```python
import bare

count = 0
bare.window(480, 300, "Counter")
while bare.frame():
    with bare.column(padding=24, gap=12):
        bare.text(f"Clicked {count} times", size=20)
        if bare.button("Click me").clicked:
            count += 1
bare.quit()
```

Python 3.10 or newer, and nothing else from pip. It is not on PyPI yet.

## Build and run

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBARE_BUILD_SHARED=ON
cmake --build build --target bare_shared
$env:PYTHONPATH = "bindings\python"
python bindings\python\examples\widgets.py
```

`import bare` looks for the library in the variable `BARE_LIBRARY`, then beside the package, then in `build/` and
`build-msvc/` of this repository. For a wheel, copy the library into `bindings/python/bare/` and run `pip wheel bindings/python`.

## What differs from C

The [guide](../../docs/GUIDE.md) holds for Python too. Take the `bare_` off a function and the `BARE_` off a constant, and write
options as keywords: `bare_box(.width = BARE_GROW)` is `bare.box(width=bare.GROW)`. The rest:

| C | Python |
| --- | --- |
| `bare_row(...) { }` | `with bare.row(...):`, and `.state` is the box's state: `with bare.row() as r: r.state.hovered` |
| `bare_window_with(...)` | `bare.window(width, height, title, frameless=True)` |
| `BARE_ZERO` | `bare.ZERO`. As in C, a plain `0` is the default, which isn't always nothing; `None` is the same as leaving the option out |
| `bare_checkbox("Wrap", &wrap)` | `wrap = bare.checkbox("Wrap", wrap)` |
| `bare_slider(&v, 0, 100)` | `v = bare.slider(v, 0, 100)` |
| `int n; bare_slider(&n, 0, 10)` | `n = bare.slider(n, 0, 10, whole=True)`. Without `whole` it gives a `float`, also when `n` was an `int` |
| `bare_button("x", .label = "Close")` | `bare.button("x", label="Close")`. All elements but text take `label=` |
| `if (bare_every(1)) n++;` | `if bare.every(1): n += 1` |
| `bare_input(buf, sizeof buf)` | `s = bare.input(text)`; `text = s.text`. `limit=` is in bytes of UTF-8 and is 4096 unless you say more |
| `.a11y.role = BARE_ROLE_TAB` | `a11y={"role": bare.ROLE_TAB}` or `a11y=bare.A11y(role=bare.ROLE_TAB)` |
| `bare_textf("%d", n)`, `bare_fmt("%d", n)` | an f-string: `bare.text(f"{n}")` |
| `BareDoc *` | `bare.Doc("text")`, `bare.Doc.load(path)`, `.text`, `.insert()`, `.undo()`, ... |
| `bare_image_load`, `bare_sound_load`, `bare_video_load` | `bare.Image.load`, `bare.Sound.load`, `bare.Video(path)`. Freed with `.close()` or with the object: keep it while you show it |
| `0` for a file that can't be read | an exception: `OSError`, or `ValueError` when it isn't a picture, font or sound |

Columns in a `Doc` count characters. Only what a watcher gets counts bytes, which is what parsers want.

An editor takes Python functions, with spans in characters:

```python
def highlight(line, state):                 # state: what the line above returned, 0 at the top
    at = line.find("#")
    return ([(at, len(line), bare.rgb(120, 140, 120))] if at >= 0 else []), 0

bare.editor(doc, highlight=highlight, line_numbers=True, width=bare.GROW, height=bare.GROW)
```

Give it the same function in each frame, not a new `lambda`. An exception in it comes out of `bare.editor()`. A `finder=` object has
`prepare(query, flags)` (returns why the query is wrong, or `None`), `match(line, start)` (returns `(start, end)` or `None`), and maybe
`replace(line, start, end, text)`.

**Threads.** The thread that opened the window makes all calls; another gets a `RuntimeError`. `bare.wake()` is the one call for other
threads. They run while `bare.frame()` waits.

**Not wrapped:** shaders, canvases, passes, compute, buffers, ray tracing scenes and the denoiser. Call C for them: `bare.lib.bare_canvas_`,
with the structs of `bare.raw`. `bare_fmt` and `bare_textf` have no Python call either: f-strings do that.

## Test an app without a window

```powershell
.\build\bin\bare.exe tree C:\full\path\to\python.exe -- app.py
.\build\bin\bare.exe test C:\full\path\to\python.exe my.test -- app.py
```

See [TESTING.md](../../docs/TESTING.md). This needs a build with `BARE_TESTABLE`, which is on by default.

## Speed

1,000 boxes take about 3.5 ms of Python in each frame (Release library, Python 3.12, `tests/speed.py`). An idle app takes none.
For long lists use `bare.visible`.

## Work on it

`bare/_raw.py` and `bare/_options.py` are generated: run `python bindings/generate.py` (needs `pip install pycparser`) after a change
to `include/bare.h`. The tests are part of ctest with `-DBARE_BUILD_SHARED=ON`.
