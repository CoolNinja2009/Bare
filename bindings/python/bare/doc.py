"""Documents: text that Bare owns, with selections and undo, for editor()."""
from __future__ import annotations

import ctypes
import weakref
from ctypes import byref, c_int
from typing import Callable, NamedTuple

from . import _raw
from ._call import callback, check, check_thread, release, utf8
from ._raw import lib

__all__ = ["Doc", "TextPos", "DocChange"]


class TextPos(NamedTuple):
    line: int
    col: int        # characters from the start of the line


class DocChange(NamedTuple):
    """What a watcher gets. Its columns count bytes of UTF-8, which is what parsers such as tree-sitter want."""
    start: TextPos
    old_end: TextPos
    new_end: TextPos
    old_bytes: int
    new_bytes: int
    reset: bool     # the whole text was replaced


def decode(data: bytes) -> str:
    return data.decode("utf-8", "surrogateescape")


def byte_col(line: str, col: int) -> int:
    return col if line.isascii() else len(utf8(line[:max(col, 0)]))


def char_col(line: bytes, col: int) -> int:
    return col if line.isascii() else len(decode(line[:col]))


class Doc:
    """doc = bare.Doc("text") or bare.Doc.load("notes.txt"), then bare.editor(doc) in each frame."""

    def __init__(self, text: str = ""):
        self._ptr = lib.bare_doc_create()
        if not self._ptr:
            raise MemoryError("no room for a document")
        self._free = weakref.finalize(self, release, lib.bare_doc_free, self._ptr)
        self._callbacks = {}          # what editor() and watch() gave to C; it must live as long as C can call it
        if text:
            self._set(utf8(text))

    @classmethod
    def load(cls, path) -> Doc:
        """Opens a file, keeping its line endings, its byte order mark and bytes that aren't UTF-8. OSError if it can't."""
        with open(path, "rb") as f:   # not bare_doc_load: on Windows C's fopen doesn't know every letter
            data = f.read()
        doc = cls()
        doc._set(data)
        return doc

    def save(self, path) -> None:
        """Writes the file with its own line endings. OSError if it can't."""
        data = self._bytes()
        if self.crlf:
            data = data.replace(b"\n", b"\r\n")
        with open(path, "wb") as f:
            f.write(b"\xef\xbb\xbf" * self.bom + data)
        self.mark_saved()

    def close(self) -> None:
        """Frees it. Without this it goes with the last use of the object."""
        self._free()
        self._ptr = None
        self._callbacks.clear()

    def __enter__(self) -> Doc:
        return self

    def __exit__(self, *exception) -> None:
        self.close()

    @property
    def pointer(self):
        """The BareDoc * for calls of bare.raw."""
        if not self._ptr:
            raise ValueError("this document is closed")
        check_thread()
        return self._ptr

    def _set(self, data: bytes) -> None:
        lib.bare_doc_set_text(self.pointer, data, len(data))
        check()

    def _bytes(self) -> bytes:
        n = c_int()
        return ctypes.string_at(lib.bare_doc_text(self.pointer, byref(n)), n.value)

    def _line(self, line: int) -> bytes:
        n = c_int()
        return ctypes.string_at(lib.bare_doc_line(self.pointer, line, byref(n)), n.value)

    def _to_c(self, pos) -> _raw.BareTextPos:
        line, col = pos
        return _raw.BareTextPos(line, byte_col(decode(self._line(line)), col))

    def _from_c(self, pos: _raw.BareTextPos) -> TextPos:
        return TextPos(pos.line, char_col(self._line(pos.line), pos.col))

    # ---- reading

    @property
    def text(self) -> str:
        """All of it, with \\n between the lines. Setting it starts undo over."""
        return decode(self._bytes())

    @text.setter
    def text(self, value: str) -> None:
        self._set(utf8(value))

    @property
    def lines(self) -> int:
        """How many there are."""
        return lib.bare_doc_lines(self.pointer)

    def line(self, i: int) -> str:
        if not 0 <= i < self.lines:
            raise IndexError(f"there is no line {i}")
        return decode(self._line(i))

    @property
    def modified(self) -> bool:
        """It differs from what was loaded or saved last."""
        return lib.bare_doc_modified(self.pointer)

    @property
    def version(self) -> int:
        """Goes up with every change."""
        return lib.bare_doc_version(self.pointer)

    @property
    def crlf(self) -> bool:
        """It is saved with \\r\\n."""
        return lib.bare_doc_crlf(self.pointer)

    @crlf.setter
    def crlf(self, on: bool) -> None:
        lib.bare_doc_set_crlf(self.pointer, on)

    @property
    def bom(self) -> bool:
        """It is saved with a byte order mark."""
        return lib.bare_doc_bom(self.pointer)

    @bom.setter
    def bom(self, on: bool) -> None:
        lib.bare_doc_set_bom(self.pointer, on)

    def mark_saved(self) -> None:
        """For an app that writes the file itself: `modified` is False until the next change."""
        lib.bare_doc_mark_saved(self.pointer)

    def find(self, query: str, flags: int = 0, start=(0, 0)) -> tuple[TextPos, TextPos] | None:
        """The next match at or after `start`: where it starts and ends. Flags: bare.FIND_CASE, bare.FIND_WORD."""
        a, b = _raw.BareTextPos(), _raw.BareTextPos()
        if not lib.bare_doc_find(self.pointer, utf8(query), flags, self._to_c(start), byref(a), byref(b)):
            return None
        return self._from_c(a), self._from_c(b)

    # ---- editing: each call is one undo step, over every selection

    def insert(self, text: str) -> None:
        lib.bare_doc_insert(self.pointer, utf8(text))
        check()

    def wrap(self, before: str, after: str) -> None:
        lib.bare_doc_wrap(self.pointer, utf8(before), utf8(after))
        check()

    def toggle_prefix(self, prefix: str) -> None:
        """On the selected lines, such as "# " or "// "."""
        lib.bare_doc_toggle_prefix(self.pointer, utf8(prefix))
        check()

    def undo(self) -> bool:
        did = lib.bare_doc_undo(self.pointer)
        check()
        return did

    def redo(self) -> bool:
        did = lib.bare_doc_redo(self.pointer)
        check()
        return did

    def select(self, anchor, caret) -> None:
        """One selection, from (line, col) to (line, col)."""
        lib.bare_doc_select(self.pointer, self._to_c(anchor), self._to_c(caret))

    @property
    def caret(self) -> TextPos:
        return self._from_c(lib.bare_doc_caret(self.pointer))

    @property
    def selections(self) -> int:
        """How many carets there are."""
        return lib.bare_doc_selections(self.pointer)

    @property
    def selected(self) -> str:
        n = c_int()
        return decode(ctypes.string_at(lib.bare_doc_selected(self.pointer, byref(n)), n.value))

    def watch(self, function: Callable[[DocChange], None] | None) -> None:
        """Calls it after every change, with a DocChange. One for a document; None ends it."""
        def changed(user, change):
            c = change.contents
            function(DocChange(*(TextPos(p.line, p.col) for p in (c.start, c.old_end, c.new_end)), c.old_bytes, c.new_bytes, c.reset))
        # a null pointer of the same type for "nobody"
        made = callback(_raw.BareDocWatcher, changed, None) if function else _raw.BareDocWatcher()
        lib.bare_doc_watch(self.pointer, made, None)
        self._callbacks["watch"] = made
