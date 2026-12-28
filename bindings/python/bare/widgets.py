"""Buttons, checkboxes, sliders, fields and the editor."""
from __future__ import annotations

from ctypes import byref
from typing import TYPE_CHECKING

from . import _raw
from ._call import options, site, utf8
from ._raw import BareState as State, lib

if TYPE_CHECKING:
    from typing_extensions import Unpack

    from ._options import BoxOptions

__all__ = ["button"]


def button(label: str, **o: Unpack[BoxOptions]) -> State:
    """if bare.button("Save").clicked: ..."""
    file, line = site(1)
    return lib.bare_button_(utf8(label), byref(options(_raw.BareBox, o)), file, line)
