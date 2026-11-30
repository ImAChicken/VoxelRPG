#!/usr/bin/env python3
"""Make the controller button pictures. Run from the repo root:

    python3 tools/gen_pad_glyphs.py

Three sheets, one per style (Settings > Controls > Button pictures):
  data/ui/pad_glyphs.png       positions (below)
  data/ui/pad_glyphs_xbox.png  Xbox style: coloured A B X Y, LB RB LT RT
  data/ui/pad_glyphs_ps.png    PlayStation style: cross, circle, square,
                               triangle, L1 R1 L2 R2
Letters and plain shapes only (no logos). The D-pad is the same cross in
all three.

Positions style: each picture shows WHERE the button is, not its letter, so
it reads the same on an Xbox, PlayStation or Switch pad. The four face
buttons are a diamond of dots with the one meant filled in; the D-pad a
cross with one arm filled; the shoulders the two bumpers and triggers
with one filled; the sticks two circles; Select / Guide / Start three
small shapes in the middle.

One CELL x CELL square per picture, in a row of COLS, in pad::Button
order (input/PadLayout.h), then the two sticks to move and look.
ui/PadGlyphs.h reads it; replace the PNG with drawn art any time (same
cells, same order).
"""
from PIL import Image, ImageDraw, ImageFont

CELL, COLS, SS = 48, 8, 4                    # pixels per cell; supersampled 4x
ORDER = ["A", "B", "X", "Y", "LB", "RB", "Back", "Start", "Guide", "L3", "R3",
         "Up", "Right", "Down", "Left", "LT", "RT", "LStick", "RStick"]
ON = (255, 255, 255, 255)                    # the button meant
OFF = (150, 156, 168, 235)                   # the others, outlined
SHADOW = (20, 22, 28, 200)


