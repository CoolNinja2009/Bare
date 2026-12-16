"""Renders a training set for Bare's learned denoiser with examples/pathtrace.

For each seed: a noisy run (the guides and bare_denoise's picture, frame by
frame) into OUT/seed_NNNN/noisy and a reference run (each frame's mean of
--spp samples, the clock held at that frame) into OUT/seed_NNNN/ref, then
`dataset.py check` on the pair. Seeds already done are skipped, so an
interrupted run picks up where it stopped.

    python neural/make_dataset.py --out J:/bare_data --seeds 0-63 --frames 32 --spp 1024

Disk: about 21 MB a frame at 640x400 (85 MB at 1280x800). Each run opens a
window for a moment; minimising it is fine.
"""
import argparse
import os
import shutil
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import dataset  # noqa: E402

DEFAULT_EXE = os.path.join(HERE, "..", "build-rt", "bin", "pathtrace.exe")


def seed_list(text):
    seeds = []
    for part in text.split(","):
        a, _, b = part.partition("-")
        seeds += range(int(a), int(b or a) + 1)
    return seeds


def complete(folder, frames):
    try:
        return dataset.Dump(folder).count >= frames
    except (OSError, ValueError, KeyError):
        return False


def run(exe, args, folder):
    if os.path.isdir(folder):
        shutil.rmtree(folder)
    os.makedirs(folder)
    r = subprocess.run([exe] + args + ["dump=" + folder], capture_output=True, text=True)
    if r.returncode != 0:
        raise RuntimeError("%s %s failed (%d): %s" % (exe, " ".join(args), r.returncode, r.stderr.strip()))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out", required=True, help="folder for the data (it gets big: see above)")
    ap.add_argument("--seeds", default="0-63", help="e.g. 0-63 or 0,5,9-12")
    ap.add_argument("--frames", type=int, default=32, help="frames a shot")
    ap.add_argument("--spp", type=int, default=1024, help="samples per reference frame")
    ap.add_argument("--size", default="640x400", help="WIDTHxHEIGHT of the traced frames")
    ap.add_argument("--exe", default=DEFAULT_EXE, help="pathtrace.exe (a -DBARE_RT=ON build)")
    args = ap.parse_args()
    if not os.path.isfile(args.exe):
        sys.exit("no pathtrace at %s: build with -DBARE_RT=ON, or pass --exe" % args.exe)

    common = ["frames=%d" % args.frames, "size=" + args.size]
    failed = []
    for seed in seed_list(args.seeds):
        folder = os.path.join(args.out, "seed_%04d" % seed)
        noisy, ref = os.path.join(folder, "noisy"), os.path.join(folder, "ref")
        if complete(noisy, args.frames) and complete(ref, args.frames):
            print("seed %d: already there" % seed)
            continue
        start = time.time()
        try:
            run(args.exe, ["seed=%d" % seed] + common, noisy)
            run(args.exe, ["seed=%d" % seed, "ref", "spp=%d" % args.spp] + common, ref)
            ok = dataset.check(noisy, ref)
        except RuntimeError as e:
            print(e)
            ok = False
        print("seed %d: %s in %.1f s" % (seed, "done" if ok else "FAILED the check", time.time() - start))
        if not ok:
            failed.append(seed)
    if failed:
        sys.exit("failed: %s" % ", ".join(map(str, failed)))


if __name__ == "__main__":
    main()
