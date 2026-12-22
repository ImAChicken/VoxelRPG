#!/usr/bin/env python3
"""Paint the icons of items that have no model (fish, food, crops, seeds,
junk, coins) into one sheet: data/textures/item_icons.png, with
data/textures/item_icons.toml naming each item's cell. Run from the repo
root:

    python3 tools/gen_item_icons.py

Each icon is painted as 16 x 16 pixel art and blown up 4x to a 64-pixel
cell (the size ui/ItemIcon.h draws its model icons at), so they sit with
the voxel model icons. The base colour of each comes from the item's
own 'color' in items.toml. Items with a held model or worn gear get
their icon from that instead (ui/ItemIcon.h buildItemIcons) and are
skipped here. Edit this and run it again rather than the PNG.
(Claude, 2026-12-04)
"""
import os, tomllib
from PIL import Image

ITEMS = "data/registry/items.toml"
OUT_PNG = "data/textures/item_icons.png"
OUT_TOML = "data/textures/item_icons.toml"
P, SCALE, COLS = 16, 4, 16


def rgb(c, k=1.0):
    return tuple(max(0, min(255, int(round(v * 255 * k)))) for v in c) + (255,)


def mix(a, b, t):
    return tuple(int(round(a[i] + (b[i] - a[i]) * t)) for i in range(3)) + (255,)


OUTLINE = (24, 20, 18, 255)


class Pic:
    def __init__(self):
        self.px = {}

    def put(self, x, y, c):
        if 0 <= x < P and 0 <= y < P:
            self.px[(x, y)] = c

    def rect(self, x0, y0, x1, y1, c):
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1):
                self.put(x, y, c)

    def ellipse(self, cx, cy, rx, ry, c):
        for y in range(P):
            for x in range(P):
                if ((x + 0.5 - cx) / rx) ** 2 + ((y + 0.5 - cy) / ry) ** 2 <= 1.0:
                    self.put(x, y, c)

    def outline(self):
        """A dark edge round everything painted (the pixel-art look)."""
        filled = set(self.px)
        for (x, y) in list(filled):
            for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                q = (x + dx, y + dy)
                if q not in filled and 0 <= q[0] < P and 0 <= q[1] < P:
                    self.px[q] = OUTLINE

    def image(self):
        im = Image.new("RGBA", (P, P), (0, 0, 0, 0))
        for (x, y), c in self.px.items():
            im.putpixel((x, y), c)
        return im.resize((P * SCALE, P * SCALE), Image.NEAREST)


# ── The kinds of picture ─────────────────────────────────────
def fish(col, roasted=False, big=False):
    p = Pic()
    body = rgb(col)
    if roasted:
        body = mix(body, (150, 86, 40), 0.55)
    belly = mix(body, (240, 236, 220), 0.45)
    rx = 6.0 if big else 5.0
    p.ellipse(7.5, 8.5, rx, 3.2 if big else 2.7, body)
    p.ellipse(7.5, 9.6, rx - 1.2, 1.4, belly)
    for i, (lo, hi) in enumerate(((8, 9), (7, 10), (6, 11))):   # the tail, fanning out from the body
        p.rect(12 + i, lo, 12 + i, hi, body)
    p.rect(15, 5, 15, 7, body); p.rect(15, 10, 15, 12, body)    # (forked)
    p.rect(6, 5, 8, 5, mix(body, (0, 0, 0), 0.25))       # the fin
    if roasted:
        for x in (5, 8, 11):                             # grill marks
            p.rect(x, 7, x, 10, (70, 38, 18, 255))
    else:
        p.put(3, 8, (20, 20, 20, 255))                   # the eye
        p.put(3, 7, (240, 240, 240, 255))
    p.outline()
    return p


