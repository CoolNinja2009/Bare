"""Leaving a container early, in each way that Python has. Bare's own complaint about an open container would fail the test."""
import bare

told = "fine"


def leaves_by_return(kind):
    with bare.row(gap=4):
        with bare.column():
            if bare.button("return").clicked:
                return "returned"
            bare.text("after return")
    return kind


bare.window(400, 400, "broken")
while bare.frame():
    try:
        with bare.row(gap=4):
            with bare.stack():
                if bare.button("raise").clicked:
                    raise ValueError("oops")
            bare.text("after raise")
    except ValueError as e:
        told = f"caught {e}"
    told = leaves_by_return(told)
    for _ in range(1):
        with bare.row():
            if bare.button("break").clicked:
                told = "broke"
                break
            bare.text("after break")
    try:
        with bare.paragraph():
            bare.span("para")
            if bare.lib.bare_key_pressed(bare.KEY_F2):
                raise KeyError
    except KeyError:
        told = "caught in a paragraph"
    bare.text("the end")
    bare.text(told)
bare.quit()
