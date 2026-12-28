"""examples/widgets.c in Python: every core widget in one settings panel, no custom styling."""
import bare

ROOMS = ["Living room", "Kitchen", "Bedroom", "Office", "Garden"]

bare.window(760, 560, "Bare: widgets")
power, night, dark = True, False, True
volume, warmth = 40.0, 3200.0
room = saved = 0
while bare.frame():
    t = bare.theme()
    with bare.row(width=bare.GROW, height=bare.GROW, padding=32, gap=24):
        with bare.column(style=t.card, width=220, height=bare.GROW, gap=2):
            bare.text("Rooms", style=t.heading)
            for i, name in enumerate(ROOMS):
                if bare.list_item(name, i == room, id=bare.id("room", i)).clicked:
                    room = i
        with bare.column(style=t.card, width=bare.GROW, height=bare.GROW, gap=16):
            bare.text(ROOMS[room], style=t.title)
            power = bare.checkbox("Power", power)
            night = bare.checkbox("Night mode", night)
            was, dark = dark, bare.checkbox("Dark theme", dark)
            if dark != was:
                bare.set_theme(bare.theme_dark() if dark else bare.theme_light())
            with bare.row(gap=16, align=bare.CENTER):
                with bare.row(width=70):
                    bare.text("Volume", style=t.body)
                volume = bare.slider(volume, 0, 100, width=240, a11y={"label": "Volume"})
                bare.text(f"{volume:.0f}%")
            with bare.row(gap=16, align=bare.CENTER):
                with bare.row(width=70):
                    bare.text("Warmth", style=t.body)
                warmth = bare.slider(warmth, 2000, 6500, width=240, a11y={"label": "Warmth"})
                bare.text(f"{warmth:.0f} K")
            bare.box(height=bare.GROW)
            with bare.row(gap=10):
                if bare.button("Reset").clicked:
                    volume, warmth, power, night = 40.0, 3200.0, True, False
                if bare.button("Save", style=t.primary).clicked:
                    saved += 1
            if saved:
                bare.text(f"Saved {saved} time{'' if saved == 1 else 's'}.")
bare.quit()