def bowl(col):
    p = Pic()
    wood = (120, 78, 44, 255)
    p.ellipse(8, 9.5, 7, 4.5, wood)
    p.rect(1, 7, 14, 9, wood)
    p.ellipse(8, 7, 6.6, 2.8, rgb(col))                  # what's in it
    p.put(5, 6, mix(rgb(col), (255, 255, 255), 0.4)); p.put(10, 7, mix(rgb(col), (255, 255, 255), 0.4))
    p.rect(5, 14, 10, 14, mix(wood, (0, 0, 0), 0.3))     # the foot
    p.outline()
    return p


def loaf(col):
    p = Pic()
    c = rgb(col)
    p.ellipse(8, 9, 6.5, 4, c)
    p.rect(2, 9, 13, 12, c)
    for x in (5, 8, 11):
        p.rect(x, 7, x, 8, mix(c, (255, 240, 200), 0.5))
    p.outline()
    return p


def pie(col):
    p = Pic()
    crust = (196, 140, 72, 255)
    p.ellipse(8, 9, 7, 4.5, crust)
    p.ellipse(8, 8.5, 5.5, 3, rgb(col))
    for x in (4, 8, 12):
        p.rect(x, 6, x, 11, crust)
    p.outline()
    return p


def potato(col, baked=False):
    p = Pic()
    c = rgb(col)
    if baked:
        c = mix(c, (150, 96, 50), 0.5)
    p.ellipse(8, 8.5, 5.5, 4.2, c)
    for (x, y) in ((6, 7), (9, 10), (10, 6)):
        p.put(x, y, mix(c, (0, 0, 0), 0.35))
    if baked:
        p.rect(6, 6, 10, 7, (250, 236, 160, 255))        # butter in the split
    p.outline()
    return p


