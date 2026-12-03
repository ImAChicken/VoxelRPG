#!/usr/bin/env python3
"""Grass clump textures for the grass cards (Settings > Grass far: Cards).

(Claude, 2026-12-03; Eddie: "Any kenny assets for grass come in handy here or
not really?", the agreed plan: Kenney's grass clumps as a ring of cards past
the blades.) From Kenney's Foliage Sprites, CC0, in art/foliage/Shaded.

Each card is a wide clump of grass standing on the bottom edge, white to grey
(the sprites' own shading kept as light and dark) with alpha: a few of the
grass sprites side by side and overlapping, the back ones darker and a little
shorter, so one card reads as a patch rather than one tuft. The game colours
it root to tip from the painted palette (shaders/grasscard.*), like the blades.

Writes data/textures/grass_cards.png: VARIANTS tiles of SIZE x SIZE side by
side. Deterministic (seeded); re-run after changing a recipe.
Run from the repo root: python3 tools/gen_grass_cards.py
"""
import os
import random
from PIL import Image, ImageEnhance

SRC = "art/foliage/Shaded"
OUT = "data/textures/grass_cards.png"
SIZE = 256
SS = 2

# the grass sprites (art/foliage/Shaded/sprite_NNNN.png) each card mixes
RECIPES = [
    [52, 53, 54],
    [55, 56, 62],
    [62, 63, 66],
    [53, 65, 69],
    [56, 57, 67],
    [52, 66, 75],
    [63, 69, 54],
    [57, 65, 55],
]


def sprite(n):
    im = Image.open(os.path.join(SRC, "sprite_%04d.png" % n)).convert("RGBA")
    return im.crop(im.getbbox())


def gray(im, bright=1.0):
    r, g, b, a = im.split()
    l = Image.merge("RGB", (r, g, b)).convert("L")
    if bright != 1.0:
        l = ImageEnhance.Brightness(l).enhance(bright)
    return Image.merge("RGBA", (l, l, l, a))


def card(parts, seed):
    rnd = random.Random(seed)
    S = SIZE * SS
    canvas = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    srcs = [sprite(p) for p in parts]
    tufts = []
    for i in range(7):
        depth = rnd.random()                          # 0 front .. 1 back
        x = rnd.uniform(0.18, 0.82) * S
        h = rnd.uniform(0.55, 0.95) * S * (1.0 - 0.25 * depth)
        tufts.append((depth, rnd.choice(srcs), x, h, rnd.random() < 0.5))
    tufts.sort(key=lambda t: -t[0])                    # the back ones first
    for depth, src, x, h, flip in tufts:
        im = gray(src, 1.0 - 0.35 * depth)
        if flip:
            im = im.transpose(Image.FLIP_LEFT_RIGHT)
        w = max(1, int(im.width * h / im.height))
        w = min(w, int(S * 0.6))
        im = im.resize((w, int(h)), Image.LANCZOS)
        canvas.alpha_composite(im, (int(x - w / 2), S - im.height))
    return canvas.resize((SIZE, SIZE), Image.LANCZOS)


def main():
    out = Image.new("RGBA", (SIZE * len(RECIPES), SIZE), (0, 0, 0, 0))
    for i, parts in enumerate(RECIPES):
        out.alpha_composite(card(parts, 1000 + i), (i * SIZE, 0))
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    out.save(OUT)
    print("wrote", OUT, out.size)


if __name__ == "__main__":
    main()