def cell(name):
    S = CELL * SS
    im = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    w = max(2, S // 22)                      # outline width
    c = S / 2

    def shape(kind, box, meant, r=0):
        box = [round(v) for v in box]
        sh = [v + w for v in box]            # a soft drop shadow
        if kind == "ellipse":
            d.ellipse(sh, fill=SHADOW)
            d.ellipse(box, fill=ON if meant else None, outline=ON if meant else OFF, width=w)
        else:
            d.rounded_rectangle(sh, r, fill=SHADOW)
            d.rounded_rectangle(box, r, fill=ON if meant else None, outline=ON if meant else OFF, width=w)

    if name in ("A", "B", "X", "Y"):
        pos = {"Y": (0, -1), "B": (1, 0), "A": (0, 1), "X": (-1, 0)}
        rr, off = S * 0.15, S * 0.29
        for k, (dx, dy) in pos.items():
            x, y = c + dx * off, c + dy * off
            shape("ellipse", (x - rr, y - rr, x + rr, y + rr), k == name)
    elif name in ("Up", "Right", "Down", "Left"):
        arm, half = S * 0.30, S * 0.12
        arms = {"Up": (c - half, c - half - arm, c + half, c - half), "Down": (c - half, c + half, c + half, c + half + arm),
                "Left": (c - half - arm, c - half, c - half, c + half), "Right": (c + half, c - half, c + half + arm, c + half)}
        shape("rect", (c - half, c - half, c + half, c + half), False, 2)
        for k, box in arms.items():
            shape("rect", box, k == name, S * 0.04)
    elif name in ("LB", "RB", "LT", "RT"):
        # the pad's top edge: a trigger (tall) behind each bumper (wide)
        for side, sx in (("L", 0), ("R", 1)):
            x0 = S * 0.08 if sx == 0 else S * 0.56
            shape("rect", (x0 + S * 0.06, S * 0.14, x0 + S * 0.30, S * 0.48), name == side + "T", S * 0.07)
            shape("rect", (x0, S * 0.56, x0 + S * 0.36, S * 0.74), name == side + "B", S * 0.08)
    elif name in ("L3", "R3", "LStick", "RStick"):
        for side, x in (("L", c - S * 0.22), ("R", c + S * 0.22)):
            meant = name.startswith(side)
            rr = S * 0.18
            shape("ellipse", (x - rr, c - rr, x + rr, c + rr), meant and name.endswith("3"))
            if meant and name.endswith("Stick"):     # a stick moved: arrows all round
                d.ellipse((x - rr, c - rr, x + rr, c + rr), outline=ON, width=w)
                for dx, dy in ((0, -1), (1, 0), (0, 1), (-1, 0)):
                    tip = (x + dx * rr * 1.75, c + dy * rr * 1.75)
                    base = (x + dx * rr * 1.25, c + dy * rr * 1.25)
                    px, py = -dy * rr * 0.35, dx * rr * 0.35
                    d.polygon([tip, (base[0] + px, base[1] + py), (base[0] - px, base[1] - py)], fill=ON)
            if meant and name.endswith("3"):          # pressed in: a dot
                d.ellipse((x - rr * 0.35, c - rr * 0.35, x + rr * 0.35, c + rr * 0.35), fill=(60, 64, 74, 255))
    elif name in ("Back", "Start", "Guide"):
        pw, ph = S * 0.22, S * 0.14
        shape("rect", (c - S * 0.40, c - ph / 2, c - S * 0.40 + pw, c + ph / 2), name == "Back", ph / 2)
        shape("rect", (c + S * 0.40 - pw, c - ph / 2, c + S * 0.40, c + ph / 2), name == "Start", ph / 2)
        rr = S * 0.10
        shape("ellipse", (c - rr, c - rr, c + rr, c + rr), name == "Guide")
    return im.resize((CELL, CELL), Image.LANCZOS)


def font(px):
    for name in ("DejaVuSans-Bold.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
                 "arialbd.ttf", "C:/Windows/Fonts/arialbd.ttf"):
        try:
            return ImageFont.truetype(name, px)
        except OSError:
            pass
    return ImageFont.load_default()


DARK = (34, 36, 44, 255)
XBOX_FACE = {"A": (96, 184, 70), "B": (214, 64, 58), "X": (54, 124, 222), "Y": (236, 190, 48)}
PS_FACE = {"A": "cross", "B": "circle", "X": "square", "Y": "triangle"}
PS_COLOUR = {"cross": (124, 170, 236), "circle": (236, 96, 100), "square": (226, 130, 200), "triangle": (90, 200, 170)}
SHOULDERS = {"xbox": {"LB": "LB", "RB": "RB", "LT": "LT", "RT": "RT"},
             "ps": {"LB": "L1", "RB": "R1", "LT": "L2", "RT": "R2"}}


def styled(name, style):
    """An Xbox or PlayStation picture, or None: drawn like the positions
    style (the D-pad)"""
    S = CELL * SS
    im = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    c = S / 2
    w = max(2, S // 20)

    def text(t, size, colour=(255, 255, 255, 255), dy=0.0):
        f = font(int(size))
        b = d.textbbox((0, 0), t, font=f)
        d.text((c - (b[0] + b[2]) / 2, c - (b[1] + b[3]) / 2 + dy), t, font=f, fill=colour)

    def disc(fill, outline=None, r=0.40):
        rr = S * r
        d.ellipse((c - rr + w, c - rr + w, c + rr + w, c + rr + w), fill=SHADOW)
        d.ellipse((c - rr, c - rr, c + rr, c + rr), fill=fill, outline=outline, width=w)

    def pill(t, size=0.36):
        box = (S * 0.06, S * 0.22, S * 0.94, S * 0.78)
        d.rounded_rectangle([v + w for v in box], S * 0.16, fill=SHADOW)
        d.rounded_rectangle(box, S * 0.16, fill=DARK, outline=(235, 235, 240, 255), width=w)
        text(t, S * size)

    if name in ("A", "B", "X", "Y"):
        if style == "xbox":
            col = XBOX_FACE[name]
            disc(col + (255,))
            text(name, S * 0.50, DARK)
        else:
            sym = PS_FACE[name]
            col = PS_COLOUR[sym] + (255,)
            disc(DARK, (235, 235, 240, 255))
            r = S * 0.17
            lw = max(3, S // 13)
            if sym == "cross":
                d.line((c - r, c - r, c + r, c + r), fill=col, width=lw)
                d.line((c - r, c + r, c + r, c - r), fill=col, width=lw)
            elif sym == "circle":
                d.ellipse((c - r, c - r, c + r, c + r), outline=col, width=lw)
            elif sym == "square":
                d.rectangle((c - r * 0.9, c - r * 0.9, c + r * 0.9, c + r * 0.9), outline=col, width=lw)
            else:
                h = r * 1.15
                d.polygon([(c, c - h), (c + h, c + h * 0.75), (c - h, c + h * 0.75)], outline=col, width=lw)
        return im.resize((CELL, CELL), Image.LANCZOS)
    if name in ("LB", "RB", "LT", "RT"):
        pill(SHOULDERS[style][name], 0.40)
        return im.resize((CELL, CELL), Image.LANCZOS)
    if name in ("L3", "R3", "LStick", "RStick"):
        side = name[0]
        disc(DARK, (235, 235, 240, 255), 0.30)
        if name.endswith("Stick"):          # moved: arrows all round
            rr = S * 0.30
            for dx, dy in ((0, -1), (1, 0), (0, 1), (-1, 0)):
                tip = (c + dx * rr * 1.55, c + dy * rr * 1.55)
                base = (c + dx * rr * 1.15, c + dy * rr * 1.15)
                px, py = -dy * rr * 0.30, dx * rr * 0.30
                d.polygon([tip, (base[0] + px, base[1] + py), (base[0] - px, base[1] - py)], fill=(255, 255, 255, 255))
            text(side, S * 0.30)
        else:                               # pressed in
            text((side + "S") if style == "xbox" else (side + "3"), S * 0.26)
        return im.resize((CELL, CELL), Image.LANCZOS)
    if name in ("Back", "Start", "Guide"):
        if name == "Guide":
            disc(DARK, (235, 235, 240, 255), 0.30)
            text("\u2302", S * 0.30)        # a house: home
        else:
            label = {"xbox": {"Back": "VIEW", "Start": "MENU"}, "ps": {"Back": "CREATE", "Start": "OPTIONS"}}[style][name]
            pill(label, 0.15 if len(label) > 6 else 0.18 if len(label) > 4 else 0.24)
        return im.resize((CELL, CELL), Image.LANCZOS)
    return None


if __name__ == "__main__":
    rows = (len(ORDER) + COLS - 1) // COLS
    for style, path in (("positions", "data/ui/pad_glyphs.png"), ("xbox", "data/ui/pad_glyphs_xbox.png"),
                        ("ps", "data/ui/pad_glyphs_ps.png")):
        sheet = Image.new("RGBA", (COLS * CELL, rows * CELL), (0, 0, 0, 0))
        for i, n in enumerate(ORDER):
            im = (styled(n, style) if style != "positions" else None) or cell(n)
            sheet.paste(im, ((i % COLS) * CELL, (i // COLS) * CELL))
        sheet.save(path)
        print(path, sheet.size, len(ORDER), "pictures")
