"""Bare's learned denoiser, v1: a small recurrent U-Net predicting filter kernels (docs/DENOISER.md section 9).

Per frame it takes the seven guides plus last frame's output and its own hidden state, both carried here by the
motion vectors, and predicts:

  * a 5x5 kernel per pixel at three scales (full, 1/2, 1/4) for diffuse and specular light, applied to the noisy
    demodulated signal (so the output is a weighted average of real samples: no hallucinated detail, HDR safe);
  * how much of each coarser scale to blend in (beta) and how much of last frame's output to keep (alpha);
  * eight hidden channels handed to the next frame.

Everything is plain convolutions, pooling, bilinear resampling and per-pixel weighted sums, so it ports to
bare_compute shaders as is. The light is put back together the way bare_denoise's resolve does it:
diffuse x base x (1 - metal) + specular x F0 + emission.
"""
import torch
import torch.nn as nn
import torch.nn.functional as F

K = 5          # kernel size at every scale
HIDDEN = 8     # recurrent channels
IN_CH = 34     # see features()


def warp(image, motion):
    """Last frame's `image` brought to this frame: each pixel reads where its point was (pixel + motion)."""
    n, _, h, w = image.shape
    ys, xs = torch.meshgrid(torch.arange(h, device=image.device, dtype=motion.dtype),
                            torch.arange(w, device=image.device, dtype=motion.dtype), indexing="ij")
    gx = (xs + 0.5 + motion[:, 0]) / w * 2 - 1
    gy = (ys + 0.5 + motion[:, 1]) / h * 2 - 1
    grid = torch.stack((gx, gy), -1)
    return F.grid_sample(image, grid.to(image.dtype), mode="bilinear", padding_mode="border", align_corners=False)


def warp_nearest(image, motion):
    n, _, h, w = image.shape
    ys, xs = torch.meshgrid(torch.arange(h, device=image.device, dtype=motion.dtype),
                            torch.arange(w, device=image.device, dtype=motion.dtype), indexing="ij")
    gx = (xs + 0.5 + motion[:, 0]) / w * 2 - 1
    gy = (ys + 0.5 + motion[:, 1]) / h * 2 - 1
    grid = torch.stack((gx, gy), -1)
    inside = ((gx.abs() < 1) & (gy.abs() < 1)).unsqueeze(1)
    return F.grid_sample(image, grid.to(image.dtype), mode="nearest", padding_mode="border",
                         align_corners=False), inside


