#!/usr/bin/env python3
"""Ground patterns for the painted ground (Settings > Ground detail: Patterns).

(Claude, 2026-12-07; Eddie: "we may want to create a dirt path block for our
roads ... We need to create a new higher res texture for the ground. The paths
currently look very flat" / "starting with scattered wear is fine. Brown dirt
texture is fine as well".)

Each pattern is grey: how light the ground is there, and how high (the pebbles
stand up, the worn hollows sink). The game cuts it into 4 flat tones
(shaders/smooth.frag `groundPattern`, crisp at any distance, as the bark),
tints it with the block's `color` (blocks.toml), and tilts the light by its
slopes so each stone has a lit side and a shaded side. A block takes one with
`ground = "<name>"` (blocks.toml; render order below). The patterns wrap both
ways and lie flat across the ground, one tile GROUND_TILE (16) voxels each way.

    0 path      packed brown dirt: scattered pebbles and small stones, grit,
                hairline cracks (the lighter and darker worn patches are laid
                over it in the shader from world noise, so they never repeat;
                no ruts yet: those want the road's direction)

Writes data/textures/ground.png: the patterns side by side, SIZE x SIZE each,
and for the textured look (Settings > Ground look: Textured) each resource
pack's atlas tile for a block of each pattern: the pattern's tones in the
block's colour, scaled down (ATLAS_TILES: the block, its pattern, its colour).
Re-run it after changing a pattern; the game reads it when it starts.
"""
import math
import os
import random
import tomllib

from PIL import Image

SIZE = 256            # pixels a tile (the game lays one over GROUND_TILE = 16 voxels: 16 px a voxel)
NAMES = ["path"]
# the blocks whose atlas tile this draws: name, pattern, colour (blocks.toml), tones
ATLAS_TILES = [("dirt_path", "path", (0.62, 0.43, 0.27))]


def wrap_noise(rng, size, cells):
    """Smooth value noise that tiles: a cells x cells lattice, cosine-blended."""
    g = [[rng.random() for _ in range(cells)] for _ in range(cells)]
    out = [[0.0] * size for _ in range(size)]
    for y in range(size):
        fy = y * cells / size
        y0 = int(fy) % cells
        y1 = (y0 + 1) % cells
        ty = (1 - math.cos((fy - int(fy)) * math.pi)) * 0.5
        for x in range(size):
            fx = x * cells / size
            x0 = int(fx) % cells
            x1 = (x0 + 1) % cells
            tx = (1 - math.cos((fx - int(fx)) * math.pi)) * 0.5
            a = g[y0][x0] * (1 - tx) + g[y0][x1] * tx
            b = g[y1][x0] * (1 - tx) + g[y1][x1] * tx
            out[y][x] = a * (1 - ty) + b * ty
    return out


