#!/usr/bin/env python3
"""Make the painted eye styles from the eye mock-up sheets (art/eye_sheets/).

    python3 tools/import_eye_sheets.py            # writes the face atlases
    python3 tools/import_eye_sheets.py --preview  # also art/eye_sheets/preview.png

Eddie (2026-11-30): "I had another agent mock up some eyes. I want to use
these for the characters. We need to filter duplicate designs and make it
so we can select a custom eye color and makeup color."

The sheets repeat each design in several colours (and often as a left and
right pair); DESIGNS below is the one copy of each that's kept (picked by
hand from the 566 eyes on the 20 sheets). Each is split into three layers:

    shape    the line work, whites, highlights and soft greys (as painted)
    iris     the coloured part inside the eye, as a brightness map
             (grey 127 = the eye colour itself): FaceComposer tints it
    makeup   colour outside the eye: lids, blush, hearts, stars, sparkles,
             also a brightness map: tinted with the makeup colour

and written as new rows at the end of the face atlases of every pack
(<pack>/characters/face_eyes.png, face_iris.png, face_brows.png and the
new face_makeup.png), after the hand-painted styles, which aren't touched.
Run it again after changing DESIGNS: it rebuilds those rows (it remembers
how many hand-painted rows there are: HAND_ROWS).

Each row: open, surprised, closed, happy x (picture-left eye, picture-right
eye). The sheets' eye is mirrored for the other side. Closed and happy are
drawn lashes (the sheets have no closed version of most designs); the
makeup stays (eyeshadow shows on a closed eye).
"""
import math, os, sys
import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage as nd

SRC = "art/eye_sheets"
PACKS = ["data/resourcepacks/default/characters", "data/resourcepacks/jrpg/characters"]
R = 80                      # a face cell (character/FaceComposer.h)
HAND_ROWS = 19              # the hand-painted styles before these (look::EYES)
EYE_W, EYE_H = 30, 30       # the most an eye takes in a cell (pixels)
CX, CY = 21.5, 38.0         # where the picture-left eye's middle sits in its cell

# name, sheet, box on the sheet (x0 y0 x1 y1), brows: "anime" (the Anime
# style's brows, in the hair colour) or "" (the design has its own, or none),
# and optionally how to find the eye in it ("opaque": see split)
DESIGNS = [
    ("Bold Round",       "sheet01", (15, 86, 121, 185),    "anime"),
    ("Bold Lidded",      "sheet01", (766, 99, 853, 184),   "anime"),
    ("Bold Sharp",       "sheet01", (864, 94, 957, 186),   "anime"),
    ("Bold Glare",       "sheet01", (771, 216, 856, 304),  ""),
    ("Tilted",           "sheet02", (15, 103, 103, 179),   ""),
    ("Almond",           "sheet03", (36, 13, 204, 116),    "anime"),
    ("Almond Lidded",    "sheet03", (466, 18, 622, 115),   "anime"),
    ("Wide Ring",        "sheet03", (876, 7, 1014, 125),   "anime"),
    ("Classic Lash",     "sheet04", (53, 28, 242, 147),    ""),
    ("Narrow",           "sheet04", (311, 40, 487, 143),   ""),
    ("Glare",            "sheet04", (568, 30, 728, 147),   ""),
    ("Wide Round",       "sheet04", (805, 16, 971, 154),   ""),
    ("Sparkle",          "sheet05", (246, 12, 406, 125),   ""),
    ("Sparkle Hearts",   "sheet05", (36, 12, 197, 125),    ""),
    ("Sleepy Blush",     "sheet05", (226, 260, 311, 338),  ""),
    ("Star",             "sheet05", (18, 473, 99, 564),    ""),
    ("Dotty",            "sheet05", (227, 599, 310, 686),  ""),
    ("Chibi Gem",        "sheet06", (779, 126, 884, 279),  ""),
    ("Chibi Lidded",     "sheet06", (523, 136, 637, 273),  ""),
    ("Soft Gem",         "sheet07", (55, 27, 189, 136),    "", "opaque"),
    ("Soft Gem Blush",   "sheet07", (902, 38, 1021, 134),  "", "opaque"),
    ("Crystal",          "sheet08", (809, 15, 987, 149),   ""),
    ("Crystal Sparkle",  "sheet08", (41, 7, 243, 150),     ""),
    ("Crystal Gentle",   "sheet08", (310, 24, 496, 148),   ""),
    ("Crystal Blush",    "sheet08", (1065, 21, 1240, 150), ""),
    ("Heavy Lid",        "sheet09", (64, 36, 296, 169),    "anime"),
    ("Drowsy",           "sheet10", (21, 32, 105, 102),    ""),
    ("Soft Sleepy",      "sheet11", (24, 97, 121, 191),    ""),
    ("Lash Lid",         "sheet12", (29, 44, 190, 162),    "anime"),
    ("Shadow",           "sheet13", (29, 27, 244, 162),    ""),
    ("Shadow Wide",      "sheet13", (35, 520, 230, 672),   ""),
    ("Spiky",            "sheet14", (31, 194, 282, 346),   ""),
    ("Edge",             "sheet15", (44, 136, 279, 254),   ""),
    ("Edge Round",       "sheet15", (380, 120, 596, 261),  ""),
    ("Edge Slant",       "sheet15", (973, 125, 1211, 252), ""),
    ("Cat",              "sheet17", (26, 104, 203, 201),   "anime"),
    ("Cat Hooded",       "sheet17", (26, 225, 199, 309),   ""),
    ("Cat Round",        "sheet17", (25, 443, 197, 550),   "anime"),
    ("Cat Lidded",       "sheet18", (35, 24, 250, 138),    "anime"),
    ("Cat Slant",        "sheet18", (296, 18, 491, 137),   "anime"),
    ("Cat Wide",         "sheet18", (39, 154, 246, 292),   "anime"),
    ("Cat Capped",       "sheet19", (14, 34, 111, 124),    ""),
    ("Dragon",           "sheet20", (59, 37, 304, 166),    ""),
    ("Dragon Wide",      "sheet20", (70, 180, 275, 344),   ""),
    ("Dragon Glare",     "sheet20", (40, 352, 291, 504),   ""),
]


