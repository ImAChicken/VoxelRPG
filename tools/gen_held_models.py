#!/usr/bin/env python3
"""Make the held-item voxel models (data/models/held/*.vxm) for tools and
weapons that are built from simple shapes. Run from the repo root:

    python3 tools/gen_held_models.py

The sword and the axe are hand-made files and aren't touched. Each model
here uses the axe's frame (one hand on the grip, the business end along
+u) and 0.5-inch voxels. Voxel (i, j, k): i along the haft, j toward the
edge, k across the flat side. A haft is 2 x 2 voxels (1 inch) centred on
j = 3.5, k = 1.5.
"""
import math, os

OUT = "data/models/held"
WOOD, DARKWOOD, IRON, BRIGHT, LEATHER, STONE, BRASS, BONE, DARKIRON = 1, 2, 3, 4, 5, 6, 7, 8, 10
PALETTE = {
    WOOD: (138, 92, 56), DARKWOOD: (78, 54, 40), IRON: (118, 122, 130),
    BRIGHT: (214, 220, 226), LEATHER: (95, 70, 54), STONE: (128, 124, 118),
    BRASS: (191, 164, 102), BONE: (222, 214, 190),
}
CJ, CK = 3.5, 1.5          # the haft's centre line


class Model:
    def __init__(self, title, grip_back=3.0):
        self.title = title
        self.vox = {}
        self.grip_back = grip_back      # inches of haft behind the fist (origin u)
        self.palette = dict(PALETTE)
        self.points = []
        self.thrust = None              # where it points at the height of a thrust (wrist frame)

    def put(self, i, j, k, c):
        self.vox[(int(i), int(j), int(k))] = c

    def rod(self, i0, i1, r, c, r_end=None):
        """A round rod from i0 to i1 (inclusive), radius r voxels (r_end at i1)."""
        for i in range(i0, i1 + 1):
            t = (i - i0) / max(1, i1 - i0)
            rr = r if r_end is None else r + (r_end - r) * t
            R = int(math.ceil(rr)) + 1
            for j in range(int(CJ) - R, int(CJ) + R + 2):
                for k in range(int(CK) - R, int(CK) + R + 2):
                    if (j - CJ) ** 2 + (k - CK) ** 2 <= rr * rr + 0.01:
                        self.put(i, j, k, c)

    def plate(self, i0, i1, j_of_i, k0, k1, c):
        """A flat plate: for each i in i0..i1, j from j_of_i(i) = (lo, hi), k0..k1."""
        for i in range(i0, i1 + 1):
            span = j_of_i(i)
            if not span:
                continue
            lo, hi = span
            for j in range(int(math.floor(lo)), int(math.ceil(hi)) + 1):
                for k in range(k0, k1 + 1):
                    self.put(i, j, k, c)

    def write(self, name, comment):
        lo_i = min(p[0] for p in self.vox)
        assert lo_i >= 0
        # voxel indices must be >= 0: shift j / k up and the origin down to match
        sj = -min(0, min(p[1] for p in self.vox))
        sk = -min(0, min(p[2] for p in self.vox))
        if sj or sk:
            self.vox = {(i, j + sj, k + sk): c for (i, j, k), c in self.vox.items()}
        lines = [f"# {self.title}", f"# {comment}",
                 "# Made by tools/gen_held_models.py: edit that and run it again rather than this file.",
                 "vxm 1", "voxel 0.5", f"origin {-self.grip_back:g} {-2 - sj * 0.5:g} {-1 - sk * 0.5:g}",
                 "along 0 -0.5 1", "edge 0 -1 -0.5", "across 1 0 0"]
        if self.thrust:
            lines.append("thrust " + " ".join(f"{x:g}" for x in self.thrust))
        used = sorted(set(self.vox.values()))
        for c in used:
            r, g, b = self.palette[c]
            lines.append(f"color {c} {r} {g} {b}")
        for p in self.points:
            lines.append("point " + " ".join(f"{x:g}" if not isinstance(x, str) else x for x in p))
        for (i, j, k), c in sorted(self.vox.items()):
            lines.append(f"v {i} {j} {k} {c}")
        with open(os.path.join(OUT, name + ".vxm"), "w") as f:
            f.write("\n".join(lines) + "\n")
        print(f"{name}.vxm  {len(self.vox)} voxels")