def path(rng):
    s = SIZE
    big = wrap_noise(rng, s, 5)
    mid = wrap_noise(rng, s, 12)
    fine = wrap_noise(rng, s, 64)
    h = [[0.0] * s for _ in range(s)]
    for y in range(s):
        for x in range(s):
            # packed dirt (tone 1), sun-dried lighter patches (tone 2) and worn darker hollows
            # (tone 0) with soft round edges, a little grit
            def sm(e0, e1, t):
                t = max(0.0, min(1.0, (t - e0) / (e1 - e0)))
                return t * t * (3 - 2 * t)
            # (the big patches are the shader's, from world noise, so they never repeat: here
            # only a gentle unevenness)
            v = 0.40 + (mid[y][x] - 0.5) * 0.10 + (big[y][x] - 0.5) * 0.06
            v += (fine[y][x] - 0.5) * 0.06
            if rng.random() < 0.025:
                v += rng.choice((-0.14, 0.14))        # grit
            h[y][x] = v

    def put(x, y, v, mode):
        x %= s
        y %= s
        if mode == "max":
            h[y][x] = max(h[y][x], v)
        elif mode == "min":
            h[y][x] = min(h[y][x], v)
        else:
            h[y][x] = v

    # hairline cracks: short wandering dark lines
    for _ in range(16):
        x, y = rng.uniform(0, s), rng.uniform(0, s)
        a = rng.uniform(0, math.tau)
        for _ in range(rng.randint(10, 26)):
            put(int(x), int(y), 0.16, "min")
            a += rng.uniform(-0.6, 0.6)
            x += math.cos(a)
            y += math.sin(a)

    # pebbles and small stones: raised, lighter, a dark rim where they meet the dirt
    stones = []
    tries = 0
    while len(stones) < 95 and tries < 5000:           # scattered: never two touching
        tries += 1
        r = rng.choice((1.1, 1.3, 1.5, 1.5, 1.8, 1.8, 2.1, 2.4, 2.8, 3.3))
        if rng.random() < 0.05:
            r = rng.uniform(4.0, 5.5)                 # now and then a bigger stone
        x, y = rng.uniform(0, s), rng.uniform(0, s)
        ok = True
        for (ox, oy, orr, *_rest) in stones:
            dx = min(abs(x - ox), s - abs(x - ox))
            dy = min(abs(y - oy), s - abs(y - oy))
            if dx * dx + dy * dy < (r + orr + 4) ** 2:
                ok = False
                break
        if ok:
            stones.append((x, y, r, rng.uniform(0.55, 0.95), rng.uniform(0, math.pi), rng.uniform(0.66, 0.9)))
    for cx, cy, r, sq, ang, top in stones:
        ca, sa = math.cos(ang), math.sin(ang)
        R = int(r + 2)
        for dy in range(-R, R + 1):
            for dx in range(-R, R + 1):
                u = (dx * ca + dy * sa) / r
                v = (-dx * sa + dy * ca) / (r * sq)
                d = math.sqrt(u * u + v * v)
                px, py = int(cx) + dx, int(cy) + dy
                if d < 1.0:
                    dome = math.sqrt(max(0.0, 1.0 - d * d))
                    put(px, py, 0.55 + (top - 0.55) * (0.55 + 0.45 * dome), "max")
                elif d < 1.35:
                    put(px, py, 0.24, "min")          # the rim

    img = Image.new("L", (s, s))
    img.putdata([int(max(0.0, min(1.0, h[y][x])) * 255) for y in range(s) for x in range(s)])
    return img


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    out = os.path.join(here, "..", "data", "textures", "ground.png")
    rng = random.Random(1207)
    makers = {"path": path}
    strip = Image.new("L", (SIZE * len(NAMES), SIZE))
    for i, n in enumerate(NAMES):
        strip.paste(makers[n](rng), (i * SIZE, 0))
    strip.convert("RGBA").save(out)
    print("wrote", os.path.normpath(out), strip.size)
    packs = os.path.join(here, "..", "data", "resourcepacks")
    for pack in sorted(os.listdir(packs)):
        cfg = os.path.join(packs, pack, "atlas_config.toml")
        atlas = os.path.join(packs, pack, "atlas.png")
        if not (os.path.exists(cfg) and os.path.exists(atlas)):
            continue
        text = open(cfg).read()
        img = Image.open(atlas).convert("RGBA")
        cols = int(text.split("atlas_cols")[1].split("=")[1].split()[0])
        ts = img.size[0] // cols
        for block, pat, col in ATLAS_TILES:
            key = 'name    = "%s"' % block
            if key not in text:
                continue
            top = text.split(key)[1].split("top")[1].split("[")[1].split("]")[0]
            tx, ty = (int(v) for v in top.split(","))
            # never over another block's or a sprite's tile (a wide sprite spans its neighbours)
            other = None
            for fm in tomllib.loads(text).get("face_map", []):
                if fm.get("name") == block:
                    continue
                w, h = fm.get("span", [1, 1])
                for f in ("top", "side", "bottom"):
                    if f in fm and fm[f][0] <= tx < fm[f][0] + w and fm[f][1] <= ty < fm[f][1] + h:
                        other = fm["name"]
            if other:
                print("  %s: %s's tile %d, %d is %s's: pick a free one in atlas_config.toml" % (pack, block, tx, ty, other))
                continue
            g = strip.crop((NAMES.index(pat) * SIZE, 0, (NAMES.index(pat) + 1) * SIZE, SIZE))
            tile = Image.new("RGB", (SIZE, SIZE))
            tile.putdata([tuple(int(min(1.0, c * (0.6 + 0.6 * (min(3, v * 4 // 256) / 3.0))) * 255) for c in col) for v in g.tobytes()])
            img.paste(tile.resize((ts, ts), Image.BOX), (tx * ts, ty * ts))
            print("  %s: %s's tile at %d, %d" % (pack, block, tx, ty))
        img.save(atlas)


if __name__ == "__main__":
    main()
