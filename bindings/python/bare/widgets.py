"""Buttons, checkboxes, sliders, fields and the editor."""
from __future__ import annotations

import ctypes
from ctypes import byref
from typing import TYPE_CHECKING, Literal, overload

from . import _raw
from ._call import callback, check, check_thread, color, options, site, utf8
from ._raw import BareState as State, lib
from .doc import Doc, byte_col, char_col, decode

if TYPE_CHECKING:
    from typing_extensions import Unpack

    from ._options import BoxOptions, EditorOptions, InputOptions, LabelledBoxOptions

__all__ = ["button", "checkbox", "slider", "list_item", "input", "editor", "editor_open", "editor_focused", "edit", "edit_select",
           "edit_bind", "focus", "focused"]


# label= is the option of all elements: the name for tests and screen readers. Without a text before it, it is the text.
_missing = object()


def _text(call, text, o) -> bytes:
    if text is _missing:
        if "label" not in o:
            raise TypeError(f"{call}() needs its text first: bare.{call}(\"Save\", ...)")
        text = o.pop("label")
    return utf8(text)


def _value(call, name, value):
    if value is _missing:
        raise TypeError(f"{call}() needs {name}= or a second argument")
    return value


@overload
def button(text: str, /, **o: Unpack[LabelledBoxOptions]) -> State: ...
@overload
def button(*, label: str, **o: Unpack[BoxOptions]) -> State: ...
def button(text=_missing, /, **o):
    """if bare.button("Save").clicked: ...

    label= is its name when the text doesn't say it: bare.button("x", label="Close")"""
    file, line = site(1)
    text = _text("button", text, o)
    return lib.bare_button_(text, byref(options(_raw.BareBox, o)), file, line)


@overload
def checkbox(text: str, /, value: bool, **o: Unpack[LabelledBoxOptions]) -> bool: ...
@overload
def checkbox(*, label: str, value: bool, **o: Unpack[BoxOptions]) -> bool: ...
def checkbox(text=_missing, /, value=_missing, **o):
    """wrap = bare.checkbox("Wrap lines", wrap)"""
    file, line = site(1)
    text = _text("checkbox", text, o)
    v = ctypes.c_bool(_value("checkbox", "value", value))
    lib.bare_checkbox_(text, byref(v), byref(options(_raw.BareBox, o)), file, line)
    return v.value


@overload
def slider(value: int, lo: float, hi: float, *, whole: Literal[True], **o: Unpack[LabelledBoxOptions]) -> int: ...
@overload
def slider(value: float, lo: float, hi: float, *, whole: Literal[False] = False, **o: Unpack[LabelledBoxOptions]) -> float: ...
@overload
def slider(value: int, lo: float, hi: float, *, whole: bool, **o: Unpack[LabelledBoxOptions]) -> int | float: ...
def slider(value, lo, hi, *, whole=False, **o):
    """volume = bare.slider(volume, 0, 100, label="Volume")

    whole=True: `value` is an int, and it moves in whole numbers. The type of `value` alone doesn't say so: a slider from 0 to 1 may
    well start at 0."""
    file, line = site(1)
    v = ctypes.c_int(value) if whole else ctypes.c_float(value)
    call = lib.bare_slider_int_ if whole else lib.bare_slider_
    moved = call(byref(v), lo, hi, byref(options(_raw.BareBox, o)), file, line)
    return v.value if moved else value       # C's float has fewer digits: 0.1 would come back as 0.10000000149


@overload
def list_item(text: str, /, selected: bool, **o: Unpack[LabelledBoxOptions]) -> State: ...
@overload
def list_item(*, label: str, selected: bool, **o: Unpack[BoxOptions]) -> State: ...
def list_item(text=_missing, /, selected=_missing, **o):
    """if bare.list_item(name, i == picked, id=bare.id("item", i)).clicked: picked = i"""
    file, line = site(1)
    text = _text("list_item", text, o)
    return lib.bare_list_item_(text, _value("list_item", "selected", selected), byref(options(_raw.BareBox, o)), file, line)


class InputState(State):
    """A State, and the field's `text`."""
    text: str


def input(text: str, *, limit: int = 4096, **o: Unpack[InputOptions]) -> InputState:
    """name = bare.input(name, placeholder="Your name").text

    Typing stops when the text has `limit` - 1 bytes of UTF-8. Text that is already longer stays whole."""
    file, line = site(1)
    data = utf8(text)
    buffer = ctypes.create_string_buffer(data, max(limit, len(data) + 1))
    state = InputState.from_buffer(lib.bare_input_(buffer, len(buffer), byref(options(_raw.BareInput, o)), file, line))
    now = buffer.value
    state.text = text if now == data else decode(now)
    return state


# ---- the editor ------------------------------------------------------------------


def _write_highlights(spans, line: str, out, cap: int) -> int:
    n = 0
    for span in spans:
        if n == cap:
            break
        if isinstance(span, dict):
            made = options(_raw.BareHighlight, span)
        elif isinstance(span, _raw.BareHighlight):
            made = span
        else:
            start, end, *rest = span
            made = _raw.BareHighlight(start, end, *(color(c) for c in rest))
        out[n] = made
        out[n].start, out[n].end = byte_col(line, made.start), byte_col(line, made.end)
        n += 1
    return n


