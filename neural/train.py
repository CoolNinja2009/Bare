"""Trains Bare's learned denoiser (model.py) on make_dataset.py's shots.

    python neural/train.py --data J:/bare_data --run J:/bare_runs/v1 --hours 5
    python neural/train.py --data J:/bare_data,J:/bare_data_v2 --train 0-55,1000-1039 --val 56-63,1040-1047 ...

Each step: random 256x256 crops of random 8-frame windows of the training shots, run frame by frame (the output
and hidden state carried between frames, gradients through all of it). Loss: L1 of log(1 + light) against the
reference, plus the same on frame-to-frame change (flicker). Seeds --val (default 56-63) are never trained on.
Writes log.txt, last.pt and best.pt (lowest validation loss) into --run; resumes from last.pt.
"""
import argparse
import json
import math
import os
import random
import sys
import time

import numpy as np
import torch
import torch.nn.functional as F

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import dataset  # noqa: E402
import model as M  # noqa: E402

GUIDES = ["diffuse", "specular", "surface", "depth_motion", "albedo", "emission", "reflection_motion"]


class Shots:
    """Memory-mapped dumps: reads only the rows of a crop."""

    def __init__(self, root, seeds):
        self.shots = []
        roots = root.split(",")   # several datasets: each seed from the one that has it
        for s in seeds:
            folder = next((f for f in (os.path.join(r, "seed_%04d" % s) for r in roots) if os.path.isdir(f)),
                          os.path.join(roots[0], "seed_%04d" % s))
            noisy, ref = dataset.Dump(os.path.join(folder, "noisy")), dataset.Dump(os.path.join(folder, "ref"))
            self.shots.append((noisy, ref))
        self.frames = min(min(n.count, r.count) for n, r in self.shots)
        m = self.shots[0][0].meta
        self.width, self.height = m["width"], m["height"]
        self.maps = {}

    def _map(self, dump, name, frame):
        key = (dump.folder, name, frame)
        a = self.maps.get(key)
        if a is None:
            c = dump.meta["canvases"][name]
            a = np.memmap(os.path.join(dump.folder, "%s_%04d.raw" % (name, frame)), mode="r",
                          dtype=dataset.DTYPES[c["format"]], shape=(c["height"], c["width"], c["channels"]))
            if len(self.maps) > 4096:
                self.maps.clear()
            self.maps[key] = a
        return a

    def window(self, shot, start, length, x0, y0, w, h):
        """dict name -> float32 array (length, channels, h, w), the guides and 'reference'."""
        noisy, ref = self.shots[shot]
        out = {}
        for name in GUIDES + ["reference"]:
            d = ref if name == "reference" else noisy
            frames = [np.asarray(self._map(d, name, f)[y0:y0 + h, x0:x0 + w]) for f in range(start, start + length)]
            # Half floats until the GPU (half the bytes between processes); depth and motion stay full floats.
            dtype = np.float32 if name == "depth_motion" else np.float16
            out[name] = np.ascontiguousarray(np.stack(frames).transpose(0, 3, 1, 2), dtype=dtype)
        return out


