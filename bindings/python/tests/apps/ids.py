"""Automatic ids: a helper called from several places, a loop, and an element that keeps its state when others appear."""
import bare

counts = {}
more = False


def counter(name):
    if bare.button(name).clicked:
        counts[name] = counts.get(name, 0) + 1


bare.window(400, 500, "ids")
while bare.frame():
    if bare.lib.bare_key_pressed(bare.KEY_F2):
        more = True
    with bare.column(gap=4, padding=8):
        if more:
            bare.box(width=50, height=20)
            bare.text("a row above")
        counter("first")
        counter("second")
        for i in range(3):
            if bare.button(f"loop {i}").clicked:
                counts[f"loop {i}"] = counts.get(f"loop {i}", 0) + 1
        with bare.column(height=60, scroll=bare.SCROLL_Y) as c:
            for i in bare.visible(1000, 20):
                bare.text(f"row {i}", id=bare.id("row", i))
        with bare.paragraph(size=18):
            bare.span("rich ")
            bare.span("text", weight=bare.BOLD)
        bare.text(f"list is {c.state.rect.h:.0f} high")
        bare.text(" ".join(f"{k}={v}" for k, v in sorted(counts.items())) or "nothing")
bare.quit()