def carrot(col):
    p = Pic()
    c = rgb(col)
    for i in range(9):                                   # the root, tapering down-left
        w = max(0, 2 - i // 4)
        p.rect(4 + i - w + 1, 4 + i, 4 + i + w + 1, 4 + i, c)
    leaf = (60, 150, 50, 255)
    p.rect(4, 1, 4, 3, leaf); p.rect(6, 1, 6, 3, leaf); p.rect(3, 2, 3, 3, leaf)
    p.outline()
    return p


def cabbage(col):
    p = Pic()
    c = rgb(col)
    p.ellipse(8, 8.5, 6, 5.5, c)
    p.ellipse(8, 8.5, 3.5, 3.2, mix(c, (255, 255, 230), 0.3))
    p.rect(8, 4, 8, 12, mix(c, (0, 0, 0), 0.2))
    p.outline()
    return p


def berries(col):
    p = Pic()
    c = rgb(col)
    for (x, y) in ((5, 9), (9, 9), (7, 6), (11, 6), (7, 11)):
        p.ellipse(x + 0.5, y + 0.5, 2, 2, c)
        p.put(x, y - 1, mix(c, (255, 255, 255), 0.5))
    p.rect(8, 2, 8, 4, (60, 120, 50, 255))
    p.outline()
    return p


def wheat(col):
    p = Pic()
    c = rgb(col)
    stalk = mix(c, (120, 100, 40), 0.4)
    for x, top in ((4, 3), (8, 1), (12, 3)):
        p.rect(x, top + 5, x, 14, stalk)
        p.ellipse(x + 0.5, top + 3, 1.6, 3.2, c)        # the ear
        p.put(x, top + 2, mix(c, (255, 255, 230), 0.4))
    p.outline()
    return p


def seeds(col):
    p = Pic()
    bag = (204, 180, 130, 255)
    p.rect(3, 5, 12, 14, bag)
    p.rect(5, 3, 10, 5, bag)
    p.rect(5, 4, 10, 4, (140, 100, 60, 255))             # the string
    c = rgb(col)
    for (x, y) in ((6, 9), (9, 8), (8, 11), (10, 11), (5, 12)):
        p.put(x, y, c)
    p.outline()
    return p


def sack(col):
    p = Pic()
    c = rgb(col)
    p.ellipse(8, 10, 6, 5, c)
    p.rect(6, 3, 10, 6, c)
    p.rect(6, 6, 10, 6, (150, 120, 80, 255))
    p.outline()
    return p


def boot(col):
    p = Pic()
    c = rgb(col)
    p.rect(4, 2, 8, 11, c)
    p.rect(4, 10, 13, 13, c)
    p.rect(4, 13, 13, 13, mix(c, (0, 0, 0), 0.4))
    p.put(6, 5, mix(c, (0, 0, 0), 0.35)); p.put(6, 8, mix(c, (0, 0, 0), 0.35))
    p.outline()
    return p


def stick(col):
    p = Pic()
    c = rgb(col)
    for i in range(11):
        p.rect(2 + i, 12 - i, 3 + i, 13 - i, c)
    p.put(7, 6, c); p.put(6, 5, c)                      # a knot
    p.outline()
    return p


def weed(col):
    p = Pic()
    c = rgb(col)
    for x0, sway in ((4, 1), (8, -1), (11, 1)):
        for y in range(2, 15):
            p.put(x0 + (sway if (y // 3) % 2 else 0), y, mix(c, (140, 200, 120), (14 - y) / 30.0))
    p.outline()
    return p


def coin(col):
    p = Pic()
    c = rgb(col)
    p.ellipse(8, 8, 6, 6, c)
    p.ellipse(8, 8, 4, 4, mix(c, (255, 250, 200), 0.35))
    p.rect(7, 5, 8, 10, mix(c, (120, 80, 10), 0.4))
    p.outline()
    return p


def pelt(col):
    """A stretched hide: a body, four legs, a tail (the wolves)."""
    p = Pic()
    c = rgb(col)
    p.ellipse(8, 8, 4.5, 5.5, c)
    for x, y in ((3, 3), (12, 3), (3, 12), (12, 12)):        # the legs, splayed
        p.rect(x - 1, y - 1, x + 1, y + 1, c)
    p.rect(4, 4, 5, 5, c); p.rect(10, 4, 11, 5, c); p.rect(4, 10, 5, 11, c); p.rect(10, 10, 11, 11, c)
    p.rect(7, 13, 8, 15, mix(c, (0, 0, 0), 0.2))              # the tail
    p.ellipse(8, 8, 2.5, 3.5, mix(c, (230, 225, 210), 0.35))  # the paler belly
    p.outline()
    return p


def meat(col, roasted=False):
    """A cut of meat on the bone."""
    p = Pic()
    c = rgb(col)
    bone = (236, 230, 212, 255)
    p.rect(11, 3, 12, 6, bone); p.put(10, 2, bone); p.put(13, 2, bone)   # the bone's end
    p.ellipse(7, 9.5, 5.5, 4.5, c)
    p.ellipse(6, 9, 3.0, 2.0, mix(c, (255, 255, 255), 0.18 if roasted else 0.3))
    if roasted:
        for x in (4, 7, 10):                                  # grill marks
            p.rect(x, 7, x, 12, (70, 38, 18, 255))
    p.outline()
    return p


def serpent_head(col):
    """The sea serpent's head from the side: fins behind, a pale jaw of teeth."""
    p = Pic()
    c = rgb(col)
    fin, jaw, tooth = (196, 160, 96, 255), (206, 176, 128, 255), (244, 240, 226, 255)
    for i in range(5):                                        # the frill, fanned behind
        p.rect(1 + i, 2 + i, 2 + i, 12 - i, fin)
    for y in (3, 6, 9):
        p.rect(1, y, 5, y, mix(fin, (90, 60, 30), 0.35))      # its spines
    p.ellipse(8, 6.5, 4.0, 3.6, c)                            # the skull
    p.rect(8, 5, 14, 8, c)                                    # the snout
    p.rect(9, 4, 13, 4, mix(c, (255, 255, 255), 0.18))
    p.rect(7, 11, 13, 12, jaw)                                # the jaw, hanging open
    p.rect(6, 9, 8, 11, mix(c, (0, 0, 0), 0.25))
    for x in (9, 11, 13):
        p.put(x, 9, tooth); p.put(x, 10, tooth)
    p.rect(8, 5, 9, 6, (150, 226, 255, 255)); p.put(9, 6, (12, 20, 40, 255))   # the eye, lit
    p.outline()
    return p


def serpent_meat(col):
    """A thick steak of it: skin round the edge, pale rings, one bone in the middle."""
    p = Pic()
    c = rgb(col)
    p.ellipse(8, 8, 6.5, 5.5, (120, 34, 44, 255))             # the skin
    p.ellipse(8, 8, 5.4, 4.4, c)
    p.ellipse(8, 8, 3.6, 2.8, mix(c, (255, 255, 255), 0.35))
    p.ellipse(8, 8, 2.4, 1.7, mix(c, (255, 255, 255), 0.1))
    p.rect(7, 7, 8, 8, (240, 234, 216, 255))
    p.outline()
    return p


def bone(col):
    p = Pic()
    c = rgb(col)
    for i in range(9):
        p.rect(4 + i, 11 - i, 5 + i, 12 - i, c)
    for x, y in ((2, 12), (4, 14), (11, 2), (13, 4)):        # the knobs at each end
        p.ellipse(x + 0.5, y + 0.5, 1.6, 1.6, c)
    p.outline()
    return p


def plain(col):
    p = Pic()
    p.ellipse(8, 8, 5, 5, rgb(col))
    p.outline()
    return p


def picture(it):
    """Which picture an item gets (by what it is)."""
    n, col = it["name"], it.get("color", [0.7, 0.7, 0.7])
    value = it.get("value", 1)
    if n == "wolf_pelt": return pelt(col)
    if n == "wolf_meat": return meat(col)
    if n == "roasted_wolf_meat": return meat(col, roasted=True)
    if n == "bone": return bone(col)
    if n == "serpent_meat": return serpent_meat(col)
    if n == "serpent_head": return serpent_head(col)
    if n.startswith("roasted_"):
        return fish(col, roasted=True, big=value >= 30)
    if "roasts_to" in it:
        return fish(col, big=value >= 20)
    if n in ("broth", "simple_fish_stew", "fish_vegetable_stew", "hearty_stew", "vegetable_stew", "carrot_soup", "serpent_stew"):
        return bowl(col)
    if n == "bread": return loaf(col)
    if n == "berry_pie": return pie(col)
    if n == "potato": return potato(col)
    if n == "baked_potato": return potato(col, baked=True)
    if n == "carrot": return carrot(col)
    if n == "cabbage": return cabbage(col)
    if n == "berry": return berries(col)
    if n == "wheat": return wheat(col)
    if n.endswith("_seeds") or n == "seed_potato": return seeds(col)
    if n == "flour": return sack(col)
    if n == "old_boot": return boot(col)
    if n == "driftwood": return stick(col)
    if n == "seaweed": return weed(col)
    if n == "coin": return coin(col)
    return plain(col)


def main():
    items = tomllib.load(open(ITEMS, "rb"))["item"]
    todo = [it for it in items if not it.get("held_model") and "gear" not in it and "worn" not in it]
    rows = (len(todo) + COLS - 1) // COLS
    cell = P * SCALE
    sheet = Image.new("RGBA", (COLS * cell, rows * cell), (0, 0, 0, 0))
    names = []
    for i, it in enumerate(todo):
        sheet.paste(picture(it).image(), ((i % COLS) * cell, (i // COLS) * cell))
        names.append(it["name"])
    os.makedirs(os.path.dirname(OUT_PNG), exist_ok=True)
    sheet.save(OUT_PNG)
    with open(OUT_TOML, "w") as f:
        f.write("# Made by tools/gen_item_icons.py: which cell of item_icons.png is each item's\n")
        f.write("# icon (64-pixel cells, %d to a row, left to right then down). Run it again\n" % COLS)
        f.write("# rather than editing this.\n")
        f.write("cell = %d\ncols = %d\n\n[icons]\n" % (cell, COLS))
        for i, n in enumerate(names):
            f.write('%s = %d\n' % (n, i))
    print("%d icons -> %s" % (len(names), OUT_PNG))


if __name__ == "__main__":
    main()