class Crops(torch.utils.data.IterableDataset):
    def __init__(self, root, seeds, length, size, seed):
        self.root, self.seeds, self.length, self.size, self.seed = root, seeds, length, size, seed

    def __iter__(self):
        info = torch.utils.data.get_worker_info()
        rng = random.Random(self.seed + (info.id if info else 0) * 7919)
        shots = Shots(self.root, self.seeds)
        while True:
            s = rng.randrange(len(shots.shots))
            start = rng.randrange(shots.frames - self.length + 1)
            x0 = rng.randrange((shots.width - self.size) // 8 + 1) * 8
            y0 = rng.randrange((shots.height - self.size) // 8 + 1) * 8
            yield shots.window(s, start, self.length, x0, y0, self.size, self.size)


def to_device(batch, t, device):
    return {k: v[:, t].to(device, non_blocking=True).float() for k, v in batch.items()}


def run_window(net, batch, device, amp=True):
    """Runs the frames of a batch in order. Returns per-frame outputs (light) and guides."""
    prev, outs, gs = None, [], []
    for t in range(batch["diffuse"].shape[1]):
        g = to_device(batch, t, device)
        x, noisy, prev_out, ok = M.features(g, prev)
        with torch.autocast("cuda", dtype=torch.bfloat16, enabled=amp):
            sig, hidden = net(x, noisy, prev_out, ok)
        sig = sig.float()
        outs.append((M.radiance(sig, g), ok))
        gs.append(g)
        prev = {"out": sig, "hidden": hidden.float(), "depth": g["depth_motion"][:, 0:1]}
    return outs, gs


def loss_of(outs, gs, temporal_weight=1.0):
    total, last_l1 = 0.0, 0.0
    prev_lo, prev_lr = None, None
    for (rad, ok), g in zip(outs, gs):
        lo, lr = torch.log1p(rad.clamp_min(0)), torch.log1p(g["reference"][:, :3].clamp_min(0))
        l1 = (lo - lr).abs().mean()
        total = total + l1
        last_l1 = l1
        if prev_lo is not None:
            motion = g["depth_motion"][:, 1:3]
            d_out = lo - M.warp(prev_lo, motion)
            d_ref = lr - M.warp(prev_lr, motion)
            total = total + temporal_weight * ((d_out - d_ref).abs() * ok[:, :1]).mean()
        prev_lo, prev_lr = lo, lr
    return total / len(outs), last_l1


def seed_list(text):
    out = []
    for part in text.split(","):
        a, _, b = part.partition("-")
        out += range(int(a), int(b or a) + 1)
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--data", required=True)
    ap.add_argument("--run", required=True)
    ap.add_argument("--train", default="0-55")
    ap.add_argument("--val", default="56-63")
    ap.add_argument("--hours", type=float, default=5)
    ap.add_argument("--steps", type=int, default=0, help="stop after this many steps (0: by --hours)")
    ap.add_argument("--batch", type=int, default=4)
    ap.add_argument("--frames", type=int, default=8)
    ap.add_argument("--crop", type=int, default=256)
    ap.add_argument("--lr", type=float, default=3e-4)
    ap.add_argument("--workers", type=int, default=6)
    ap.add_argument("--small", action="store_true", help="same as --size small")
    ap.add_argument("--size", default="big", choices=["big", "small", "rt"], help="model.py SIZES")
    args = ap.parse_args()
    os.makedirs(args.run, exist_ok=True)
    device = "cuda"
    torch.backends.cudnn.benchmark = True
    log = open(os.path.join(args.run, "log.txt"), "a")

    def say(*a):
        line = " ".join(str(x) for x in a)
        print(line, flush=True)
        log.write(line + "\n")
        log.flush()

    net = M.Denoiser("small" if args.small else args.size).to(device)
    opt = torch.optim.AdamW(net.parameters(), lr=args.lr, weight_decay=1e-4)
    step, best, elapsed = 0, float("inf"), 0.0
    last = os.path.join(args.run, "last.pt")
    if os.path.exists(last):
        ck = torch.load(last, map_location=device)
        net.load_state_dict(ck["model"])
        opt.load_state_dict(ck["opt"])
        step, best, elapsed = ck["step"], ck["best"], ck.get("elapsed", 0.0)
        say("resumed at step", step)
    say("args", json.dumps(vars(args)))
    say("parameters %d, %.0f multiply-adds a pixel" % (sum(p.numel() for p in net.parameters()), M.macs_per_pixel(net)))

    loader = torch.utils.data.DataLoader(Crops(args.data, seed_list(args.train), args.frames, args.crop, step),
                                         batch_size=args.batch, num_workers=args.workers, pin_memory=True,
                                         persistent_workers=args.workers > 0)
    # A fixed validation set: the same windows every time.
    val_shots = Shots(args.data, seed_list(args.val))
    vrng = random.Random(1234)
    val = []
    for i in range(16):
        s = i % len(val_shots.shots)
        start = vrng.randrange(val_shots.frames - args.frames + 1)
        x0 = vrng.randrange((val_shots.width - args.crop) // 8 + 1) * 8
        y0 = vrng.randrange((val_shots.height - args.crop) // 8 + 1) * 8
        w = val_shots.window(s, start, args.frames, x0, y0, args.crop, args.crop)
        val.append({k: torch.from_numpy(v)[None] for k, v in w.items()})

    budget = args.hours * 3600
    total_steps = args.steps or None
    began = time.time() - elapsed
    it = iter(loader)
    while True:
        elapsed = time.time() - began
        if (total_steps and step >= total_steps) or (not total_steps and elapsed >= budget):
            break
        frac = (step / total_steps) if total_steps else elapsed / budget
        lr = args.lr * (0.02 + 0.98 * 0.5 * (1 + math.cos(math.pi * min(frac, 1)))) * min(1, (step + 1) / 500)
        for pg in opt.param_groups:
            pg["lr"] = lr
        batch = next(it)
        net.train()
        outs, gs = run_window(net, batch, device)
        loss, _ = loss_of(outs, gs)
        opt.zero_grad(set_to_none=True)
        loss.backward()
        torch.nn.utils.clip_grad_norm_(net.parameters(), 1.0)
        opt.step()
        step += 1
        if step % 50 == 0:
            say("step %d  loss %.4f  lr %.2e  %.2f h" % (step, loss.item(), lr, elapsed / 3600))
        if step % 1000 == 0 or step == 200:
            net.eval()
            vl, vlast = 0.0, 0.0
            with torch.no_grad():
                for b in val:
                    o, g = run_window(net, b, device)
                    a, c = loss_of(o, g)
                    vl += a.item() / len(val)
                    vlast += c.item() / len(val)
            ck = {"model": net.state_dict(), "opt": opt.state_dict(), "step": step, "best": min(best, vl),
                  "elapsed": time.time() - began, "args": vars(args)}
            torch.save(ck, last + ".tmp")
            os.replace(last + ".tmp", last)
            if vl < best:
                best = vl
                torch.save({"model": net.state_dict(), "step": step, "val": vl, "args": vars(args)},
                           os.path.join(args.run, "best.pt"))
            say("VAL step %d  loss %.4f  last-frame L1 %.4f  best %.4f" % (step, vl, vlast, best))
    say("done at step %d after %.2f h" % (step, (time.time() - began) / 3600))


if __name__ == "__main__":
    main()
