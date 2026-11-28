"""denoise_eval.py: how close denoised captures of examples/pathtrace are to a reference.

    python bench/denoise_eval.py REF.bmp A.bmp [B.bmp ...]

Each image is a BARE_CAPTURE of the same camera and scene (BARE_FIXED_DT makes
runs repeat exactly); the reference is the `ref` mode's running mean after
thousands of frames. Compared as displayed (8-bit, after tone mapping), with
the panel's corner masked out. Prints, per image:

    relMSE   mean of (x - ref)^2 / (ref^2 + 0.01): squared error relative to brightness (lower is better)
    PSNR     10 log10(1 / MSE), in dB (higher is better)
    blotch   the error's energy at low frequencies: RMS of the error blurred over 8 px
             (white grain blurs away; blotches and bias don't)

How the captures are made is in docs/DENOISER.md (section 6).
"""
import sys

import numpy as np
from PIL import Image

PANEL = (470, 240)   # top-left corner covered by the example's panel (at 1280x800)


def load(path):
    a = np.asarray(Image.open(path).convert("RGB"), dtype=np.float64) / 255.0
    mask = np.ones(a.shape[:2], dtype=bool)
    mask[: PANEL[1], : PANEL[0]] = False
    return a, mask


def box_blur(x, r):
    k = 2 * r + 1
    c = np.cumsum(np.pad(x, ((r + 1, r), (0, 0), (0, 0)), mode="edge"), axis=0)
    x = (c[k:] - c[:-k]) / k
    c = np.cumsum(np.pad(x, ((0, 0), (r + 1, r), (0, 0)), mode="edge"), axis=1)
    return (c[:, k:] - c[:, :-k]) / k


def main():
    if len(sys.argv) < 3:
        print(__doc__)
        return 1
    ref, mask = load(sys.argv[1])
    print(f"{'image':40s} {'relMSE':>9s} {'PSNR':>7s} {'blotch':>8s}")
    for path in sys.argv[2:]:
        x, _ = load(path)
        if x.shape != ref.shape:
            print(f"{path}: {x.shape[1]}x{x.shape[0]}, the reference is {ref.shape[1]}x{ref.shape[0]}")
            continue
        e = x - ref
        rel = (e * e / (ref * ref + 0.01))[mask].mean()
        mse = (e * e)[mask].mean()
        low = box_blur(e, 8)
        blotch = np.sqrt((low * low)[mask].mean())
        print(f"{path[-40:]:40s} {rel:9.5f} {10 * np.log10(1 / mse):7.2f} {blotch:8.5f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