def pickaxe(name, head, tip, title):
    m = Model(title)
    m.rod(0, 51, 1.0, WOOD)                       # 26-inch haft
    m.rod(0, 4, 1.15, LEATHER)                    # grip end
    for d in range(-15, 16):                      # the head: a curved pick both ways
        a = abs(d) / 15.0
        drop = int(round(5 * a * a))              # curves down toward the hand
        h = max(1, int(round(4 - 3 * a)))         # thick at the eye, thin at the points
        for i in range(46 - drop, 46 - drop + h):
            for k in range(1 if a > 0.6 else 0, 3 if a > 0.6 else 4):
                m.put(i, CJ - 0.5 + d, k, tip if a > 0.8 else head)
    m.write(name, "Pickaxe: a 26-inch haft and a two-pointed head")


def shovel(name, blade, title):
    m = Model(title)
    m.rod(0, 55, 1.0, WOOD)
    m.rod(0, 4, 1.15, LEATHER)
    m.rod(52, 57, 1.3, IRON if blade == IRON else DARKWOOD)   # the socket
    def span(i):
        t = (i - 56) / 18.0                       # 9-inch blade, rounded at the end
        w = 7.0 if t < 0.6 else 7.0 * math.sqrt(max(0.0, 1 - ((t - 0.6) / 0.42) ** 2))
        return None if w < 0.5 else (CJ - w, CJ + w)
    m.plate(56, 74, span, 1, 2, blade)
    m.write(name, "Shovel: a long haft and a rounded blade")


def hoe():
    m = Model("Hoe: a long haft with a flat blade bent toward you")
    m.rod(0, 59, 1.0, WOOD)
    m.rod(0, 4, 1.15, LEATHER)
    for j in range(4, 15):                        # the neck, out from the haft
        for i in range(57, 60):
            m.put(i, j, 1, IRON); m.put(i, j, 2, IRON)
    m.plate(46, 59, lambda i: (13, 17), 1, 2, IRON)   # the blade, back down the haft
    m.write("hoe", "Hoe for tilling")


def builders_hammer():
    m = Model("Builder's hammer: a short haft and an iron head with a claw")
    m.rod(0, 29, 1.0, WOOD)
    m.rod(0, 6, 1.15, LEATHER)
    for i in range(27, 35):                       # the head: 4 in tall, 2 in thick
        for j in range(-3, 8):                    # striking face on +j, claw on -j
            for k in range(0, 4):
                m.put(i, j, k, BRIGHT if j == 7 else IRON)
    for j in range(-8, -3):                       # the claw: two prongs curving down
        drop = (-3 - j) // 2
        for k in (0, 3):
            m.put(30 - drop, j, k, IRON); m.put(31 - drop, j, k, IRON)
    m.write("builders_hammer", "Builder's Hammer")


def club():
    m = Model("Wooden club: swells from the grip to a studded head")
    m.rod(0, 51, 1.0, WOOD, r_end=4.8)
    m.rod(0, 10, 1.2, LEATHER)
    for i in (36, 42, 48):                        # iron studs round the head
        t = i / 51.0
        r = 1.0 + 3.8 * t + 0.6
        for a in range(0, 360, 60):
            j = CJ + r * math.cos(math.radians(a + i * 7))
            k = CK + r * math.sin(math.radians(a + i * 7))
            m.put(i, round(j - 0.5), round(k - 0.5), IRON)
    m.write("club", "Club")


def spear():
    m = Model("Spear: a 6-foot ash shaft and a leaf-shaped iron head", grip_back=24)
    # thrusts (movesets.toml grip = "thrust") turn it to point along the
    # forearm, which at the end of Punch_Cross points straight ahead
    m.thrust = (0.10, -0.97, -0.23)
    m.rod(0, 121, 1.0, WOOD)
    m.rod(0, 3, 1.3, IRON)                        # butt cap
    m.rod(44, 54, 1.2, LEATHER)                   # where the fist holds it
    m.rod(116, 123, 1.4, IRON)                    # socket
    def leaf(i):
        t = (i - 122) / 22.0                      # 11-inch head
        w = 3.6 * math.sin(math.pi * min(1.0, t * 1.25)) * (1 - t) ** 0.35 if t < 1 else 0
        return (CJ - w, CJ + w) if t <= 1 else None
    m.plate(122, 144, leaf, 1, 2, IRON)
    m.plate(122, 142, lambda i: (CJ - 0.4, CJ + 0.4), 1, 2, BRIGHT)   # the midrib
    m.write("spear", "Spear")