# ── One eye, split into layers (full size) ────────────────
def split(rgb, mode=""):
    """rgb: HxWx3 floats of a crop. Returns (shape RGBA, iris RGBA, makeup RGBA), floats 0..255.
    mode "opaque": find the eye by its whole shape, not its line work (see below)."""
    H, W, _ = rgb.shape
    mx, mn = rgb.max(2), rgb.min(2)
    sat = (mx - mn) / (mx + 1e-3)
    whiteness = 765.0 - rgb.sum(2)                      # 0 = the page
    ink = whiteness > 70
    # specks of the sheet's grid (dashed lines between cells): thin,
    # small pieces standing apart: back to the page
    lab, n = nd.label(whiteness > 25)
    for i, sl in enumerate(nd.find_objects(lab)):
        h, w = sl[0].stop - sl[0].start, sl[1].stop - sl[1].start
        if (min(h, w) <= 4 and (lab[sl] == i + 1).sum() < 80) or (lab[sl] == i + 1).sum() < 6:
            rgb = rgb.copy(); rgb[sl][lab[sl] == i + 1] = 255.0
    whiteness = 765.0 - rgb.sum(2)
    mx, mn = rgb.max(2), rgb.min(2)
    sat = (mx - mn) / (mx + 1e-3)
    ink = whiteness > 70
    # the page: near-white reached from the edge, not through the eye's
    # outline (closed up a little so the whites inside don't leak out)
    r = max(2, int(round(min(H, W) * 0.035)))
    barrier = nd.binary_closing(ink, structure=np.ones((3, 3)), iterations=r)
    barrier = nd.binary_fill_holes(barrier)
    page = ~barrier
    alpha = np.where(page, np.clip((whiteness - 25.0) / 70.0, 0, 1), 1.0)
    dark = mx < 75
    colored = (sat > 0.16) & (mx >= 75) & (alpha > 0.05) & ~((mn > 205))
    # the eye itself. Most: the line work (every dark piece at least a
    # sixth the size of the biggest). opaque: the biggest connected opaque
    # shape (for eyes outlined in a mid colour, under a dark lid). Its
    # upper lash line: the row with the most dark in its upper part
    if mode == "opaque":
        lab, n = nd.label(alpha > 0.5)
        darkish = rgb.mean(2) < 110
    else:
        lab, n = nd.label(dark & (alpha > 0.5))
        darkish = dark
    if n:
        sizes = np.asarray(nd.sum(np.ones_like(lab), lab, range(1, n + 1)))
        if mode == "opaque":
            main = lab == 1 + int(np.argmax(sizes))
        else:
            main = np.isin(lab, 1 + np.nonzero(sizes >= sizes.max() / 6.0)[0])
        ys, xs = np.nonzero(main)
        ey0, ey1, ex0, ex1 = ys.min(), ys.max(), xs.min(), xs.max()
        rows = (darkish & main)[ey0:ey0 + max(1, int((ey1 - ey0) * 0.6))].sum(1)
        lash = ey0 + int(np.argmax(rows))
    else:
        ey0, ey1, ex0, ex1, lash = 0, H - 1, 0, W - 1, H // 3
        main = np.zeros((H, W), bool)
    # inside the outline (closed up a little, holes filled): where the
    # iris can be; small pieces anywhere else (hearts, sparkles) are makeup
    enclosed = nd.binary_fill_holes(nd.binary_closing(main, iterations=3))
    # colour: pieces outside the eye (blush, hearts, stars …): makeup;
    # inside it, above the lash line (lids): makeup; below it: the iris
    colored &= ~dark
    lab, n = nd.label(colored, structure=np.ones((3, 3)))
    iris = np.zeros((H, W), bool)
    makeup = np.zeros((H, W), bool)
    padx, pady = (ex1 - ex0) * 0.04, (ey1 - ey0) * 0.04
    below = np.repeat(np.arange(H)[:, None] > lash, W, axis=1)
    total = max(1, int(colored.sum()))
    for i, sl in enumerate(nd.find_objects(lab)):
        m = lab[sl] == i + 1
        ys, xs = np.nonzero(m)
        cy, cx = ys.mean() + sl[0].start, xs.mean() + sl[1].start
        inside = ex0 - padx <= cx <= ex1 + padx and ey0 - pady <= cy <= ey1 + pady
        if inside and m.sum() < 0.12 * total and not enclosed[int(cy), int(cx)]:
            inside = False                                # a heart, a sparkle beside the eye
        if not inside:
            makeup[sl] |= m
        else:
            iris[sl] |= m & below[sl]
            makeup[sl] |= m & ~below[sl]
    def bright(mask):
        out = np.zeros((H, W, 4), np.float32)
        if not mask.any():
            return out
        lum = rgb.mean(2)
        ref = np.median(lum[mask]) + 1e-3
        k = np.clip(lum / ref * 127.5, 0, 255)
        out[..., 0] = out[..., 1] = out[..., 2] = k
        out[..., 3] = np.where(mask, alpha * 255, 0)
        return out
    shape = np.zeros((H, W, 4), np.float32)
    keep = ~(iris | makeup)
    # the page's light fringe: as the nearest line's colour, not white
    shape[..., :3] = rgb
    shape[..., 3] = np.where(keep, alpha * 255, 0)
    return shape, bright(iris), bright(makeup), (ex0, ey0, ex1, ey1, lash)


