"""every() as several timers, label= on all kinds of elements, and sliders in whole numbers."""
import bare


class Clock:
    def __init__(self):
        self.beats = 0

    def tick(self, seconds):
        if bare.every(seconds):                     # one line of source for all rows
            self.beats += 1


seconds = halves = 0
rows = [Clock(), Clock()]
paused, closed, went, count, share, wrap = False, 0, 0, 3, 0, False
bare.window(500, 600, "handy")
while bare.frame():
    if bare.every(1):
        seconds += 1
    if bare.every(0.5): halves += 1                 # noqa: E701   not disturbed by the one above
    with bare.column(gap=8, padding=16):
        paused = bare.checkbox("Pause", paused, label="Pause the second row")
        for i, clock in enumerate(rows):
            with bare.row(id=bare.id("clock", i), label=f"clock {i}"):
                if i == 0 or not paused:
                    clock.tick(i + 1)
                bare.text(f"row {i}: {clock.beats}")
        bare.text(f"seconds {seconds}, halves {halves}")
        if bare.button("x", label="Close").clicked:
            closed += 1
        with bare.row(label="Back", hover={"scale": 1.1}, width=30, height=20) as back:
            pass
        went += back.state.clicked
        bare.box(label="Logo", width=30, height=10)
        with bare.glass_layer(bare.GLASS_FROST, label="Pane", width=60, height=20):
            pass
        bare.glass_surface(bare.GLASS_FROST, label="Surface", width=60, height=20)
        bare.list_item("a.txt", False, label="The file a.txt")
        count = bare.slider(count, 0, 10, whole=True, label="Count")
        share = bare.slider(share, 0, 1, label="Share")
        bare.text(f"closed {closed}, back {went}")
        bare.text(f"count {count!r}, share {share:.2f}")
bare.quit()
