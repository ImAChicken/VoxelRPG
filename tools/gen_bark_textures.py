#!/usr/bin/env python3
"""Bark patterns for the round trunks (Settings > Trunks: Round).

(Claude, 2026-12-06; Eddie: "Textures are needed for trees now. We should use 2
or 4 tone textures and set colors like with the leaves".)

Each pattern is grey: how light the bark is there. The game cuts it into 2 or
4 flat tones (shaders/smooth.frag `barkTone`, crisp at any distance) and tints
it with the tree's bark colour (decorations.toml `bark_color`, else the log
block's `color`), as the leaf cards are tinted with their leaves' colour. The
patterns wrap round both ways; the trunk's texture runs round and along the
tube (render/TubeMesher.h), one tile BARK_TILE voxels each way.

    0 furrowed  oak, maple, willow: deep wavering ridges up the trunk
    1 birch     pale, with dark dashes across and a few dark scars
    2 smooth    beech, aspen: faint streaks up, a few rings across
    3 plated    pine, cypress: scaly plates parted by dark cracks
    4 charred   a burnt snag: blocky char parted by pale cracks

Writes data/textures/bark.png: the patterns side by side, SIZE x SIZE each.
Deterministic (seeded). Run from the repo root: python3 tools/gen_bark_textures.py
Keep the order in step with world/TreeSkeleton.h BARK_STYLES.
"""
import numpy as np
from PIL import Image

OUT = "data/textures/bark.png"
SIZE = 128


def noise(rng, sx, sy):
    """wrapping smooth noise, 0..1: white noise blurred in the frequency domain
    (sx, sy: how many blobs across and up; stretched one way when they differ)"""
    w = rng.standard_normal((SIZE, SIZE))
    fy = np.fft.fftfreq(SIZE)[:, None] * SIZE
    fx = np.fft.fftfreq(SIZE)[None, :] * SIZE
    g = np.exp(-((fx / sx) ** 2 + (fy / sy) ** 2))
    n = np.real(np.fft.ifft2(np.fft.fft2(w) * g))
    n -= n.min()
    return n / max(n.max(), 1e-9)


def voronoi(rng, cells_x, cells_y):
    """wrapping cells: (distance to the nearest edge, the cell's own random 0..1)"""
    pts = []
    for j in range(cells_y):
        for i in range(cells_x):
            pts.append(((i + rng.random()) / cells_x, (j + rng.random()) / cells_y, rng.random()))
    ys, xs = np.mgrid[0:SIZE, 0:SIZE] / SIZE
    d1 = np.full((SIZE, SIZE), 9.0)
    d2 = np.full((SIZE, SIZE), 9.0)
    own = np.zeros((SIZE, SIZE))
    for (px, py, v) in pts:
        for ox in (-1, 0, 1):
            for oy in (-1, 0, 1):
                d = np.hypot((xs - px - ox) * cells_x, (ys - py - oy) * cells_y)
                closer = d < d1
                d2 = np.where(closer, d1, np.minimum(d2, d))
                own = np.where(closer, v, own)
                d1 = np.where(closer, d, d1)
    return d2 - d1, own


def furrowed(rng):
    xs = np.mgrid[0:SIZE, 0:SIZE][1] / SIZE
    warp = noise(rng, 1.5, 1.2) * 0.7 + noise(rng, 5, 1.5) * 0.3     # (slow up the trunk: ridges wander, not swirl)
    ridges = 6
    r = np.abs(np.sin(np.pi * (xs * ridges + warp)))          # 0 in a furrow, 1 on a ridge
    r = r ** 0.55
    breaks = noise(rng, 10, 4)                                  # the ridges part here and there
    r = r * (0.8 + 0.2 * breaks) - (breaks < 0.15) * 0.3
    return np.clip(r * 0.9 + (noise(rng, 24, 6) - 0.5) * 0.15, 0, 1)


def birch(rng):
    b = np.full((SIZE, SIZE), 0.85)
    dashes = noise(rng, 6, 40)                                  # short and wide: dashes across
    b = np.where(dashes > 0.78, 0.15, b)
    scars = noise(rng, 4, 6)
    b = np.where(scars > 0.86, 0.1, b)
    return np.clip(b + (noise(rng, 30, 30) - 0.5) * 0.15, 0, 1)


def smooth(rng):
    s = 0.6 + (noise(rng, 14, 2) - 0.5) * 0.5                  # streaks up
    rings = noise(rng, 2, 12)
    s = np.where(rings > 0.8, s - 0.3, s)
    return np.clip(s + (noise(rng, 30, 30) - 0.5) * 0.1, 0, 1)


def plated(rng):
    edge, own = voronoi(rng, 6, 4)                              # plates taller than wide
    p = 0.45 + own * 0.45
    p = np.where(edge < 0.12, 0.05, p)                          # the cracks
    p = np.where((edge >= 0.12) & (edge < 0.25), p * 0.75, p)   # a darker rim to each plate
    return np.clip(p + (noise(rng, 30, 30) - 0.5) * 0.1, 0, 1)


def charred(rng):
    edge, own = voronoi(rng, 7, 7)
    c = 0.15 + own * 0.2
    c = np.where(edge < 0.1, 0.9, c)                            # pale cracks between the char
    return np.clip(c + (noise(rng, 30, 30) - 0.5) * 0.1, 0, 1)


def main():
    rng = np.random.default_rng(20261206)
    makers = [furrowed, birch, smooth, plated, charred]
    out = np.zeros((SIZE, SIZE * len(makers)), dtype=np.uint8)
    for k, f in enumerate(makers):
        out[:, k * SIZE:(k + 1) * SIZE] = (np.clip(f(rng), 0, 1) * 255).astype(np.uint8)
    rgba = np.stack([out, out, out, np.full_like(out, 255)], axis=-1)
    Image.fromarray(rgba, "RGBA").save(OUT)
    print("wrote", OUT, rgba.shape)


if __name__ == "__main__":
    main()