def apply_kernel(signal, weights):
    """signal (n, c, h, w), weights (n, K*K, h, w) already normalised: per-pixel weighted sum of the K x K patch."""
    n, c, h, w = signal.shape
    patches = F.unfold(signal, K, padding=K // 2).view(n, c, K * K, h, w)
    return (patches * weights.unsqueeze(1)).sum(2)


def conv(cin, cout):
    return nn.Sequential(nn.Conv2d(cin, cout, 3, padding=1), nn.LeakyReLU(0.1, inplace=True))


# Channels per level (full, 1/2, 1/4, 1/8) and convolutions per block at each level.
SIZES = {
    "big":   ((32, 48, 64, 80), (2, 2, 2, 2)),   # 93k multiply-adds a pixel
    "small": ((16, 32, 48, 64), (1, 2, 2, 2)),   # 32k
    "rt":    ((12, 24, 32, 48), (1, 1, 2, 1)),   # 16k: the real-time candidate
}


def block(cin, cout, n):
    return conv(cin, cout) if n == 1 else nn.Sequential(conv(cin, cout), *[conv(cout, cout) for _ in range(n - 1)])


class Denoiser(nn.Module):
    def __init__(self, size="big", small=False):
        super().__init__()
        size = "small" if small else size
        self.size = size
        (c0, c1, c2, c3), (n0, n1, n2, n3) = SIZES[size]
        self.enc0 = block(IN_CH, c0, n0)
        self.enc1 = block(c0, c1, n1)
        self.enc2 = block(c1, c2, n2)
        self.mid = block(c2, c3, n3)
        self.dec2 = block(c3 + c2, c2, n2)
        self.dec1 = block(c2 + c1, c1, n1)
        self.dec0 = block(c1 + c0, c0, n0)
        self.head2 = nn.Conv2d(c2, 2 * K * K, 1)                 # quarter: kernels
        self.head1 = nn.Conv2d(c1, 2 * K * K + 2, 1)             # half: kernels, beta
        self.head0 = nn.Conv2d(c0, 2 * K * K + 2 + 2 + HIDDEN, 1)  # full: kernels, beta, alpha, hidden

    def forward(self, x, noisy, prev_out, history_ok):
        """x: features (n, IN_CH, h, w); noisy: (n, 6, h, w) linear demodulated diffuse + specular;
        prev_out: (n, 6, h, w) last output warped here; history_ok: (n, 2, h, w) 0..1.
        Returns the filtered (n, 6, h, w) signal and the hidden state (n, HIDDEN, h, w). h, w multiples of 8."""
        e0 = self.enc0(x)
        e1 = self.enc1(F.avg_pool2d(e0, 2))
        e2 = self.enc2(F.avg_pool2d(e1, 2))
        m = self.mid(F.avg_pool2d(e2, 2))
        d2 = self.dec2(torch.cat((F.interpolate(m, scale_factor=2, mode="bilinear", align_corners=False), e2), 1))
        d1 = self.dec1(torch.cat((F.interpolate(d2, scale_factor=2, mode="bilinear", align_corners=False), e1), 1))
        d0 = self.dec0(torch.cat((F.interpolate(d1, scale_factor=2, mode="bilinear", align_corners=False), e0), 1))
        h2, h1, h0 = self.head2(d2), self.head1(d1), self.head0(d0)

        kk = K * K
        out = []
        for s in range(2):   # diffuse, specular
            sig = noisy[:, 3 * s:3 * s + 3].float()
            n1, n2 = F.avg_pool2d(sig, 2), F.avg_pool2d(sig, 4)
            f2 = apply_kernel(n2, torch.softmax(h2[:, kk * s:kk * (s + 1)].float(), 1))
            f1 = apply_kernel(n1, torch.softmax(h1[:, kk * s:kk * (s + 1)].float(), 1))
            b1 = torch.sigmoid(h1[:, 2 * kk + s:2 * kk + s + 1].float())
            f1 = f1 + b1 * (F.interpolate(f2, scale_factor=2, mode="bilinear", align_corners=False) - f1)
            f0 = apply_kernel(sig, torch.softmax(h0[:, kk * s:kk * (s + 1)].float(), 1))
            b0 = torch.sigmoid(h0[:, 2 * kk + s:2 * kk + s + 1].float())
            f0 = f0 + b0 * (F.interpolate(f1, scale_factor=2, mode="bilinear", align_corners=False) - f0)
            a = torch.sigmoid(h0[:, 2 * kk + 2 + s:2 * kk + 3 + s].float()) * history_ok[:, s:s + 1]
            out.append(f0 + a * (prev_out[:, 3 * s:3 * s + 3].float() - f0))
        hidden = torch.tanh(h0[:, 2 * kk + 4:2 * kk + 4 + HIDDEN])
        return torch.cat(out, 1), hidden


def features(g, prev):
    """Network inputs for one frame.

    g: dict of guide tensors (n, c, h, w) as dataset.py loads them: diffuse, specular, surface, depth_motion,
    albedo, emission, reflection_motion. prev: None (first frame) or dict with last frame's 'out' (n, 6, h, w),
    'hidden' and 'depth' (n, 1, h, w).
    Returns (x, noisy, prev_out_warped, history_ok)."""
    diffuse, specular = g["diffuse"], g["specular"]
    depth = g["depth_motion"][:, 0:1]
    motion = g["depth_motion"][:, 1:3]
    prev_depth = g["depth_motion"][:, 3:4]
    rmotion = g["reflection_motion"][:, 0:2]
    has = (depth > 0).float()
    noisy = torch.cat((diffuse[:, :3], specular[:, :3]), 1).clamp(0, 6e4)

    def hit_feature(d):   # 0 = unknown (far): 1
        return torch.where(d > 0, d / (d + depth.clamp_min(1e-3)), torch.ones_like(d))

    n, _, h, w = depth.shape
    if prev is None:
        prev_out = torch.zeros_like(noisy)
        hidden = torch.zeros((n, HIDDEN, h, w), device=depth.device, dtype=depth.dtype)
        ok = torch.zeros((n, 2, h, w), device=depth.device, dtype=depth.dtype)
    else:
        spec_motion = torch.where(rmotion.abs().amax(1, keepdim=True) < 1e4, rmotion, motion)
        d_prev, inside = warp_nearest(prev["depth"], motion)
        same = ((d_prev - prev_depth).abs() <= 0.03 * prev_depth.clamp_min(1e-3)) | ((d_prev <= 0) & (depth <= 0))
        ok_d = (same & inside).float()
        _, inside_s = warp_nearest(prev["depth"], spec_motion)
        ok_s = ok_d * inside_s.float()
        prev_out = torch.cat((warp(prev["out"][:, :3], motion), warp(prev["out"][:, 3:], spec_motion)), 1)
        hidden = warp(prev["hidden"], motion) * ok_d
        ok = torch.cat((ok_d, ok_s), 1)
    albedo = g["albedo"]
    x = torch.cat((
        torch.log1p(noisy),                                            # 6
        hit_feature(diffuse[:, 3:4]), hit_feature(specular[:, 3:4]),   # 2
        g["surface"][:, 0:3], albedo, has,                             # 3 + 4 + 1
        torch.log1p(prev_out.clamp_min(0)), ok,                        # 6 + 2
        hidden,                                                        # 8
        motion / 16,                                                   # 2
    ), 1)
    return x, noisy, prev_out, ok


def radiance(signal, g):
    """Filtered demodulated (n, 6, h, w) back to light as seen, as bare_denoise's resolve does."""
    albedo = g["albedo"]
    base, metal = albedo[:, :3], albedo[:, 3:4]
    f0 = 0.04 * (1 - metal) + base * metal
    return signal[:, :3] * base * (1 - metal) + signal[:, 3:] * f0 + g["emission"][:, :3]


def macs_per_pixel(model):
    """Multiply-adds per output pixel, counting each level at its own resolution."""
    total = 0.0
    for name, mod in model.named_modules():
        if isinstance(mod, nn.Conv2d):
            scale = {"enc0": 1, "dec0": 1, "head0": 1, "enc1": 4, "dec1": 4, "head1": 4,
                     "enc2": 16, "dec2": 16, "head2": 16, "mid": 64}[name.split(".")[0]]
            total += mod.in_channels * mod.out_channels * mod.kernel_size[0] * mod.kernel_size[1] / scale
    return total