def ice_staff():
    """Rimeheart shares the martial staff grip and tip distance."""
    m = Model("Rimeheart: a midnight haft with twin glacier crystals", grip_back=18)
    ICE, BLUE, CORE = 11, 12, 13
    m.palette.update({DARKIRON: (26, 40, 68), ICE: (97, 213, 255),
                      BLUE: (48, 98, 171), CORE: (216, 252, 255)})
    m.rod(4, 116, 1.55, DARKIRON)
    for start in (30, 70):
        m.rod(start, start + 12, 1.6, LEATHER)
        for i in (start - 2, start + 13):
            m.rod(i, i + 1, 2.0, BRIGHT)
    for i in (13, 17, 95, 99):
        m.rod(i, i + 1, 1.9, ICE)
    m.rod(0, 7, 0.8, ICE, 3.2)
    m.rod(8, 12, 3.2, BLUE, 1.6)
    m.rod(104, 111, 1.8, BLUE, 4.3)
    m.rod(112, 113, 4.5, BRIGHT)
    # Four swept prongs framing a two-tone, faceted spearpoint.
    for i in range(114, 132):
        t = i - 114
        width = min(2 + t * 0.52, 1 + (17 - t) * 0.43)
        for j in range(-4, 12):
            for k in range(-6, 10):
                x, y = abs(j - CJ), abs(k - CK)
                if x + y <= width:
                    m.put(i, j, k, CORE if min(x, y) < 1 else ICE if j > CJ else BLUE)
                elif t < 11 and min(x, y) < 1 and abs(max(x, y) - (4 + t * 0.3)) < 1.5 - t * 0.08:
                    m.put(i, j, k, BRIGHT if t < 4 else ICE)
    m.write("ice_staff", "Rimeheart Staff")


def staff():
    m = Model("Quarterstaff: a 5-and-a-half-foot pole, iron-capped, held a third of the way up", grip_back=18)
    m.rod(0, 131, 1.05, WOOD)
    m.rod(0, 5, 1.45, IRON)                       # caps
    m.rod(126, 131, 1.45, IRON)
    m.rod(30, 42, 1.25, LEATHER)                  # grips: where the fist holds it, and higher up
    m.rod(70, 80, 1.25, LEATHER)
    m.write("staff", "Quarterstaff")


def bow():
    """A short bow, 40 inches tip to tip, held at its middle: the limbs run
    along i both ways from the fist and bend back toward -j at the tips,
    the string straight between them behind."""
    m = Model("Short bow: two curved limbs and a string", grip_back=20)
    L = 80                                        # voxels tip to tip
    mid = L / 2
    tip_j = None
    for i in range(0, L + 1):
        t = abs(i - mid) / mid                    # 0 at the grip, 1 at a tip
        bend = 6.0 * t * t                        # bends back toward the string
        r = 1.15 - 0.55 * t
        R = int(math.ceil(r)) + 1
        jc = CJ - bend
        for j in range(int(jc) - R, int(jc) + R + 2):
            for k in range(int(CK) - R, int(CK) + R + 2):
                if (j - jc) ** 2 + (k - CK) ** 2 <= r * r + 0.01:
                    m.put(i, j, k, LEATHER if t < 0.12 else WOOD)
        if t > 0.98:
            tip_j = jc
    sj = int(round(tip_j)) - 1                    # the string: a voxel line between the tips
    for i in range(1, L):
        m.put(i, sj, int(CK), BRIGHT)
    m.palette[BRIGHT] = (226, 220, 200)
    m.write("bow", "Bow")


def dagger():
    m = Model("Bone dagger: a short grip and a narrow blade", grip_back=4)
    m.rod(0, 9, 0.9, LEATHER)                     # 4.5-inch grip
    for j in range(int(CJ) - 3, int(CJ) + 4):     # the guard
        for k in range(0, 4):
            m.put(10, j, k, STONE)
            m.put(11, j, k, STONE)
    def blade(i):
        t = (i - 12) / 18.0                       # 9-inch blade to a point
        w = 1.8 * (1 - t) ** 0.7
        return (CJ - w, CJ + w) if t <= 1 else None
    m.plate(12, 30, blade, 1, 2, BONE)
    m.palette[BONE] = (222, 214, 190)
    m.write("dagger", "Dagger")


def flaming_fist():
    """The Flaming Fist: a charred wrap round the fist, ember bands glowing through it (the flames are particles:
    data/registry/particles.toml fist_flame). Only drawn: items.toml hits = "reach", so punches and kicks alike
    hit by the moveset's reach and arc, not by these voxels."""
    m = Model("Flaming Fist: a charred wrap with ember bands", grip_back=2.25)
    CHAR, EMBER, GLOW = 11, 12, 13
    m.palette[CHAR] = (46, 34, 30)
    m.palette[EMBER] = (232, 96, 28)
    m.palette[GLOW] = (255, 196, 84)
    m.rod(0, 8, 4.0, CHAR)                        # 4.5 inches of wrap, 4 thick: over the closed hand (a thinner one hides in it)
    for i in (1, 4, 7):                           # three glowing bands
        for (ii, jj, kk), c in list(m.vox.items()):
            if ii == i and ((jj - CJ) ** 2 + (kk - CK) ** 2) > 3.0 ** 2:
                m.vox[(ii, jj, kk)] = EMBER
    for i in range(1, 8):                         # the knuckles' ridge, brightest
        m.put(i, int(CJ) + 5, int(CK), GLOW)
        m.put(i, int(CJ) + 5, int(CK) + 1, GLOW)
    m.write("flaming_fist", "Flaming Fist")


