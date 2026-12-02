#!/usr/bin/env python3
"""Leaf cluster textures for the leaf cards (Settings > Leaves: Cards).

(Claude, 2026-12-02; Eddie: "I was thinking of leaves more like in the game the
witness. With those larger leaf textures with altered normals and the green
cloud", and with Kenney's Foliage Sprites, CC0, in art/foliage: "May need to
make the cluster textures from parts ... simple shapes and grayscale and let
the sprites be assigned a color".)

Each card is one cluster of leaves, white to grey (the shaded sprites' own
gradients kept as light and dark), with alpha. The game tints it with the
tree's leaf colour (render/LeafCards.h). Leaves are scattered in a disc, turned
outward from its middle with some wobble, bigger and denser toward the middle,
a little darker toward the middle and the back (fake depth inside the clump).

Writes data/textures/leaf_cards.png: VARIANTS tiles of SIZE x SIZE side by
side. Re-run after changing a recipe; deterministic (seeded).
Run from the repo root: python3 tools/gen_leaf_cards.py
"""
import math
import os
import random
from PIL import Image, ImageChops, ImageFilter

SRC = "art/foliage/Shaded"
OUT = "data/textures/leaf_cards.png"
SIZE = 256
SS = 2          # drawn at twice the size, then shrunk (smooth edges)


def sprite(n):
    im = Image.open(os.path.join(SRC, "sprite_%04d.png" % n)).convert("RGBA")
    return im.crop(im.getbbox())


def gray(im):
    """white..grey with alpha (the sprite's shading as brightness)"""
    r, g, b, a = im.split()
    l = Image.merge("RGB", (r, g, b)).convert("L")
    return Image.merge("RGBA", (l, l, l, a))


def scatter(parts, count, seed, size_range, spread=0.42, outward=True, darken=0.35):
    """A round clump: 'count' leaves from 'parts' (sprite numbers)"""
    rnd = random.Random(seed)
    S = SIZE * SS
    canvas = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    srcs = [gray(sprite(p)) for p in parts]
    leaves = []
    for i in range(count):
        # more toward the middle (sqrt for even area, then pulled in a little)
        r = (rnd.random() ** 0.7) * spread * S
        ang = rnd.random() * math.tau
        x, y = S / 2 + math.cos(ang) * r, S / 2 + math.sin(ang) * r
        depth = r / (spread * S)                       # 0 middle .. 1 edge
        sz = rnd.uniform(*size_range) * S * (1.15 - 0.35 * depth)
        rot = -math.degrees(ang) - 90 if outward else rnd.uniform(0, 360)
        rot += rnd.uniform(-35, 35)
        leaves.append((depth, rnd.choice(srcs), x, y, sz, rot, rnd.random()))
    # the middle ones first (behind), the edge ones over them
    leaves.sort(key=lambda t: t[0])
    for depth, src, x, y, sz, rot, shade in leaves:
        s = src.copy()
        k = sz / max(s.size)
        s = s.resize((max(1, int(s.size[0] * k)), max(1, int(s.size[1] * k))), Image.LANCZOS)
        s = s.rotate(rot, expand=True, resample=Image.BICUBIC)
        # darker deeper in (and a random touch each)
        f = 1.0 - darken * (1.0 - depth) - 0.12 * shade
        r_, g_, b_, a_ = s.split()
        l = r_.point(lambda v: int(v * f))
        s = Image.merge("RGBA", (l, l, l, a_))
        canvas.alpha_composite(s, (int(x - s.size[0] / 2), int(y - s.size[1] / 2)))
    return canvas


def ready(n, scale=0.92, darken=0.2):
    """One of the pack's own radial clusters, centred"""
    S = SIZE * SS
    s = gray(sprite(n))
    k = scale * S / max(s.size)
    s = s.resize((int(s.size[0] * k), int(s.size[1] * k)), Image.LANCZOS)
    canvas = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    r_, g_, b_, a_ = s.split()
    l = r_.point(lambda v: int(v * (1.0 - darken * 0.5)))
    s = Image.merge("RGBA", (l, l, l, a_))
    canvas.alpha_composite(s, ((S - s.size[0]) // 2, (S - s.size[1]) // 2))
    return canvas


# the variants, in the order render/LeafCards.h names them
RECIPES = [
    ("broad",   lambda: scatter([81, 82, 83, 89], 34, 11, (0.16, 0.26))),
    ("oak",     lambda: scatter([84, 85, 88], 26, 12, (0.18, 0.28))),
    ("maple",   lambda: scatter([86, 87, 88], 24, 13, (0.20, 0.30))),
    ("needle",  lambda: scatter([78, 79, 80], 60, 14, (0.22, 0.34), spread=0.30)),
    ("small",   lambda: scatter([81, 82, 89], 70, 15, (0.09, 0.15), spread=0.44)),
    ("radial",  lambda: ready(96)),
    ("radial2", lambda: ready(98)),
    ("sprig",   lambda: scatter([92, 93, 94, 95], 9, 16, (0.34, 0.5), spread=0.25)),
]


def main():
    tiles = []
    for name, make in RECIPES:
        im = make().resize((SIZE, SIZE), Image.LANCZOS)
        tiles.append(im)
        print("  %-8s %d%% covered" % (name, 100 * sum(1 for a in im.getchannel("A").getdata() if a > 128) // (SIZE * SIZE)))
    out = Image.new("RGBA", (SIZE * len(tiles), SIZE), (0, 0, 0, 0))
    for i, t in enumerate(tiles):
        out.paste(t, (i * SIZE, 0))
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    out.save(OUT, optimize=True)
    print("wrote %s (%d variants, %dpx)" % (OUT, len(tiles), SIZE))


if __name__ == "__main__":
    main()
