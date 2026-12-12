#!/usr/bin/env python3
"""Makes a pack's heights.png: drawn heights for Settings > Surface depth.

    python3 tools/make_heights.py [pack folder]      (default: data/resourcepacks/jrpg)

heights.png sits beside the pack's atlas.png, the same size and layout. Grey is the
height (black the bottom of a groove, white the top of a stone); a tile with any pixel
not see-through is drawn, and the game uses it instead of guessing from the tile's
colours (render/AtlasTexture.h loadHeights, shaders/chunk.frag reliefH). Tiles left
see-through keep the guess.

This draws the building tiles from where their mortar or gaps are: the mortar at the
bottom, each stone or board bevelled up from its edges, every stone a little higher
or lower than the next. A start to paint over: open heights.png in any paint program,
keep the layout, paint greys. New block textures can come with their own heights.

Needs Pillow (pip install pillow).
"""
import random
import sys
from pathlib import Path

from PIL import Image

TILE = 16

# Each tile: how to find its mortar (or the gaps between boards).
#   ("rows", rows, joints)   mortar along whole rows; joints: {row range: [columns]}
#   ("light",)               the tile's clearly lighter pixels are the mortar
#   ("dark",)                the tile's clearly darker pixels are the gaps
# by the block names in the pack's atlas_config.toml (their side tile)
LAYOUTS = {
    # red bricks: mortar rows 0, 4, 8, 12; running bond joints
    "bricks": ("rows", [0, 4, 8, 12], {(1, 4): [0, 8], (5, 8): [4, 12], (9, 12): [0, 8], (13, 16): [4, 12]}),
    # stone bricks and slate: mortar rows 3, 7, 11, 15
    "stone_bricks": ("rows", [3, 7, 11, 15], {(0, 3): [7, 15], (4, 7): [3, 11], (8, 11): [7, 15], (12, 15): [3, 11]}),
    "slate": ("rows", [3, 7, 11, 15], {(0, 3): [7, 15], (4, 7): [3, 11], (8, 11): [7, 15], (12, 15): [3, 11]}),
    # boards: the gaps between them, and where one board ends
    "planks": ("rows", [3, 7, 11, 15], {}),
    "dark_planks": ("rows", [4, 9, 15], {(0, 4): [3], (5, 9): [11]}),
    # mortar lighter than the stones
    "herringbone_bricks": ("light",),
    "fieldstone": ("light",),
    # shingles and set stones: their dark joints
    "roof_tiles": ("dark",),
    "cobblestone": ("dark",),
}


def side_tiles(config: Path):
    """block name -> its side tile (x, y), from atlas_config.toml"""
    out, name = {}, None
    for line in config.read_text().splitlines():
        line = line.split("#", 1)[0].strip()
        if line.startswith("name"):
            name = line.split("=", 1)[1].strip().strip('"')
        elif line.startswith("side") and name:
            xy = line.split("=", 1)[1].strip().strip("[]").split(",")
            out[name] = (int(xy[0]), int(xy[1]))
    return out


def lum(p):
    return 0.299 * p[0] + 0.587 * p[1] + 0.114 * p[2]


def mortar_mask(atlas, tx, ty, layout):
    """16 x 16 of True where the mortar / gap is"""
    m = [[False] * TILE for _ in range(TILE)]
    kind = layout[0]
    if kind == "rows":
        _, rows, joints = layout
        for r in rows:
            for x in range(TILE):
                m[r][x] = True
        for (y0, y1), cols in joints.items():
            for y in range(y0, y1):
                for c in cols:
                    m[y][c % TILE] = True
        return m
    L = [[lum(atlas.getpixel((tx * TILE + x, ty * TILE + y))) for x in range(TILE)] for y in range(TILE)]
    avg = sum(map(sum, L)) / (TILE * TILE)
    for y in range(TILE):
        for x in range(TILE):
            m[y][x] = L[y][x] > avg + 12 if kind == "light" else L[y][x] < avg - 12
    return m


def heights(mask, seed):
    """the mortar low, each stone bevelled up from its edges, stones a little uneven"""
    INF = 99
    d = [[0 if mask[y][x] else INF for x in range(TILE)] for y in range(TILE)]
    # distance to the nearest mortar (the tile repeats: wrap around)
    for _ in range(TILE):
        changed = False
        for y in range(TILE):
            for x in range(TILE):
                if d[y][x] == 0:
                    continue
                best = d[y][x]
                for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                    best = min(best, d[(y + dy) % TILE][(x + dx) % TILE] + 1)
                if best < d[y][x]:
                    d[y][x] = best
                    changed = True
        if not changed:
            break
    # each stone (a patch of not-mortar) its own lift
    rnd = random.Random(seed)
    stone = [[-1] * TILE for _ in range(TILE)]
    lift = []
    for y in range(TILE):
        for x in range(TILE):
            if mask[y][x] or stone[y][x] >= 0:
                continue
            k = len(lift)
            lift.append(rnd.uniform(-0.08, 0.06))
            todo = [(x, y)]
            stone[y][x] = k
            while todo:
                cx, cy = todo.pop()
                for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                    nx, ny = (cx + dx) % TILE, (cy + dy) % TILE
                    if not mask[ny][nx] and stone[ny][nx] < 0:
                        stone[ny][nx] = k
                        todo.append((nx, ny))
    BEVEL = {0: 0.08, 1: 0.62, 2: 0.86}
    out = [[0] * TILE for _ in range(TILE)]
    for y in range(TILE):
        for x in range(TILE):
            h = BEVEL.get(d[y][x], 1.0)
            if stone[y][x] >= 0:
                h += lift[stone[y][x]]
            out[y][x] = max(0, min(255, round(h * 235 + 10)))
    return out


def main():
    pack = Path(sys.argv[1] if len(sys.argv) > 1 else "data/resourcepacks/jrpg")
    atlas = Image.open(pack / "atlas.png").convert("RGBA")
    tiles = side_tiles(pack / "atlas_config.toml")
    out_path = pack / "heights.png"
    out = Image.open(out_path).convert("RGBA") if out_path.exists() else Image.new("RGBA", atlas.size, (128, 128, 128, 0))
    if out.size != atlas.size:
        out = Image.new("RGBA", atlas.size, (128, 128, 128, 0))
    done = []
    for name, layout in LAYOUTS.items():
        if name not in tiles:
            continue
        tx, ty = tiles[name]
        h = heights(mortar_mask(atlas, tx, ty, layout), seed=tx * 31 + ty)
        for y in range(TILE):
            for x in range(TILE):
                g = h[y][x]
                out.putpixel((tx * TILE + x, ty * TILE + y), (g, g, g, 255))
        done.append(name)
    out.save(out_path)
    print(f"{out_path}: drew {', '.join(done)}")


if __name__ == "__main__":
    main()