def _highlighter(function, doc):
    def call(user, line, length, state, out, cap):
        string = decode(ctypes.string_at(line, length))
        spans, state[0] = function(string, state[0])
        return _write_highlights(spans, string, out, cap)
    return callback(_raw.BareHighlighter, call)


def _line_highlighter(function, doc):
    import weakref
    doc = weakref.proxy(doc)                 # the document keeps this; the other way round it would never be freed

    def call(user, pointer, line, out, cap):
        return _write_highlights(function(doc, line), doc.line(line), out, cap)
    return callback(_raw.BareLineHighlighter, call)


def _indenter(function, doc):
    def call(user, line, length, col, out, cap):
        data = ctypes.string_at(line, length)
        made = utf8(function(decode(data), char_col(data, col)))
        if len(made) > cap:                  # only whole characters
            made = made[:cap].decode("utf-8", "ignore").encode()
        ctypes.memmove(out, made, len(made))
        return len(made)
    return callback(_raw.BareIndenter, call)


def _finder(it, doc):
    """`it` has prepare(query, flags) -> None or why the query is wrong, match(line, start) -> (start, end) or None, and maybe
    replace(line, start, end, text) -> str or None, and failed() -> str or None."""
    kept = {}                                # texts that C reads after the call

    def address(name, text):
        if text is None:
            return 0
        kept[name] = ctypes.create_string_buffer(utf8(text))
        return ctypes.addressof(kept[name])

    def prepare(user, query, flags):
        return address("prepare", it.prepare(decode(query), flags))

    def match(user, line, length, start, a, b):
        data = ctypes.string_at(line, length)
        string = decode(data)
        found = it.match(string, char_col(data, start))
        if not found:
            return False
        a[0], b[0] = byte_col(string, found[0]), byte_col(string, found[1])
        return True

    def replace(user, line, length, start, end, text, out, cap):
        data = ctypes.string_at(line, length)
        made = it.replace(decode(data), char_col(data, start), char_col(data, end), decode(text))
        if made is None:
            return -1
        made = utf8(made)
        if len(made) <= cap:                 # else Bare asks again, with that much room
            ctypes.memmove(out, made, len(made))
        return len(made)

    f = _raw.BareFinder(prepare=callback(_raw.BareFinder_prepare, prepare), match=callback(_raw.BareFinder_match, match, False))
    if hasattr(it, "replace"):
        f.replace = callback(_raw.BareFinder_replace, replace, -1)
    if hasattr(it, "failed"):
        f.failed = callback(_raw.BareFinder_failed, lambda user: address("failed", it.failed()))
    return f


_makers = {"highlight": _highlighter, "spans": _line_highlighter, "indent": _indenter, "finder": _finder}


def editor(doc: Doc, **o: Unpack[EditorOptions]) -> State:
    """bare.editor(doc, line_numbers=True, wrap=True)

    In Python: highlight(line, state) -> (spans, state), spans(doc, line) -> spans, indent(line, col) -> str; a span is
    (start, end, colour) or a dict of the fields of Highlight, in characters. finder: see the README. marks: (line, count,
    colour) tuples."""
    file, line = site(1)
    if not isinstance(doc, Doc):
        raise TypeError(f"editor() takes a bare.Doc, not {type(doc).__name__}")
    pointer = doc.pointer
    for name, make in _makers.items():
        given = o.get(name)
        if given is None:
            continue
        kept = doc._callbacks.get(name)
        # The same function as in the last frame keeps its C side. The finder has to: Bare searches again when it is another.
        if kept is None or kept[0] != given:
            kept = doc._callbacks[name] = (given, make(given, doc))
        o[name] = kept[1]
    marks = o.pop("marks", None)
    made = options(_raw.BareEditor, o)
    if marks:
        array = (_raw.BareLineMark * len(marks))(*(m if isinstance(m, _raw.BareLineMark) else (m[0], m[1], color(m[2])) for m in marks))
        made.marks, made.mark_count = array, len(marks)
    state = lib.bare_editor_(pointer, byref(made), file, line)
    check()
    return state


def editor_open(doc: Doc, bar: int) -> None:
    """Opens a bar of the document's editor: bare.EDITOR_BAR_FIND, EDITOR_BAR_REPLACE, EDITOR_BAR_GOTO or EDITOR_BAR_NONE."""
    lib.bare_editor_open(doc.pointer, bar)


def editor_focused(doc: Doc) -> bool:
    return lib.bare_editor_focused(doc.pointer)


# ---- focus and editing commands --------------------------------------------------


def edit(field: int, action: int) -> None:
    """Runs a command in the field with this id (0: the focused one), such as bare.EDIT_UNDO."""
    check_thread()
    lib.bare_edit(field, action)


def edit_select(field: int, start: int, end: int) -> None:
    """Selects from byte `start` to byte `end` of a field's text in UTF-8."""
    check_thread()
    lib.bare_edit_select(field, start, end)


def edit_bind(key: int, mods: int, action: int) -> None:
    """Gives a key to a command in every field; bare.EDIT_NONE takes it away."""
    check_thread()
    lib.bare_edit_bind(key, mods, action)


def focus(id: int) -> None:
    """Gives an element the keyboard; 0 takes it from all."""
    check_thread()
    lib.bare_focus(id)


def focused() -> int:
    """The id of the element with the keyboard, or 0."""
    check_thread()
    return lib.bare_focused()
