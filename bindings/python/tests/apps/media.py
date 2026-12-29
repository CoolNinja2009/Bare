"""Images, fonts, sounds and pixels, with files in a folder whose name has other letters."""
import array
import gc
import math
import shutil
import tempfile
import threading
import wave
from pathlib import Path

import bare

folder = Path(tempfile.mkdtemp(prefix="ü 中 "))
shutil.copy(Path(__file__).parents[4] / "examples" / "assets" / "avatar.png", folder / "a.png")
lines = []


def raises(kind, call):
    try:
        call()
    except kind:
        return True
    return False


bare.window(500, 500, "media")
photo = bare.Image.load(folder / "a.png")
dots = bare.Image.from_pixels(2, 1, bytes([255, 0, 0, 255, 0, 255, 0, 255]))
w, h = photo.size
lines.append(f"image {w > 10 and h > 10} {dots.size}")
lines.append(f"update {dots.update(bytearray(8))}")
lines.append(f"short data {raises(ValueError, lambda: bare.Image.from_pixels(9, 9, b'abc'))} {raises(ValueError, lambda: dots.update(b'abc'))}")
lines.append(f"no file {raises(FileNotFoundError, lambda: bare.Image.load(folder / 'none.png'))} "
             f"{raises(FileNotFoundError, lambda: bare.Sound.load(folder / 'none.wav'))}")
pixels, dw, dh = bare.image_decode((folder / "a.png").read_bytes())
lines.append(f"decode {(dw, dh) == (w, h)} {len(pixels) == w * h * 4}")
mask = bare.text_pixels("A", size=40)
lines.append(f"text {len(mask.pixels) == mask.width * mask.height > 100} {max(mask.pixels) > 200} {bare.text_pixels(' ')}")
font = bare.font_load(Path(__file__).parents[4] / "assets" / "fonts" / "JetBrainsMono-Regular.ttf")
lines.append(f"font {font > 0}")

with wave.open(str(folder / "s.wav"), "wb") as f:
    f.setnchannels(1), f.setsampwidth(2), f.setframerate(8000)
    f.writeframes(array.array("h", [int(9000 * math.sin(i / 5)) for i in range(4000)]).tobytes())
sound = bare.Sound.load(folder / "s.wav")
beep = bare.Sound(array.array("f", [0.0, 0.5] * 4000), channels=2, rate=8000)
sound.play(0.5)
lines.append(f"sound {sound.length:.1f} {beep.length:.1f} {beep.samples[1:]} {len(beep.samples[0])}")
photo.close()
photo.close()
lines.append(f"closed {raises(ValueError, lambda: photo.size)}")

held = [bare.Image.from_pixels(1, 1, bytes(4))]
threading.Thread(target=lambda: (held.clear(), gc.collect())).start()      # freed on the window's thread, later
n = 0
while bare.frame():
    n += 1
    with bare.column(padding=10, gap=4):
        for line in lines:
            bare.text(line)
        bare.text("mono", font=font)
        bare.box(width=20, height=10, image=dots)
        bare.box(width=20, height=10, image=bare.picture(folder / "a.png", width=20, height=10))
bare.quit()
del dots, sound, beep
gc.collect()
bare.window(100, 100, "again")          # what is left of the first run must not free anything here
again = bare.Image.from_pixels(1, 1, bytes(4))
assert again.size == (1, 1)
bare.quit()
shutil.rmtree(folder)
