"""Boxes, containers, text, and the values that style them."""
from __future__ import annotations

from ctypes import byref
from typing import TYPE_CHECKING, Iterator

from . import _raw
from ._call import check_thread, color, options, site, utf8
from ._raw import BareState as State, lib

if TYPE_CHECKING:
    from typing_extensions import Unpack

    from ._options import (A11yOptions, AnimOptions, BoxOptions, EdgesOptions, GlassOptions, LabelledBoxOptions, LookOptions,
                           ShadowOptions, TextStyleOptions)

__all__ = ["State", "rgb", "rgba", "hex", "percent", "ease", "spring", "id", "Box", "TextStyle", "Look", "Shadow", "Glass", "Anim",
           "Edges", "A11y", "box", "row", "column", "stack", "glass_stack", "glass_surface", "glass_layer", "this", "text",
           "paragraph", "span", "visible", "scroll_to"]

# ---- values ----------------------------------------------------------------------


def rgb(r: int, g: int, b: int) -> _raw.BareColor:
    return color((r, g, b))


def rgba(r: int, g: int, b: int, a: int) -> _raw.BareColor:
    return color((r, g, b, a))


def hex(value: int) -> _raw.BareColor:
    """hex(0x2878ff), as #2878ff in CSS"""
    return color((value >> 16 & 255, value >> 8 & 255, value & 255))


def percent(p: float) -> float:
    """For width and height: a share of the parent's room."""
    return -2.0 - p / 100.0


def ease(seconds: float, curve=(0.0, 0.0, 0.0, 0.0)) -> _raw.BareAnim:
    """For animate: `curve` is bare.EASE_OUT and so on, or the four numbers of CSS's cubic-bezier. Default: CSS's ease."""
    return Anim(kind=_raw.ANIM_EASE, duration=seconds, bezier=curve)


def spring(response: float = 0.35, damping: float = 1.0) -> _raw.BareAnim:
    """For animate: about the seconds to settle; a damping below 1 bounces."""
    return Anim(kind=_raw.ANIM_SPRING, response=response, damping=damping)


def id(name: str, index: int | None = None) -> int:
    """A name for an element whose place can change: id=bare.id("row", i)"""
    return lib.bare_id(utf8(name)) if index is None else lib.bare_id_index(utf8(name), index)


def Box(**o: Unpack[BoxOptions]) -> _raw.BareBox:
    """A style for style=: any of the options of a box."""
    return options(_raw.BareBox, o)


def TextStyle(**o: Unpack[TextStyleOptions]) -> _raw.BareTextStyle:
    """A style for the style= of text."""
    return options(_raw.BareTextStyle, o)


def Look(**o: Unpack[LookOptions]) -> _raw.BareLook:
    """For hover=, press= and focus=."""
    return options(_raw.BareLook, o)


def Shadow(**o: Unpack[ShadowOptions]) -> _raw.BareShadow:
    return options(_raw.BareShadow, o)


def Glass(**o: Unpack[GlassOptions]) -> _raw.BareGlass:
    return options(_raw.BareGlass, o)


def Anim(**o: Unpack[AnimOptions]) -> _raw.BareAnim:
    return options(_raw.BareAnim, o)


def Edges(**o: Unpack[EdgesOptions]) -> _raw.BareEdges:
    """For pad=: top, right, bottom, left."""
    return options(_raw.BareEdges, o)


def A11y(**o: Unpack[A11yOptions]) -> _raw.BareA11y:
    """For a11y=: what a screen reader sees."""
    return options(_raw.BareA11y, o)


# ---- boxes and containers --------------------------------------------------------


def box(**o: Unpack[LabelledBoxOptions]) -> State:
    """A box without children."""
    file, line = site(1)
    return lib.bare_box_(byref(options(_raw.BareBox, o)), file, line)


class Container:
    """What row(), column() and the others give to `with`. `state` is the container's own: hovered, clicked, rect, scroll."""
    __slots__ = ("_open", "_options", "_site", "state")

    def __init__(self, open, options, site):
        self._open, self._options, self._site = open, options, site

    def __enter__(self) -> Container:
        self._open(byref(self._options), *self._site)
        self.state = lib.bare_this()
        return self

    def __exit__(self, *exception) -> None:
        lib.bare_close_()


def _container(direction, o, place):
    options_ = options(_raw.BareBox, o)
    options_.dir = direction
    return Container(lib.bare_open_, options_, place)


def row(**o: Unpack[LabelledBoxOptions]) -> Container:
    """with bare.row(gap=8): children from left to right"""
    return _container(_raw.ROW, o, site(1))


def column(**o: Unpack[LabelledBoxOptions]) -> Container:
    """with bare.column(gap=8): children from top to bottom"""
    return _container(_raw.COLUMN, o, site(1))


def stack(**o: Unpack[LabelledBoxOptions]) -> Container:
    """with bare.stack(): children on top of each other"""
    return _container(_raw.STACK, o, site(1))


def glass_stack(**o: Unpack[LabelledBoxOptions]) -> Container:
    """A stack for glass: first what is behind it, then the glass."""
    return _container(_raw.STACK, o, site(1))


def glass_surface(preset: int, **o: Unpack[LabelledBoxOptions]) -> State:
    """A box of glass: bare.GLASS_CLEAR, GLASS_FROST, GLASS_LENS, GLASS_DOCK or GLASS_DROP."""
    file, line = site(1)
    return lib.bare_glass_surface_(preset, byref(options(_raw.BareBox, o)), file, line)


def glass_layer(preset: int, **o: Unpack[LabelledBoxOptions]) -> Container:
    """with bare.glass_layer(bare.GLASS_DOCK): glass with children"""
    return Container(lambda *args: lib.bare_glass_layer_(preset, *args), options(_raw.BareBox, o), site(1))


def this() -> State:
    """The state of the innermost open container."""
    check_thread()
    return lib.bare_this()


# ---- text ------------------------------------------------------------------------


def text(string: str, **o: Unpack[TextStyleOptions]) -> State:
    file, line = site(1)
    return lib.bare_text_(utf8(string), byref(options(_raw.BareTextStyle, o)), file, line)


class Paragraph:
    __slots__ = ("_options", "_site")

    def __init__(self, options, site):
        self._options, self._site = options, site

    def __enter__(self) -> None:
        lib.bare_paragraph_(byref(self._options), *self._site)

    def __exit__(self, *exception) -> None:
        lib.bare_paragraph_end_()


def paragraph(**o: Unpack[TextStyleOptions]) -> Paragraph:
    """with bare.paragraph(size=18): only span() inside; they flow and wrap as one text"""
    return Paragraph(options(_raw.BareTextStyle, o), site(1))


def span(string: str, **o: Unpack[TextStyleOptions]) -> None:
    check_thread()
    lib.bare_span_(utf8(string), byref(options(_raw.BareTextStyle, o)))


# ---- scrolling -------------------------------------------------------------------


def visible(count: int, size: float) -> Iterator[int]:
    """for i in bare.visible(10000, 32): only the items on screen of a long list, each `size` pixels long. In a box that
    scrolls; one element per item, and no `break`."""
    return _visible(count, size, *site(1))


def _visible(count, size, file, line):
    i = lib.bare_visible_(count, size, file, line)
    while lib.bare_visible_more_(i):
        yield i
        i += 1


def scroll_to(id: int, x: float = -1, y: float = -1, instant: bool = False) -> None:
    """Moves the scroll box with this id. A negative number leaves that direction as it is."""
    check_thread()
    lib.bare_scroll_to(id, x, y, instant)