def cut_bait():
    """Cut Bait: a few chunks of fish (recipes.toml field crafting)."""
    m = Model("Cut Bait: chunks of fish", grip_back=0.5)
    FLESH, SKIN = 11, 12
    m.palette[FLESH] = (226, 140, 128)
    m.palette[SKIN] = (150, 160, 170)
    for (i0, j0, k0) in ((0, 0, 0), (4, 3, 1), (2, -3, 1)):   # three chunks
        for i in range(i0, i0 + 4):
            for j in range(int(CJ) + j0 - 1, int(CJ) + j0 + 2):
                for k in range(int(CK) + k0 - 1, int(CK) + k0 + 1):
                    m.put(i, j, k, SKIN if k == int(CK) + k0 and j == int(CJ) + j0 + 1 else FLESH)
    m.write("cut_bait", "Cut Bait")


def can_lure():
    """The Can Lure: a spoon spinner cut from a can, on a wire with a treble hook (recipes.toml field crafting)."""
    m = Model("Can Lure: a tin spoon on a wire, a hook", grip_back=0.5)
    SHINE, RED = 11, 12
    m.palette[SHINE] = (214, 218, 226)
    m.palette[RED] = (190, 50, 40)
    for i in range(0, 14):                        # the wire
        m.put(i, int(CJ), int(CK), IRON)
    for i in range(3, 12):                        # the spoon: an oval
        half = int(round(3.2 * (1 - ((i - 7.5) / 4.8) ** 2) ** 0.5))
        for j in range(int(CJ) - half, int(CJ) + half + 1):
            m.put(i, j, int(CK) + 1, SHINE)
    m.put(7, int(CJ), int(CK) + 2, RED)           # a painted eye
    for d in (-1, 0, 1):                          # the hook
        m.put(14, int(CJ) + d, int(CK), IRON)
        m.put(15, int(CJ) + d * 2, int(CK) - 1, IRON)
    m.write("can_lure", "Can Lure")


def warhammer():
    """The iron warhammer: a 40-inch ash haft for two hands, an iron head with a flat face one side and a spike the
    other (Eddie, 2026-12-12: "Lets do plain iron. I may want to implement runes or something to apply an effect to
    the weapon in the future")."""
    m = Model("Iron warhammer: a 40-inch haft, a flat face and a spike", grip_back=6)
    m.palette[DARKIRON] = (70, 74, 84)
    m.rod(0, 80, 1.15, WOOD)                      # 40-inch haft
    m.rod(0, 3, 1.5, IRON)                        # butt cap
    m.rod(4, 30, 1.35, LEATHER)                   # the two-hand grip
    m.rod(64, 78, 1.35, IRON)                     # langets up to the head
    for i in range(76, 88):                       # the head's block: 6 inches tall, 3.5 thick
        for j in range(int(CJ) - 4, int(CJ) + 9):
            for k in range(-2, 6):
                m.put(i, j, k, DARKIRON)
    for i in range(75, 89):                       # the striking face, a little proud of the block
        for k in range(-3, 7):
            m.put(i, int(CJ) + 9, k, IRON)
            m.put(i, int(CJ) + 10, k, IRON)
    for d in range(1, 11):                        # the spike, narrowing to a point
        r = 5.5 * (1 - d / 11.0)
        for i in range(76, 88):
            for k in range(-2, 6):
                if abs(i - 81.5) <= r and abs(k - 1.5) <= r * 0.75:
                    m.put(i, int(CJ) - 4 - d, k, DARKIRON)
    for i in range(88, 91):                       # a cap on top
        for j in range(int(CJ) - 2, int(CJ) + 6):
            for k in range(0, 4):
                m.put(i, j, k, IRON)
    m.write("warhammer", "Warhammer")


