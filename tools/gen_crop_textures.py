#!/usr/bin/env python3
"""Crop stage pictures and their blocks (2026-11-28, Claude).

Reads data/registry/crops.toml and, for every crop stage, draws a sprite
picture into each resource pack's atlas (the same free tiles in every
pack), adds its face_map entry, and writes its block to blocks.toml.
Also wet farmland (a watered plot's soil: game/Farms.h). Run from the
repo root; running it again redraws and rewrites its own entries (they
sit between the "crops (tools/gen_crop_textures.py)" markers).

A stage taller than 3 voxels gets a picture two tiles tall (a stack of
a sprite block is one picture as tall as the stack, 3 voxels wide).
"""
import random
import re
import tomllib
from PIL import Image

PACKS = ["jrpg", "default", "darktest"]
ROOT = "data/resourcepacks"
BEGIN = "# ── crops (tools/gen_crop_textures.py) ──"
END = "# ── end of crops ──"
FIRST_ID = 149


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


# ── the pictures ─────────────────────────────────────────────
def px(img, x, y, c):
    if 0 <= x < img.width and 0 <= y < img.height:
        img.putpixel((x, y), c)


def leaf(r, g, b, k=0):
    return (max(0, min(255, r + k)), max(0, min(255, g + k)), max(0, min(255, b + k)), 255)


