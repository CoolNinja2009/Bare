"""Two windows, and the rest of the window's calls that a script can see."""
import threading

import bare

a = b = 0
told, wrong = "", ""


def from_a_thread():
    global wrong
    try:
        bare.box()
    except RuntimeError as e:
        wrong = str(e)
    bare.wake()


bare.window(400, 460, "First", min_width=200)
second = bare.window_new(width=300, height=200, title="Second")
threading.Thread(target=from_a_thread).start()
bare.set_clipboard("né 🙂")
while bare.frame():
    with bare.column(gap=6, padding=10):
        if bare.button("one").clicked:
            a += 1
        if bare.button("Open").clicked:
            bare.file_dialog(bare.id("open"), bare.FILE_SAVE, "Text:txt")
        chosen = bare.file_chosen(bare.id("open"))
        if chosen is not None:
            told = f"chose [{chosen.replace(chr(92), '/').rsplit('/', 1)[-1]}]"
        if bare.key_pressed(bare.KEY_F2):
            bare.window_show(second, False)
        bare.text(f"one {a}, two {b}")
        bare.text(told)
        bare.text(f"clipboard {bare.clipboard()}")
        bare.text(f"size {bare.window_size().x:.0f}, monitors {len(bare.monitors()) > 0}, shown {bare.window_shown(second)}")
        bare.text(f"wide {bare.text_width('Hello', size=20) > bare.text_width('Hello', size=10) > 0}")
        bare.text(wrong[:46])
    if bare.use(second):
        if bare.button("two").clicked:
            b += 1
bare.quit()
