"""run(): the exception of a frame ends the loop and reaches the caller."""
import bare


def ui():
    if bare.button("raise").clicked:
        raise ValueError("from the frame")


bare.window(300, 200, "run")
try:
    bare.run(ui)
except ValueError as e:
    assert str(e) == "from the frame"
    bare.quit()
else:
    raise SystemExit("run() came back without the exception")