def draw_stage(crop, stage, w, h, rnd):
    """A w x h picture (bottom is the soil), transparent round it."""
    img = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    t = stage / 3.0                       # 0 sprout .. 1 ripe
    if crop == "wheat":
        stems = 5 + stage * 2
        top = int(h * (0.55 - 0.45 * t))
        for i in range(stems):
            x = 1 + int((w - 3) * (i + 0.5) / stems) + rnd.randint(-1, 1)
            col = leaf(150, 190, 70, rnd.randint(-15, 10)) if stage < 3 else leaf(210, 178, 80, rnd.randint(-20, 15))
            y0 = top + rnd.randint(0, max(1, h // 8))
            for y in range(y0, h):
                px(img, x + (1 if (y - y0) % 7 == 6 and stage > 1 else 0), y, col)
            if stage >= 2:   # the ear
                ear = leaf(222, 196, 96, rnd.randint(-15, 10)) if stage == 3 else leaf(170, 200, 90)
                for y in range(y0, y0 + max(3, h // 6)):
                    px(img, x, y, ear); px(img, x + 1, y, ear if (y % 2) else (0, 0, 0, 0))
    elif crop == "carrot":
        tufts = 4 + stage
        for i in range(tufts):
            cx = 1 + int((w - 2) * (i + 0.5) / tufts)
            hh = int(h * (0.35 + 0.55 * t)) + rnd.randint(-1, 1)
            for y in range(h - hh, h):
                col = leaf(80, 160, 60, rnd.randint(-20, 15))
                px(img, cx, y, col)
                if (y + i) % 2 == 0:
                    px(img, cx - 1, y, col); px(img, cx + 1, y - 1, col)
            if stage == 3:   # the orange shoulder at the soil
                for dx in (-1, 0, 1):
                    px(img, cx + dx, h - 1, (230, 120, 30, 255)); px(img, cx + dx, h - 2, (240, 140, 40, 255))
    elif crop == "potato":
        cx, base = w // 2, h
        rad = int(w * (0.18 + 0.3 * t))
        top = int(h * (0.6 - 0.5 * t))
        for y in range(top, base):
            span = int(rad * (0.5 + 0.5 * (y - top) / max(1, base - top)))
            for x in range(cx - span, cx + span + 1):
                if rnd.random() < 0.85:
                    px(img, x, y, leaf(70, 140, 55, rnd.randint(-25, 15)) if stage < 3 else leaf(110, 140, 60, rnd.randint(-25, 15)))
        if stage >= 2:   # flowers
            for _ in range(3 + stage * 2):
                px(img, rnd.randint(cx - rad, cx + rad), rnd.randint(top, top + (base - top) // 2), (235, 230, 245, 255))
    elif crop == "cabbage":
        cx = w // 2
        rad = int(w * (0.15 + 0.33 * t))
        cy = h - rad - 1
        for y in range(h):
            for x in range(w):
                d = ((x - cx) ** 2 + ((y - cy) * 1.2) ** 2) ** 0.5
                if d <= rad:
                    k = int(30 * (1 - d / max(1, rad)))
                    px(img, x, y, leaf(120, 185, 95, k + rnd.randint(-10, 10)))
                elif d <= rad + 2 and y > cy - 1 and stage > 0:
                    if rnd.random() < 0.7:
                        px(img, x, y, leaf(70, 140, 70, rnd.randint(-15, 10)))
        if stage == 0:
            for y in range(h - 4, h):
                px(img, cx, y, leaf(90, 170, 70))
    elif crop == "berries":
        cx = w // 2
        rad = int(w * (0.2 + 0.28 * t))
        top = int(h * (0.55 - 0.5 * t))
        for y in range(top, h):
            f = (y - top) / max(1, h - top)
            span = int(rad * (0.7 + 0.3 * (1 - abs(f - 0.5) * 2)))
            for x in range(cx - span, cx + span + 1):
                if rnd.random() < 0.8:
                    px(img, x, y, leaf(45, 110, 50, rnd.randint(-15, 15)))
        if stage == 3:
            for _ in range(10):
                x, y = rnd.randint(cx - rad, cx + rad), rnd.randint(top + 1, h - 2)
                if img.getpixel((x, y))[3]:
                    px(img, x, y, (190, 30, 50, 255)); px(img, x + 1, y, (220, 50, 70, 255))
        elif stage == 2:
            for _ in range(6):
                x, y = rnd.randint(cx - rad, cx + rad), rnd.randint(top + 1, h - 2)
                if img.getpixel((x, y))[3]:
                    px(img, x, y, (240, 240, 230, 255))
    # sprouts of every crop: a little green to start
    if stage == 0 and crop not in ("cabbage",):
        for x in range(w // 2 - 1, w // 2 + 2):
            px(img, x, h - 1, leaf(110, 180, 70))
    return img


def main():
    crops = tomllib.load(open("data/registry/crops.toml", "rb"))["crop"]
    cfgs = {p: strip_section(open(f"{ROOT}/{p}/atlas_config.toml").read()) for p in PACKS}
    used = set()
    for p in PACKS:
        used |= used_tiles(cfgs[p])
    free = [(x, y) for y in range(16) for x in range(16) if (x, y) not in used and y < 15]

    def take(tall):
        for i, (x, y) in enumerate(free):
            if not tall:
                free.pop(i)
                return (x, y)
            if (x, y + 1) in free:
                free.pop(i)
                free.remove((x, y + 1))
                return (x, y)
        raise SystemExit("out of free atlas tiles")

    # what goes where (the same in every pack)
    blocks, faces = [], []
    next_id = FIRST_ID
    wet_top, wet_side = take(False), take(False)
    blocks.append(dict(id=next_id, name="farmland_wet"))
    faces.append(dict(name="farmland_wet", top=wet_top, side=wet_side, bottom=(0, 1), span=None, wet=True))
    next_id += 1
    for c in crops:
        for s, (name, hgt) in enumerate(zip(c["stages"], c["heights"])):
            tall = hgt >= 4
            at = take(tall)
            width = 3 if hgt >= 2 else 1
            blocks.append(dict(id=next_id, name=name, crop=c["id"], stage=s, width=width))
            faces.append(dict(name=name, top=at, side=at, bottom=at, span=(1, 2) if tall else None,
                              crop=c["id"], stage=s, tall=tall))
            next_id += 1

    for p in PACKS:
        atlas = Image.open(f"{ROOT}/{p}/atlas.png").convert("RGBA")
        for f in faces:
            if f.get("wet"):
                # the watered soil: farmland's own tiles, darker
                for src, dst in (((3, 1), f["top"]), ((3, 1), f["side"])):
                    tile = atlas.crop((src[0] * 16, src[1] * 16, src[0] * 16 + 16, src[1] * 16 + 16))
                    px_ = tile.load()
                    for y in range(16):
                        for x in range(16):
                            r, g, b, a = px_[x, y]
                            px_[x, y] = (int(r * 0.62), int(g * 0.58), int(b * 0.6), a)
                    atlas.paste(tile, (dst[0] * 16, dst[1] * 16))
                continue
            h = 32 if f["tall"] else 16
            rnd = random.Random(hash((f["crop"], f["stage"])) & 0xffff)
            rnd.seed(f"{f['crop']}{f['stage']}")
            img = draw_stage(f["crop"], f["stage"], 16, h, rnd)
            x, y = f["top"]
            atlas.paste(Image.new("RGBA", (16, h), (0, 0, 0, 0)), (x * 16, y * 16))
            atlas.paste(img, (x * 16, y * 16))
        atlas.save(f"{ROOT}/{p}/atlas.png")
        lines = [BEGIN]
        for f in faces:
            lines.append("[[face_map]]")
            lines.append(f'name    = "{f["name"]}"')
            lines.append(f'top     = [{f["top"][0]}, {f["top"][1]}]')
            lines.append(f'side    = [{f["side"][0]}, {f["side"][1]}]')
            lines.append(f'bottom  = [{f["bottom"][0]}, {f["bottom"][1]}]')
            if f.get("span"):
                lines.append(f'span    = [{f["span"][0]}, {f["span"][1]}]')
            lines.append("")
        lines.append(END)
        open(f"{ROOT}/{p}/atlas_config.toml", "w").write(cfgs[p].rstrip() + "\n\n" + "\n".join(lines) + "\n")

    bt = strip_section(open("data/registry/blocks.toml").read())
    out = [BEGIN, "# Wet farmland: a watered plot's soil (game/Farms.h); crop stages: the plants",
           "# in farm plots, sprout to ripe (crops.toml). Written by tools/gen_crop_textures.py.", ""]
    for b in blocks:
        out.append("[[block]]")
        out.append(f"id = {b['id']}")
        out.append(f'name = "{b["name"]}"')
        if b["name"] == "farmland_wet":
            out += ['material = "dirt"', "hardness = 2", 'opacity = "full"', 'flags = ["solid", "destructible"]',
                    "on_destroy = 4", "color = [0.33, 0.21, 0.10]"]
        else:
            out += ['material = "organic"', "hardness = 0", 'opacity = "none"', 'flags = ["destructible"]',
                    "on_destroy = 0", "color = [0.45, 0.62, 0.25]", 'render = "sprite"', f"sprite_width = {b['width']}"]
        out.append("")
    out.append(END)
    open("data/registry/blocks.toml", "w").write(bt.rstrip() + "\n\n" + "\n".join(out) + "\n")
    print(f"{len(blocks)} blocks, ids {FIRST_ID}..{next_id - 1}; {len(free)} tiles still free")


if __name__ == "__main__":
    main()
