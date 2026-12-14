#!/usr/bin/env python3
"""The Glimmer meadow's flowers (2026-12-13, Claude).

Draws the two glowing flowers of Vertical Slice 2's Glimmer meadow
(blocks.toml glimmer_bloom, glimmer_bell) as sprite pictures into each
resource pack's atlas (the same free tiles in every pack) and adds their
face_map entries. Drawn here from scratch, pixel by pixel. Run from the
repo root; running it again redraws and rewrites its own entries (they sit
between the "glimmer (tools/gen_glimmer_textures.py)" markers).
"""
import tomllib
from PIL import Image

PACKS = ["jrpg", "default", "darktest"]
ROOT = "data/resourcepacks"
BEGIN = "# ── glimmer (tools/gen_glimmer_textures.py) ──"
END = "# ── end of glimmer ──"


def used_tiles(cfg_text):
    cfg = tomllib.loads(cfg_text)
    used = set()
    for f in cfg.get("face_map", []):
        sw, sh = f.get("span", [1, 1])
        for k in ("top", "side", "bottom"):
            if k in f:
                x, y = f[k]
                for dx in range(sw):
                    for dy in range(sh):
                        used.add((x + dx, y + dy))
    return used


def strip_section(text):
    if BEGIN in text:
        a = text.index(BEGIN)
        b = text.index(END, a) + len(END)
        text = text[:a].rstrip() + "\n" + text[b:].lstrip("\n")
    return text


def put(img, x, y, c):
    if 0 <= x < 16 and 0 <= y < 16:
        img.putpixel((x, y), c)


STEM = [(52, 120, 72, 255), (66, 140, 84, 255)]


def bloom():
    """A teal bloom: a thin stem, two leaves, a round head of petals round a pale heart."""
    img = Image.new("RGBA", (16, 16), (0, 0, 0, 0))
    for y in range(7, 16):
        put(img, 8, y, STEM[y % 2])
    for (x, y) in ((6, 12), (7, 12), (5, 11), (9, 10), (10, 10), (11, 9)):
        put(img, x, y, STEM[1])
    petal = [(48, 210, 190, 255), (96, 240, 214, 255), (30, 170, 160, 255)]
    for dy in range(-3, 4):
        for dx in range(-3, 4):
            d = dx * dx + dy * dy
            if d <= 10:
                put(img, 8 + dx, 4 + dy, petal[(dx + dy) % 3] if d > 2 else (230, 255, 246, 255))
    return img


def bell():
    """A violet bell: a stem arching over, a bell hanging from it, its mouth lighter."""
    img = Image.new("RGBA", (16, 16), (0, 0, 0, 0))
    for y in range(6, 16):
        put(img, 7 if y > 9 else 8, y, STEM[y % 2])
    for (x, y) in ((8, 5), (9, 4), (10, 4), (11, 5)):
        put(img, x, y, STEM[0])
    for (x, y) in ((5, 12), (6, 12), (8, 11), (9, 11), (10, 12)):
        put(img, x, y, STEM[1])
    body = [(150, 96, 230, 255), (176, 128, 250, 255), (120, 70, 200, 255)]
    for y in range(6, 11):
        half = 1 + (y - 6) // 2
        for x in range(11 - half, 12 + half):
            put(img, x, y, body[(x + y) % 3])
    for x in range(8, 15):
        put(img, x, 11, (214, 186, 255, 255))
    put(img, 11, 12, (250, 236, 255, 255))
    return img


def main():
    cfgs = {p: strip_section(open(f"{ROOT}/{p}/atlas_config.toml").read()) for p in PACKS}
    used = set()
    for p in PACKS:
        used |= used_tiles(cfgs[p])
    free = [(x, y) for y in range(16) for x in range(16) if (x, y) not in used and y < 15]
    if len(free) < 2:
        raise SystemExit("out of free atlas tiles")
    faces = [("glimmer_bloom", free[0], bloom()), ("glimmer_bell", free[1], bell())]
    for p in PACKS:
        atlas = Image.open(f"{ROOT}/{p}/atlas.png").convert("RGBA")
        for name, (x, y), img in faces:
            atlas.paste(Image.new("RGBA", (16, 16), (0, 0, 0, 0)), (x * 16, y * 16))
            atlas.paste(img, (x * 16, y * 16))
        atlas.save(f"{ROOT}/{p}/atlas.png")
        lines = [BEGIN]
        for name, (x, y), _ in faces:
            lines += ["[[face_map]]", f'name    = "{name}"', f"top     = [{x}, {y}]", f"side    = [{x}, {y}]", f"bottom  = [{x}, {y}]", ""]
        lines.append(END)
        open(f"{ROOT}/{p}/atlas_config.toml", "w").write(cfgs[p].rstrip() + "\n\n" + "\n".join(lines) + "\n")
    print("glimmer flowers at", ", ".join(f"{n} {t}" for n, t, _ in faces))


if __name__ == "__main__":
    main()