def storm_warhammer():
    """The Storm Warhammer: the electric summoner's, bigger and more dramatic than the iron one (Eddie, 2026-12-17:
    "the warhammer should be a bigger more dramatic warhammer"). A 50-inch dark haft bound in brass, a maul's head
    with a face both ends, a lightning stripe on each flat side, a crown of points on top."""
    STORM = 11
    m = Model("Storm warhammer: a 50-inch haft, a two-faced maul head with lightning inlay", grip_back=7)
    m.palette[DARKIRON] = (58, 62, 74)
    m.palette[STORM] = (150, 205, 255)
    m.rod(0, 100, 1.3, DARKWOOD)                  # 50-inch haft
    m.rod(0, 4, 1.8, BRASS)                       # pommel
    m.rod(5, 36, 1.5, LEATHER)                    # the long two-hand grip
    for i0 in (38, 56, 74):                       # brass bands up the haft
        m.rod(i0, i0 + 2, 1.6, BRASS)
    m.rod(84, 96, 1.6, DARKIRON)                  # langets up to the head
    head_lo, head_hi = 94, 112                    # the head: 9 inches tall
    for i in range(head_lo, head_hi + 1):
        for j in range(int(CJ) - 9, int(CJ) + 11):
            for k in range(-4, 8):                # 6 inches thick
                m.put(i, j, k, DARKIRON)
    for i in range(head_lo - 1, head_hi + 2):     # a striking face at each end, proud of the block
        for k in range(-5, 9):
            for j in (int(CJ) - 10, int(CJ) - 11, int(CJ) + 11, int(CJ) + 12):
                m.put(i, j, k, IRON)
    for j in range(int(CJ) - 9, int(CJ) + 11):    # brass rims round the head, top and bottom
        for k in range(-4, 8):
            m.put(head_lo - 1, j, k, BRASS)
            m.put(head_hi + 1, j, k, BRASS)
    # Flush inlay: a raised one-cell ridge picks up black edge lines.
    # Inclusive column spans form a continuous, tapered lightning bolt.
    spans = [(109,109), (107,109), (105,108), (103,107), (101,106),
             (99,105), (98,104), (100,103), (102,105), (103,107),
             (102,108), (101,106), (100,104), (99,102), (98,100),
             (97,98), (96,96)]
    for k in (-4, 7):
        for j, (lo, hi) in enumerate(spans, int(CJ) - 8):
            for i in range(lo, hi + 1):
                m.put(i, j, k, STORM)
    for d in range(1, 7):                         # a crown of points on top
        r = 3.5 * (1 - d / 7.0)
        for j0 in (int(CJ) - 6, int(CJ) + 1, int(CJ) + 8):
            for j in range(j0 - 3, j0 + 4):
                for k in range(-3, 7):
                    if abs(j - j0) <= r and abs(k - 1.5) <= r:
                        m.put(head_hi + 1 + d, j, k, STORM if d >= 5 else DARKIRON)
    m.write("storm_warhammer", "Storm Warhammer")


