"""Every widget that changes a value, and fields at their limits."""
import bare

name, short, long, wrap, level, told, picked = "", "", "é" * 2500, False, 0.0, "", 0
bare.window(500, 700, "form")
while bare.frame():
    with bare.column(gap=8, padding=16):
        s = bare.input(name, placeholder="Name", width=300)
        name = s.text
        if s.submitted:
            told = f"sent {name}"
        short = bare.input(short, placeholder="Short", limit=8, width=300).text
        long = bare.input(long, label="Long", width=300).text
        wrap = bare.checkbox("Wrap", wrap)
        level = bare.slider(level, 0, 100, width=200, a11y=bare.A11y(label="Level"))
        for i in range(2):
            if bare.list_item(f"item {i}", i == picked, id=bare.id("item", i)).clicked:
                picked = i
        bare.text(f"Hello {name}!")
        bare.text(f"short is {len(short.encode())}: {short}.")
        bare.text(f"long is {len(long.encode())}")
        bare.text(f"wrap {wrap}, level {level:.0f}, picked {picked}")
        bare.text(told)
        if bare.button("Focus name").clicked:
            bare.focus(s.id)
        bare.text("name has focus" if bare.focused() == s.id else "elsewhere")
bare.quit()
