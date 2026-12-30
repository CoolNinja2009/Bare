"""Correct uses that a type checker has to accept (test_window.py). It is never run."""
# mypy: warn-unused-ignores
from __future__ import annotations

from typing import TYPE_CHECKING

import bare

if TYPE_CHECKING:
    from typing_extensions import Unpack

    from bare._options import BoxOptions


class Finder:
    def prepare(self, query: str, flags: int) -> None: ...
    def match(self, line: str, start: int) -> None: ...


def own_button(label: str, **o: Unpack[BoxOptions]) -> bool:        # an app's own, from before boxes had a label
    return bare.button(label, **o).clicked


def own_slider(value: int, whole: bool) -> float:
    return bare.slider(value, 0, 10, whole=whole)


bare.window(400, 300, "typed", frameless=True)
bare.window_early(400, 300, "typed", min_width=20)
photo = bare.Image.load("a.png")
tile = bare.Image.texture(1, 1, bytes(4), repeat=True)
doc = bare.Doc("a")
name: str = ""
count, volume, wrap = 3, 0.5, False
while bare.frame():
    with bare.column(padding=8, gap=4, border=1, align=bare.CENTER, animate=bare.spring(0.3, 0.8), color=bare.rgb(1, 2, 3)) as c:
        hovered: bool = c.state.hovered
        bare.box(width=10, height=10, image=photo, shadow=bare.SHADOW_SOFT, hover={"color": bare.rgb(1, 2, 3)}, id=bare.id("a"))
        name = bare.input(name, placeholder="Name", limit=9).text
        bare.editor(doc, finder=Finder(), marks=[(0, 1, bare.rgb(1, 2, 3))], highlight=lambda line, state: ([], 0), line_numbers=True)
        if bare.every(1):
            count += 1
        count = bare.slider(count, 0, 10, whole=True, label="Count")
        bare.slider(1.5, 0, 2, whole=True)              # type: ignore[call-overload]   # it has to be refused
        own_button("a", width=50)
        volume = bare.slider(volume, 0, 1, label="Volume")
        wrap = bare.checkbox("Wrap", wrap, label="Wrap lines")
        wrap = bare.checkbox(label="Wrap", value=wrap, width=100)
        clicked: bool = bare.button("x", label="Close").clicked or bare.button(label="Save", width=50).clicked
        bare.list_item("a", False, label="The file a")
        bare.text("a", style=bare.theme().title, font=bare.MONO, max_lines=2)
bare.quit()
