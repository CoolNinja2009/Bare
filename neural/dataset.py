"""Training data for Bare's learned denoiser (docs/DENOISER.md section 9).

`pathtrace seed=S dump=DIR` writes a shot's guides and bare_denoise's picture
for every frame; `pathtrace seed=S ref dump=DIR spp=N` writes each frame's
reference (the mean of N samples with the clock held at that frame). This
module reads them back as numpy arrays.

    python neural/dataset.py check NOISY_DIR REF_DIR [--png OUT_DIR]

checks a pair of dumps against each other: the noisy frames average to the
reference, the motion vectors carry the last reference onto this one, and
how far bare_denoise is from it.
"""
import argparse
import json
import os
import sys

import numpy as np

DTYPES = {"rgba8": np.uint8, "rgba16f": np.float16, "rg16f": np.float16, "r16f": np.float16,
          "rgba32f": np.float32}


class Dump:
    """One dump folder: meta.json, frames.jsonl and <name>_<frame>.raw files."""

    def __init__(self, folder):
        self.folder = folder
        with open(os.path.join(folder, "meta.json")) as f:
            self.meta = json.load(f)
        with open(os.path.join(folder, "frames.jsonl")) as f:
            self.frames = [json.loads(line) for line in f if line.strip()]
        self.count = self.meta["frames"]
        self.names = list(self.meta["canvases"])

    def read(self, name, frame):
        """(height, width, channels) float32."""
        c = self.meta["canvases"][name]
        path = os.path.join(self.folder, "%s_%04d.raw" % (name, frame))
        a = np.fromfile(path, dtype=DTYPES[c["format"]])
        a = a.reshape(c["height"], c["width"], c["channels"]).astype(np.float32)
        return a / 255.0 if c["format"] == "rgba8" else a


def radiance(d, frame):
    """The noisy frame's light as seen: the guides recombined the way the denoiser's resolve does."""
    diffuse, specular = d.read("diffuse", frame)[..., :3], d.read("specular", frame)[..., :3]
    albedo = d.read("albedo", frame)
    base, metal = albedo[..., :3], albedo[..., 3:4]
    f0 = 0.04 * (1 - metal) + base * metal
    return diffuse * base * (1 - metal) + specular * f0 + d.read("emission", frame)[..., :3]


def tonemap(x):
    """What the comparisons are made on: Reinhard, then gamma 2.2 (close to how pathtrace shows it)."""
    x = np.maximum(x, 0)
    return (x / (1 + x)) ** (1 / 2.2)


def psnr(a, b):
    mse = np.mean((tonemap(a) - tonemap(b)) ** 2)
    return 10 * np.log10(1 / max(mse, 1e-12))


def rel_mse(a, b):
    return float(np.mean((a - b) ** 2 / (b ** 2 + 1e-2)))


def warp(image, motion):
    """Last frame's `image` brought to this frame: each pixel reads where its point was (pixel + motion), bilinear."""
    h, w = image.shape[:2]
    ys, xs = np.mgrid[0:h, 0:w].astype(np.float32)
    x, y = xs + motion[..., 0], ys + motion[..., 1]
    x0, y0 = np.floor(x).astype(int), np.floor(y).astype(int)
    fx, fy = (x - x0)[..., None], (y - y0)[..., None]
    valid = (x0 >= 0) & (y0 >= 0) & (x0 < w - 1) & (y0 < h - 1)
    x0, y0 = np.clip(x0, 0, w - 2), np.clip(y0, 0, h - 2)
    out = (image[y0, x0] * (1 - fx) * (1 - fy) + image[y0, x0 + 1] * fx * (1 - fy) +
           image[y0 + 1, x0] * (1 - fx) * fy + image[y0 + 1, x0 + 1] * fx * fy)
    return out, valid


def save_png(path, image):
    from PIL import Image
    Image.fromarray((np.clip(tonemap(image), 0, 1) * 255 + 0.5).astype(np.uint8)).save(path)


def check(noisy_dir, ref_dir, png_dir=None):
    noisy, ref = Dump(noisy_dir), Dump(ref_dir)
    ok = True
    if (noisy.meta["seed"], noisy.meta["width"], noisy.meta["height"]) != \
       (ref.meta["seed"], ref.meta["width"], ref.meta["height"]):
        print("the two dumps aren't the same shot (seed or size differ)")
        return False
    n = min(noisy.count, ref.count)
    for a, b in zip(noisy.frames[:n], ref.frames[:n]):
        if a["camera"] != b["camera"] or a["t"] != b["t"]:
            print("frame %d: the cameras differ between the dumps" % a["frame"])
            ok = False
    print("seed %d, %dx%d, %d frames, reference %d spp" % (ref.meta["seed"], ref.meta["width"],
                                                           ref.meta["height"], n, ref.meta["spp"]))
    print("frame  noisy/ref mean   noisy PSNR  bare_denoise PSNR  relMSE   warp err (raw -> warped)")
    total = np.zeros(3)
    prev_ref = None
    for k in range(n):
        r = ref.read("reference", k)[..., :3]
        x = radiance(noisy, k)
        dn = noisy.read("bare_denoise", k)[..., :3] if "bare_denoise" in noisy.names else None
        ratio = float(x.mean() / max(r.mean(), 1e-6))
        total += x.reshape(-1, 3).mean(0)
        warp_text = ""
        if prev_ref is not None:
            motion = noisy.read("depth_motion", k)[..., 1:3]
            w, valid = warp(prev_ref, motion)
            raw_err = np.abs(tonemap(prev_ref) - tonemap(r))[valid].mean()
            warped_err = np.abs(tonemap(w) - tonemap(r))[valid].mean()
            warp_text = "%.4f -> %.4f" % (raw_err, warped_err)
            if warped_err > raw_err * 1.02 + 1e-4:   # still shots: equal up to bilinear rounding
                ok = False
        print("%5d  %14.3f   %8.2f    %8s         %8s  %s" % (
            k, ratio, psnr(x, r), "%.2f" % psnr(dn, r) if dn is not None else "-",
            "%.4f" % rel_mse(dn, r) if dn is not None else "-", warp_text))
        if png_dir and k in (0, n - 1):
            os.makedirs(png_dir, exist_ok=True)
            save_png(os.path.join(png_dir, "noisy_%04d.png" % k), x)
            save_png(os.path.join(png_dir, "ref_%04d.png" % k), r)
            if dn is not None:
                save_png(os.path.join(png_dir, "bare_denoise_%04d.png" % k), dn)
        prev_ref = r
    return ok


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    c = sub.add_parser("check", help="check a noisy dump against its reference dump")
    c.add_argument("noisy")
    c.add_argument("ref")
    c.add_argument("--png", help="write previews of the first and last frames here")
    args = ap.parse_args()
    if args.cmd == "check":
        sys.exit(0 if check(args.noisy, args.ref, args.png) else 1)


if __name__ == "__main__":
    main()
