#!/usr/bin/env python3
"""Roasted fish (ROADMAP "Food: a temporary stat buff, like Valheim").

Every fish in data/registry/fish.toml gets a roasted version in
data/registry/items.toml: id = the fish's id + 100, "Roasted <Fish>", the
fish's colour browned, a meal (food = { health, stamina, regen, duration })
by the fish's rarity, and prices for both (PRICE: raw by rarity, roasted
1.5x). Raw fish is inedible: its food line goes, and it
gets roasts_to = "roasted_<fish>" (the bonfire's roasting menu).

Run from the repo root after adding a fish:

    python3 tools/gen_roasted_fish.py

It rewrites the block between the "Roasted fish (generated" and "end of
roasted fish" lines in items.toml (adding it after the fish if it's not
there yet). Change the stats here (MEAL), not in items.toml.
"""
import re
import sys

ITEMS = "data/registry/items.toml"
FISH = "data/registry/fish.toml"
# rarity: (max health, max stamina, health back per s, seconds)
MEAL = {
    "common":    (15, 10, 1.0, 600),
    "uncommon":  (20, 14, 1.4, 720),
    "rare":      (28, 18, 1.8, 900),
    "legendary": (40, 26, 2.5, 1200),
}
# rarity: coins a raw fish sells for; a roasted one sells for 1.5x
PRICE = {"common": 3, "uncommon": 8, "rare": 20, "legendary": 60}
BROWN = (0.55, 0.32, 0.15)
START = "# ── Roasted fish (generated: tools/gen_roasted_fish.py; change it there) ──"
END = "# ── end of roasted fish ──"


def fish_rarity(text):
    """item name -> rarity, for [[fish]] entries"""
    out = {}
    for block in re.split(r"\n(?=\[\[)", text):
        if not block.startswith("[[fish]]"):
            continue
        item = re.search(r'^item = "(\w+)"', block, re.M)
        rarity = re.search(r'^rarity = "(\w+)"', block, re.M)
        if item:
            out[item.group(1)] = rarity.group(1) if rarity else "common"
    return out


def main():
    items = open(ITEMS).read()
    rarity = fish_rarity(open(FISH).read())
    # drop the old generated block
    items = re.sub(re.escape(START) + r".*?" + re.escape(END) + r"\n?", "", items, flags=re.S)
    blocks = re.split(r"\n(?=\[\[item\]\])", items)
    made = []
    last_fish = -1
    for i, b in enumerate(blocks):
        name = re.search(r'^name = "(\w+)"', b, re.M)
        if not name or name.group(1) not in rarity:
            continue
        fish = name.group(1)
        fid = int(re.search(r"^id = (\d+)", b, re.M).group(1))
        display = re.search(r'^display = "([^"]+)"', b, re.M).group(1)
        col = re.search(r"^color = \[([^\]]+)\]", b, re.M)
        rgb = [float(v) for v in col.group(1).split(",")] if col else [0.6, 0.6, 0.6]
        # raw: no food, roasts to its roasted version
        b = re.sub(r"^food = .*\n", "", b, flags=re.M)
        b = re.sub(r'^roasts_to = .*\n', "", b, flags=re.M)
        b = re.sub(r'^value = .*\n', "", b, flags=re.M)
        price = PRICE.get(rarity[fish], PRICE["common"])
        # (in the order items.toml keeps: display, description, roasts_to, cook_as, value)
        at = r'(^description = .*\n)' if re.search(r'^description = ', b, re.M) else r'(^display = .*\n)'
        b = re.sub(at, r'\1roasts_to = "roasted_%s"\n' % fish, b, count=1, flags=re.M)
        at = r'(^cook_as = .*\n)' if re.search(r'^cook_as = ', b, re.M) else r'(^roasts_to = .*\n)'
        b = re.sub(at, r'\1value = %d\n' % price, b, count=1, flags=re.M)
        blocks[i] = b
        last_fish = i
        hp, st, rg, dur = MEAL.get(rarity[fish], MEAL["common"])
        c = [round(v * 0.4 + br * 0.6, 2) for v, br in zip(rgb, BROWN)]
        made.append(
            "[[item]]\n"
            f"id = {fid + 100}\n"
            f'name = "roasted_{fish}"\n'
            f'display = "Roasted {display}"\n'
            'description = "Roasted on a fire: a meal on the go."\n'
            "max_stack = 16\n"
            f"value = {round(price * 1.5)}\n"
            f"food = {{ health = {hp}, stamina = {st}, regen = {rg}, duration = {dur} }}\n"
            f"color = [{c[0]}, {c[1]}, {c[2]}]\n"
        )
    if last_fish < 0:
        sys.exit("no fish items found")
    gen = START + "\n# Meals (food slots, like Valheim): " \
        "the simplest food, made at a bonfire or campfire.\n\n" + "\n".join(made) + END + "\n"
    blocks[last_fish] = blocks[last_fish].rstrip("\n") + "\n\n" + gen
    open(ITEMS, "w").write("\n".join(blocks))
    print(f"{len(made)} roasted fish written to {ITEMS}")


if __name__ == "__main__":
    main()