def inferno_blade():
    """The Inferno Blade: the Flame Tyrant's (Eddie, 2026-12-19: "a fire sword"). A 38-inch blade of black iron with
    a wavy, flame-shaped edge, a seam of fire up its middle, glowing at the edges; a horned guard. (The flames are
    particles: data/registry/particles.toml blade_flame.)"""
    EMBER, GLOW, BLADE = 11, 12, 13
    m = Model("Inferno Blade: a 38-inch wavy black blade with a seam of fire", grip_back=5)
    m.palette[EMBER] = (226, 84, 24)
    m.palette[GLOW] = (255, 190, 80)
    m.palette[BLADE] = (52, 44, 48)
    m.rod(0, 3, 1.8, BRASS)                       # pommel
    m.rod(4, 20, 1.0, LEATHER)                    # 8.5-inch grip
    for j in range(int(CJ) - 8, int(CJ) + 10):    # the guard, its ends swept up into horns
        d = abs(j - CJ)
        rise = int(max(0.0, d - 4.0) * 1.2)
        for i in range(21 + rise, 24 + rise):
            for k in range(0, 4):
                m.put(i, j, k, BRASS if d < 7 else EMBER)
    lo, hi = 24, 100
    def blade(i, inset=0.0):
        t = (i - lo) / (hi - lo)
        w = 3.6 - 0.6 * t
        if t > 0.82:
            w *= max(0.0, 1 - (t - 0.82) / 0.18)
        c = CJ + 0.9 * math.sin(i * 0.28) * min(1.0, t * 4)      # the flame's wave
        w -= inset
        return (c - w, c + w) if w >= 0 else None
    m.plate(lo, hi, blade, 1, 2, EMBER)           # the glowing edge, then the iron inside it
    m.plate(lo, hi, lambda i: blade(i, 1.3), 1, 2, BLADE)
    for i in range(lo, hi - 10):                  # the seam of fire, proud of both flats
        c = int(round(CJ + 0.9 * math.sin(i * 0.28) * min(1.0, (i - lo) / (hi - lo) * 4)))
        for k in (1, 2):
            m.put(i, c, k, GLOW)
            if i % 9 < 6:
                m.put(i, c + (1 if (i // 9) % 2 else -1), k, EMBER)
    m.write("inferno_blade", "Inferno Blade")


def greatsword():
    """The Crypt Lord's: a 44-inch blade, a long two-hand grip, a heavy guard."""
    m = Model("Crypt greatsword: a 44-inch black-iron blade on a long grip", grip_back=7)
    m.rod(0, 3, 1.6, IRON)                        # pommel
    m.rod(3, 23, 1.0, LEATHER)                    # 10-inch grip
    for j in range(int(CJ) - 9, int(CJ) + 10):    # the guard
        for i in range(23, 27):
            for k in range(0, 4):
                m.put(i, j, k, IRON)
    def blade(i):
        t = (i - 27) / 88.0
        w = 3.2 if t < 0.85 else 3.2 * (1 - t) / 0.15
        return (CJ - w, CJ + w) if t <= 1 else None
    m.plate(27, 115, blade, 1, 2, DARKIRON)
    m.plate(27, 108, lambda i: (CJ - 0.4, CJ + 0.4), 1, 2, IRON)   # the fuller
    m.palette[DARKIRON] = (70, 74, 84)
    m.write("greatsword", "Greatsword")


def dev_wand(name, gem, title):
    m = Model(title)
    m.palette[9] = gem
    m.rod(0, 27, 0.8, DARKWOOD)
    m.rod(25, 28, 1.3, BRASS)
    for i in range(29, 35):                       # the gem: a little diamond
        r = 2.6 - abs(i - 31.5) * 0.75
        for j in range(-2, 9):
            for k in range(-3, 6):
                if abs(j - CJ) + abs(k - CK) <= r:
                    m.put(i, j, k, 9)
    m.write(name, "Dev tool wand (Test Play only)")


def round_shield(name, face, rim, title):
    """A round shield held by a grip behind its middle: 24 inches across,
    1 inch thick, the grip bar along i. Checked in game against the
    guard_shield clip (Idle_Shield_Loop): raised, its boss faces out."""
    m = Model(title, grip_back=12.0)
    m.palette[8] = face
    m.palette[9] = rim
    R = 24.0                                   # radius in voxels (0.5 in)
    ci, ck = 24.0, CK                          # the grip at its middle
    for i in range(0, 49):
        for k in range(int(ck - R) - 1, int(ck + R) + 2):
            d = math.hypot(i - ci, k - ck)
            if d > R:
                continue
            rimmed = d > R - 2.0
            plank = int((k - ck + R) // 8) % 2  # boards across it, two shades
            # the face is the plane of i and j (k here runs along j),
            # its thickness along k, on the back of the hand (-k): the
            # boss faces out, away from the body, when it's raised
            jj = k - ck + CJ
            for kk in (-1, -2):
                m.put(i, jj, kk, 9 if rimmed else (8 if plank == 0 else DARKWOOD))
            if d < 5.5:                        # the iron boss, standing out in front
                m.put(i, jj, -3, IRON if d > 2.5 else BRIGHT)
                if d < 3.5:
                    m.put(i, jj, -4, IRON)
    m.rod(18, 30, 1.0, LEATHER)                # the grip bar the fist closes on
    m.write(name, "Shield: held by its grip; the face is in front of the knuckles")


def spellbook(name, cover, gem, title):
    """A book held by its spine's foot: 8 x 6 inches, 1.5 thick. i runs up
    the spine, j across the cover, k through the pages."""
    m = Model(title, grip_back=1.0)
    m.palette[8] = cover
    m.palette[9] = gem
    PAGES = 10
    for i in range(0, 16):
        for j in range(-1, 12):
            for k in range(-1, 3):
                edge = j == 11 or i in (0, 15)
                cov = k in (-1, 2) or j == -1
                if cov:
                    m.put(i, j, k, BRASS if (cov and (i in (0, 15)) and j in (10, 11)) else 8)   # cover, brass corners
                elif edge:
                    m.put(i, j, k, BRIGHT)               # the page edges
                else:
                    m.put(i, j, k, PAGES)
    for i in range(6, 10):                               # a gem on the front cover
        for j in range(4, 8):
            if abs(i - 7.5) + abs(j - 5.5) <= 2.2:
                m.put(i, j, 3, 9)
    m.palette[PAGES] = (226, 216, 190)
    m.write(name, "Spellbook: held by the spine; the gem on its cover shows the spell")


def grappling_hook():
    """The grapple (items.toml grappling_hook; game/Grapple.h): a short
    grip with a coil of rope round it and a three-pronged iron hook on
    the end. (Claude, 2026-11-25)"""
    m = Model("Grappling hook: a grip wound with rope, an iron hook on its end", grip_back=4)
    ROPE = 9
    m.palette[ROPE] = (196, 164, 104)
    m.rod(0, 10, 1.0, LEATHER)                   # the grip
    m.rod(11, 21, 2.2, ROPE)                     # the coil of rope
    for i in range(11, 22, 2):                   # its turns, a darker line between
        for j in range(-1, 9):
            for k in range(-2, 6):
                if (i, j, k) in m.vox and abs(math.hypot(j - CJ, k - CK) - 2.2) < 0.8:
                    m.put(i, j, k, DARKWOOD)
    m.rod(22, 30, 0.7, IRON)                     # the shank
    m.rod(30, 32, 1.2, DARKIRON)                 # the crown
    for a in range(3):                           # three prongs, curling back
        ang = a * 2.0 * math.pi / 3.0
        dj, dk = math.cos(ang), math.sin(ang)
        for s in range(0, 9):
            t = s / 8.0
            out = 1.5 + 4.0 * math.sin(t * math.pi * 0.6)
            back = -t * t * 5.0
            i = 32 + s * 0.6 + back
            m.put(round(i), round(CJ + dj * out), round(CK + dk * out), IRON if s < 7 else BRIGHT)
    m.palette[DARKIRON] = (70, 74, 84)
    m.write("grappling_hook", "Grappling hook: thrown at grapple points and enemies (game/Grapple.h)")


def watering_can():
    """The watering can (items.toml watering_can; world/Farms.h): held by
    its handle, a round tin body past the fist and a long spout reaching
    forward with a rose on its end. (Claude, 2026-11-28)"""
    m = Model("Watering can: a tin body on a handle, a long spout", grip_back=2)
    TIN, DARKTIN = 11, 12
    m.palette[TIN] = (120, 150, 160)
    m.palette[DARKTIN] = (78, 98, 108)
    m.rod(0, 7, 1.0, DARKTIN)                    # the handle
    for i in range(7, 23):                       # the body: a drum across the flat side
        for j in range(-5, 5):
            for k in range(-3, 7):
                if (j - (CJ - 4.5)) ** 2 / 25.0 + (k - CK) ** 2 / 16.0 <= 1.0:
                    m.put(i, j, k, TIN if 8 < i < 22 else DARKTIN)
    for s in range(0, 16):                       # the spout: up and forward from the body's foot
        i, j = 22 + s * 0.8, CJ - 7 + s * 0.55
        for dk in (0, 1):
            m.put(round(i), round(j), round(CK - 0.5 + dk), DARKTIN)
    for dj in range(-1, 3):                      # the rose
        for dk in range(-1, 3):
            m.put(35, round(CJ + 1.8 + dj), round(CK - 0.5 + dk), BRIGHT)
    m.write("watering_can", "Watering can: waters farm plots, filled at water or a well (world/Farms.h)")


def fishing_rod():
    """The fishing rod (items.toml fishing_rod; game/Fishing.h): a cork
    grip in the fist, a small reel hanging under it, then a long thin
    blank tapering to a bright tip, with a few line guides along it. The
    line leaves the tip (main.cpp draws it). (Claude, 2026-11-29)"""
    m = Model("Fishing rod: cork grip, a reel, a long tapering blank", grip_back=4)
    CORK, BLANK = 13, 14
    m.palette[CORK] = (176, 140, 96)
    m.palette[BLANK] = (70, 52, 36)
    m.rod(0, 9, 1.0, CORK)                       # the grip
    for i in range(3, 7):                        # the reel: a drum under the grip
        for j in range(-3, 1):
            for k in range(-1, 4):
                if (j - (CJ - 4.0)) ** 2 + (k - CK) ** 2 <= 4.2:
                    m.put(i, round(j + CJ - 3.5), k, IRON)
    m.rod(10, 134, 0.8, BLANK, r_end=0.2)        # the blank, tapering (a 6-foot rod)
    for i in (30, 58, 84, 106, 124):             # line guides, under the blank
        m.put(i, round(CJ - 1), round(CK), BRIGHT)
    m.rod(135, 137, 0.35, BRIGHT)                # the tip
    m.write("fishing_rod", "Fishing rod: cast, wait for a bite, reel it in (game/Fishing.h)")

def mp3_player():
    """The MP3 player (items.toml mp3_player; game/MusicPlayer.h): an old
    iPod-ish brick, 6 x 4 inches, held by its foot. i runs up it, j
    across, k through it (the front, screen and click wheel, at k = 2)."""
    m = Model("MP3 player", grip_back=1.0)
    BODY, SCREEN, WHEEL, HUB = 11, 12, 13, 14
    m.palette[BODY] = (232, 234, 238)
    m.palette[SCREEN] = (70, 110, 150)
    m.palette[WHEEL] = (176, 180, 188)
    m.palette[HUB] = (246, 247, 250)
    for i in range(0, 12):
        for j in range(0, 8):
            for k in range(0, 2):
                m.put(i, j, k, BODY)
            face = BODY
            if 6 <= i <= 10 and 1 <= j <= 6:
                face = SCREEN
            d = math.hypot(i - 2.5, j - 3.5)
            if i <= 5 and d <= 2.7:
                face = HUB if d <= 1.0 else WHEEL
            m.put(i, j, 2, face)
    m.write("mp3_player", "MP3 player: use it for its menu; pair it with a radio (game/MusicPlayer.h)")

def drink_can(name, band, title):
    """A drink can (items.toml beer / soda / energy_drink / empty_can;
    game/Drinks.h): 12 oz, about 2.5 inches across and 4.5 tall, held
    upright in the fist (i up the can); a coloured band round its middle,
    bright metal top and bottom, a ring pull on top. band None: the empty
    one, plain tin with a dent. (Claude, 2026-12-03)"""
    m = Model(title, grip_back=1.0)
    TIN, TOP, BAND, DARK = 11, 12, 13, 14
    m.palette[TIN] = (196, 200, 206)
    m.palette[TOP] = (226, 230, 236)
    m.palette[DARK] = (120, 124, 130)
    m.palette[BAND] = band if band else (176, 180, 186)
    r = 2.6
    for i in range(0, 10):
        for j in range(-3, 4):
            for k in range(-3, 4):
                dj, dk = j + 0.5, k + 0.5
                if dj * dj + dk * dk > r * r:
                    continue
                if band is None and i in (4, 5) and dj > 1.2 and dk > 0.0:
                    continue                                 # (the dent)
                c = TOP if i in (0, 9) else (BAND if 2 <= i <= 7 else TIN)
                m.put(i, round(CJ - 0.5 + j), round(CK - 0.5 + k), c)
    m.put(10, round(CJ), round(CK + 1), DARK)               # the ring pull
    m.put(10, round(CJ), round(CK), DARK)
    m.write(name, title)


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    pickaxe("wooden_pickaxe", DARKWOOD, DARKWOOD, "Wooden pickaxe")
    pickaxe("stone_pickaxe", STONE, STONE, "Stone pickaxe")
    pickaxe("iron_pickaxe", IRON, BRIGHT, "Iron pickaxe")
    shovel("wooden_shovel", WOOD, "Wooden shovel")
    shovel("iron_shovel", IRON, "Iron shovel")
    hoe()
    builders_hammer()
    club()
    spear()
    staff()
    ice_staff()
    bow()
    dagger()
    flaming_fist()
    warhammer()
    storm_warhammer()
    inferno_blade()
    can_lure()
    cut_bait()
    greatsword()
    grappling_hook()
    watering_can()
    fishing_rod()
    mp3_player()
    drink_can("can_beer", (214, 160, 52), "Beer can")
    drink_can("can_soda", (200, 44, 44), "Soda can")
    drink_can("can_energy", (64, 200, 84), "Energy drink can")
    drink_can("can_empty", None, "Empty can")
    for name, gem in [("dev_wand", (90, 200, 255)), ("dev_fill", (90, 220, 120)), ("dev_replace", (240, 200, 70)),
                      ("dev_brush", (230, 120, 220)), ("dev_copy", (120, 150, 255)), ("dev_paste", (150, 120, 255)),
                      ("dev_explode", (255, 110, 60)), ("dev_breaker", (220, 70, 70)), ("dev_cube", (240, 240, 240)),
                      ("dev_portal_gun", (90, 150, 255))]:
        dev_wand(name, gem, "Dev tool: " + name)
    spellbook("spellbook_wind", (70, 120, 140), (170, 235, 245), "Windburst spellbook")
    spellbook("spellbook_ice", (52, 78, 132), (150, 205, 255), "Ice spike spellbook")
    spellbook("spellbook_fire", (140, 52, 30), (255, 160, 70), "Fire spellbook")
    spellbook("spellbook_shock", (60, 60, 110), (200, 215, 255), "Shock spellbook")
    spellbook("spellbook_arcane", (90, 40, 120), (215, 140, 255), "Arcane spellbook")
    spellbook("spellbook_nature", (60, 95, 45), (150, 240, 120), "Nature spellbook")
    round_shield("wooden_shield", (150, 104, 62), (96, 98, 104), "Wooden shield")