def shrink(layer, size):
    """Premultiplied resize of an RGBA float layer to size (w, h)."""
    img = Image.fromarray(np.clip(layer, 0, 255).astype(np.uint8), "RGBA").convert("RGBa")
    return np.asarray(img.resize(size, Image.LANCZOS).convert("RGBA")).astype(np.float32)


def outer_right(shape):
    """Does the eye's outer corner (the lash flick) point right?"""
    a = shape[..., 3] > 128
    dark = a & (shape[..., :3].max(2) < 75)
    H, W = a.shape
    top = dark[: int(H * 0.55)]
    ys, xs = np.nonzero(top)
    if len(xs) == 0:
        return True
    return xs.mean() > W / 2


def place(layer, w, h, cell_w=R):
    """An eye layer (already w x h) into an 80 x 80 cell, centred at CX, CY."""
    out = np.zeros((R, R, 4), np.float32)
    x0, y0 = int(round(CX - w / 2)), int(round(CY - h / 2))
    out[y0:y0 + h, x0:x0 + w] = layer
    return out


def lashes(w, h, happy, color, thick=2.2):
    """A closed eye (a soft curve down) or a happy one (an arch), w x h box."""
    img = Image.new("RGBA", (w * 4, h * 4), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    pts = []
    for i in range(41):
        t = i / 40.0
        x = (0.08 + 0.84 * t) * w * 4
        bend = math.sin(t * math.pi) * h * 4 * 0.16
        y = h * 4 * 0.5 + (-bend if happy else bend * 0.7)
        pts.append((x, y))
    d.line(pts, fill=tuple(int(c) for c in color) + (255,), width=int(thick * 4), joint="curve")
    # the outer corner's flick (right end; mirrored with the eye)
    ex, ey = pts[-1]
    d.line([(ex, ey), (ex + w * 0.35, ey - h * (0.5 if not happy else 0.2))], fill=tuple(int(c) for c in color) + (255,), width=int(thick * 3))
    return np.asarray(img.resize((w, h), Image.LANCZOS)).astype(np.float32)


def build(preview=False):
    rows_shape, rows_iris, rows_make, rows_brow_src = [], [], [], []
    sheets = {}
    previews = []
    for name, sheet, box, brows, *opt in DESIGNS:
        if sheet not in sheets:
            sheets[sheet] = np.asarray(Image.open(f"{SRC}/{sheet}.jpg").convert("RGB")).astype(np.float32)
        x0, y0, x1, y1 = box
        crop = sheets[sheet][y0:y1, x0:x1]
        shape, iris, make, (ex0, ey0, ex1, ey1, lash) = split(crop, opt[0] if opt else "")
        # trim to what's there
        a = np.maximum.reduce([shape[..., 3], iris[..., 3], make[..., 3]]) > 8
        ys, xs = np.nonzero(a)
        t = (slice(ys.min(), ys.max() + 1), slice(xs.min(), xs.max() + 1))
        shape, iris, make = shape[t], iris[t], make[t]
        # the picture-left eye has its outer corner on the left
        if outer_right(shape):
            shape, iris, make = shape[:, ::-1], iris[:, ::-1], make[:, ::-1]
        H, W = shape.shape[:2]
        s = min(EYE_W / W, EYE_H / H)
        w, h = max(1, int(round(W * s))), max(1, int(round(H * s)))
        sh, ir, mk = shrink(shape, (w, h)), shrink(iris, (w, h)), shrink(make, (w, h))
        # the line colour (for the closed lashes): the darkest of the line work
        lines = shape[..., :3][shape[..., 3] > 200]
        lc = np.percentile(lines, 5, axis=0) if len(lines) else np.array([30, 25, 40])
        # surprised: the eye a little taller
        hs = min(R - 2, int(round(h * 1.12)))
        sh2, ir2, mk2 = shrink(shape, (w, hs)), shrink(iris, (w, hs)), shrink(make, (w, hs))
        cells_s, cells_i, cells_m = [], [], []
        ew = max(16, int(w * 0.9))
        closed = lashes(ew, 12, False, lc)
        happy = lashes(ew, 12, True, lc)
        for state in range(4):
            if state == 0:   L = (place(sh, w, h), place(ir, w, h), place(mk, w, h))
            elif state == 1: L = (place(sh2, w, hs), place(ir2, w, hs), place(mk2, w, hs))
            else:
                lash_img = closed if state == 2 else happy
                L = (place(lash_img, ew, 12), np.zeros((R, R, 4), np.float32), place(mk, w, h))
            for side in range(2):
                f = (lambda c: c) if side == 0 else (lambda c: c[:, ::-1])
                cells_s.append(f(L[0])); cells_i.append(f(L[1])); cells_m.append(f(L[2]))
        rows_shape.append(np.concatenate(cells_s, 1))
        rows_iris.append(np.concatenate(cells_i, 1))
        rows_make.append(np.concatenate(cells_m, 1))
        rows_brow_src.append(brows)
        if preview:
            previews.append((name,))
        print(f"  {HAND_ROWS + len(rows_shape) - 1:3d} {name:18s} {w}x{h}")
    n = len(rows_shape)
    for pack in PACKS:
        if not os.path.isdir(pack):
            continue
        def grow(fname, rows, blank_hand=False):
            path = f"{pack}/{fname}"
            if os.path.exists(path):
                old = np.asarray(Image.open(path).convert("RGBA")).astype(np.float32)
            else:
                old = np.zeros((HAND_ROWS * R, 8 * R, 4), np.float32)
            hand = old[: HAND_ROWS * R]
            if hand.shape[0] < HAND_ROWS * R:
                hand = np.concatenate([hand, np.zeros((HAND_ROWS * R - hand.shape[0], hand.shape[1], 4), np.float32)])
            if blank_hand:
                hand = np.zeros_like(hand)
            new = np.concatenate([hand] + [r[:, : hand.shape[1]] for r in rows], 0)
            Image.fromarray(np.clip(new, 0, 255).astype(np.uint8), "RGBA").save(path, optimize=True)
        grow("face_eyes.png", rows_shape)
        grow("face_iris.png", rows_iris)
        grow("face_makeup.png", rows_make)
        # brows: the Anime style's (row 4) for designs that want them
        bpath = f"{pack}/face_brows.png"
        b = np.asarray(Image.open(bpath).convert("RGBA")).astype(np.float32)
        hand = b[: HAND_ROWS * R]
        anime = hand[4 * R:5 * R]
        rows = [anime if s == "anime" else np.zeros_like(anime) for s in rows_brow_src]
        Image.fromarray(np.clip(np.concatenate([hand] + rows, 0), 0, 255).astype(np.uint8), "RGBA").save(bpath, optimize=True)
        print(f"{pack}: {HAND_ROWS} + {n} eye styles")
    # the names, for character/Appearance.h's look::EYES
    print("names: " + ", ".join(f'"{d[0]}"' for d in DESIGNS))
    if preview:
        write_preview(previews)


def write_preview(previews):
    """Every new style as the game draws it (both eyes, the Anime brows
    where it has them), in four eye / makeup colourings: preview.png."""
    pack = PACKS[0]
    eyes = np.asarray(Image.open(f"{pack}/face_eyes.png").convert("RGBA")).astype(np.float32)
    iris = np.asarray(Image.open(f"{pack}/face_iris.png").convert("RGBA")).astype(np.float32)
    make = np.asarray(Image.open(f"{pack}/face_makeup.png").convert("RGBA")).astype(np.float32)
    brow = np.asarray(Image.open(f"{pack}/face_brows.png").convert("RGBA")).astype(np.float32)
    skin = np.array([236, 200, 176], np.float32)
    hair = np.array([90, 64, 51], np.float32)
    tints = [((80, 150, 220), (228, 138, 166)), ((150, 90, 210), (232, 192, 112)),
             ((210, 60, 60), (90, 58, 88)), ((90, 180, 110), (127, 208, 192))]
    S, cols = 3, 3
    n = len(previews)
    cw, ch = 4 * 52 * S + 20, 34 * S + 22
    out = Image.new("RGB", (cols * cw, ((n + cols - 1) // cols) * ch), (40, 38, 46))
    d = ImageDraw.Draw(out)
    def over(c, L, tint=None):
        a = L[..., 3:4] / 255.0
        col = L[..., :3] if tint is None else np.clip(np.array(tint, np.float32) * (L[..., :1] / 127.5), 0, 255)
        return c * (1 - a) + col * a
    for k in range(n):
        row = HAND_ROWS + k
        ox, oy = (k % cols) * cw + 10, (k // cols) * ch + 16
        d.text((ox, oy - 14), f"{row}  {previews[k][0]}", fill=(235, 235, 240))
        for j, (ti, tm) in enumerate(tints):
            c = np.tile(skin, (R, R, 1))
            c = over(c, brow[row * R:(row + 1) * R, 0:R], hair)
            for side in range(2):
                cell = (slice(row * R, (row + 1) * R), slice(side * R, (side + 1) * R))
                c = over(c, eyes[cell]); c = over(c, make[cell], tm); c = over(c, iris[cell], ti)
            img = Image.fromarray(c.astype(np.uint8)).crop((2, 14, 78, 48)).resize((76 * S * 52 // 76, 34 * S), Image.NEAREST)
            out.paste(img, (ox + j * (52 * S + 4), oy))
    out.save(f"{SRC}/preview.png")
    print(f"{SRC}/preview.png")


if __name__ == "__main__":
    build(preview="--preview" in sys.argv)
