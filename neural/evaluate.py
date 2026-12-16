"""Scores trained denoisers against bare_denoise on held-out shots (whole frames, whole sequences).

    python neural/evaluate.py --data J:/bare_data --seeds 56-63 J:/bare_runs/v1_small/best.pt [more.pt ...]
        [--png OUT_DIR]

Each sequence runs from frame 0 with its history carried, as in an app. Per method: PSNR (tone mapped as
dataset.py does), relMSE, and flicker: the mean difference between the method's frame-to-frame change and the
reference's (lower is calmer), over frames 0-3 (no history yet) and 4-31.
"""
import argparse
import os
import sys

import numpy as np
import torch

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import dataset  # noqa: E402
import model as M  # noqa: E402
import train as T  # noqa: E402


def load(path, device):
    ck = torch.load(path, map_location=device)
    a = ck["args"]
    net = M.Denoiser("small" if a.get("small") else a.get("size", "big")).to(device)
    net.load_state_dict(ck["model"])
    net.eval()
    return net, ck


def run_sequence(net, shots, s, device):
    """The model's light for every frame of shot s, as numpy (h, w, 3)."""
    n = shots.frames
    prev, outs = None, []
    with torch.no_grad():
        for t in range(n):
            w = shots.window(s, t, 1, 0, 0, shots.width, shots.height)
            g = {k: torch.from_numpy(v).to(device).float() for k, v in w.items()}   # (1, c, h, w)
            x, noisy, prev_out, ok = M.features(g, prev)
            with torch.autocast("cuda", dtype=torch.bfloat16):
                sig, hidden = net(x, noisy, prev_out, ok)
            sig = sig.float()
            outs.append(M.radiance(sig, g)[0].permute(1, 2, 0).cpu().numpy())
            prev = {"out": sig, "hidden": hidden.float(), "depth": g["depth_motion"][:, 0:1]}
    return outs


def flicker(frames, refs, motions):
    """Mean |change of method - change of reference| between frames, the last one warped by the motion."""
    vals = []
    for t in range(1, len(frames)):
        a, valid = dataset.warp(dataset.tonemap(frames[t - 1]), motions[t])
        b, _ = dataset.warp(dataset.tonemap(refs[t - 1]), motions[t])
        d = (dataset.tonemap(frames[t]) - a) - (dataset.tonemap(refs[t]) - b)
        vals.append(float(np.abs(d)[valid].mean()))
    return [np.nan] + vals


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--data", required=True)
    ap.add_argument("--seeds", default="56-63")
    ap.add_argument("--png")
    ap.add_argument("checkpoints", nargs="+")
    args = ap.parse_args()
    device = "cuda"
    seeds = T.seed_list(args.seeds)
    nets = [(os.path.basename(os.path.dirname(p)) + "/" + os.path.basename(p), *load(p, device)) for p in args.checkpoints]
    methods = ["noisy", "bare_denoise"] + [name for name, _, _ in nets]
    # results[method] = list over (seed, frame) of (psnr, relmse, flicker)
    results = {m: {"early": [], "late": []} for m in methods}
    motion_of = {}
    for i, s in enumerate(seeds):
        shots = T.Shots(args.data, [s])
        noisy_dump, ref_dump = shots.shots[0]
        refs = [ref_dump.read("reference", t)[..., :3] for t in range(shots.frames)]
        motions = [noisy_dump.read("depth_motion", t)[..., 1:3] for t in range(shots.frames)]
        motion_of[s] = float(np.median(np.hypot(*np.moveaxis(motions[-1], -1, 0))))
        seqs = {"noisy": [dataset.radiance(noisy_dump, t) for t in range(shots.frames)],
                "bare_denoise": [noisy_dump.read("bare_denoise", t)[..., :3] for t in range(shots.frames)]}
        for name, net, _ in nets:
            seqs[name] = run_sequence(net, shots, 0, device)
        line = ["seed %d (motion %.2f px/frame):" % (s, motion_of[s])]
        for m in methods:
            fl = flicker(seqs[m], refs, motions)
            for t in range(shots.frames):
                row = (dataset.psnr(seqs[m][t], refs[t]), dataset.rel_mse(seqs[m][t], refs[t]), fl[t])
                results[m]["early" if t < 4 else "late"].append(row)
            late = np.array([dataset.psnr(seqs[m][t], refs[t]) for t in range(4, shots.frames)])
            line.append("%s %.2f" % (m, late.mean()))
        print("  ".join(line), flush=True)
        if args.png:   # the last frame: noisy, bare_denoise, each model, reference
            from PIL import Image
            os.makedirs(args.png, exist_ok=True)
            t = shots.frames - 1
            tiles = [np.clip(dataset.tonemap(seqs[m][t]), 0, 1) for m in methods] + [np.clip(dataset.tonemap(refs[t]), 0, 1)]
            row = np.concatenate(tiles, 1)
            Image.fromarray((row * 255 + 0.5).astype(np.uint8)).save(os.path.join(args.png, "seed_%04d.png" % s))

    print("\nheld-out seeds %s; columns: %s, then reference" % (args.seeds, ", ".join(methods)))
    print("%-28s %22s %22s" % ("", "frames 0-3", "frames 4-31"))
    print("%-28s %8s %8s %6s %8s %8s %8s" % ("method", "PSNR", "relMSE", "", "PSNR", "relMSE", "flicker"))
    for m in methods:
        e, l = np.array(results[m]["early"]), np.array(results[m]["late"])
        print("%-28s %8.2f %8.4f %6s %8.2f %8.4f %8.4f" % (m, e[:, 0].mean(), e[:, 1].mean(), "",
                                                           l[:, 0].mean(), l[:, 1].mean(), np.nanmean(l[:, 2])))
    for name, net, ck in nets:
        macs = M.macs_per_pixel(net)
        print("%s: step %s, %.0f multiply-adds a pixel (%.0f GMAC at 1280x800)" % (
            name, ck.get("step"), macs, macs * 1280 * 800 / 1e9))


if __name__ == "__main__":
    main()
