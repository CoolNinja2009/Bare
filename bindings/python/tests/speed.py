"""What 1,000 boxes cost in Python: the median of 60 frames, best of 3. Not a test: run it by hand on a Release library.
SDL_VIDEO_DRIVER=dummy keeps the window off the desktop. BARE_LIBRARY says which library, PYTHONPATH=bindings/python the layer."""
import time
from statistics import median

import bare

best = []
bare.window_cpu(True)
if not bare.window(400, 400, "speed"):
    raise SystemExit("no window")
bare.continuous(True)
for _ in range(3):
    took = []
    while len(took) < 60 and bare.frame():
        start = time.perf_counter()
        for i in range(1000):
            bare.box(width=3, height=3, color=bare.rgb(40, 120, 255))
        took.append(time.perf_counter() - start)
    best.append(median(took) * 1000)
print(f"{min(best):.2f} ms for 1,000 boxes")
bare.quit()
