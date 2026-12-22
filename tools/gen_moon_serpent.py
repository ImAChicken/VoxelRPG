#!/usr/bin/env python3
"""The moon serpent's model (Eddie, 2026-12-22, from a painting of a gentle blue and violet serpent: "I think another
serpent like this would be good"). Our own shapes, made here: nothing imported, nothing copied.

    python3 tools/gen_moon_serpent.py           writes data/models/monsters/moon_serpent.vmon

At rest it lies straight along -z from its head, as the sea serpent does (gen_sea_serpent.py): joint i at z = -9 i, a unit a
voxel. Bones: s0 .. s23 down the spine, jaw, then its silks: strands of bones that trail behind whatever they hang from
(character/ChainSkin.h): w<side><n>, side l / r (a fin: folded back as it swims) or c. The shader has 64 bones and this
uses them all. Keep SPINE and STEP the same as npcs.toml moon_serpent's chain. (Claude, 2026-12-22)"""
import math, os
from serpent_shapes import *
SPINE, STEP = 24, 9.0
OUT = os.path.join(os.path.dirname(__file__), '..', 'data', 'models', 'monsters', 'moon_serpent.vmon')
line(SPINE, STEP)
PALE, BLUE, VIOLET, BELLY, DEEP = (196, 230, 246), (100, 172, 236), (132, 108, 212), (232, 243, 248), (52, 92, 180)
IVORY, SILK, SILK2, SPOT, GUM = (240, 230, 206), (172, 218, 250), (158, 134, 232), (206, 244, 255), (150, 110, 160)
LIT, GLOW = 1, 3
bones = [('s%d' % i, i - 1, (0.0, 0.0, -STEP * i)) for i in range(SPINE)]
JAW = len(bones); bones.append(('jaw', 0, (0, -2.2, 4.0)))
strands = 0
def strand(side, joint, pts):
    """A strand of bones, one at each point, off a joint: its first bone's number"""
    global strands
    first = len(bones)
    for i, p in enumerate(pts): bones.append(('w%s%d' % (side, strands), joint if i == 0 else first + i - 1, tuple(p))); strands += 1
    return first
def add(a, b, k=1.0): return tuple(x + y * k for x, y in zip(a, b))
def unit(v): L = math.sqrt(sum(x*x for x in v)) or 1; return tuple(x / L for x in v)
def dot(a, b): return sum(x*y for x, y in zip(a, b))
def along(first, n, u):
    """Weights u bones along a strand of n"""
    u = max(0.0, min(n - 1.0, u)); i = min(int(u), max(0, n - 2)); k = u - i
    return [(first + i, 1 - k), (first + min(i + 1, n - 1), k)] if n > 1 else [(first, 1.0)]

# ── the body: slim behind the head, fuller in the middle, a long taper ──
SIDES = 10
def girth(f):
    if f < 3: return 4.6 + .35 * f
    if f < 10: return 5.65 + .75 * math.sin((f - 3) / 7 * math.pi / 2)
    return 6.4 * (1 - ((f - 10) / (SPINE - 9.4)) ** 1.5) + .55
def hue(f): return mix(PALE, BLUE, min(1, f / 8)) if f < 8 else mix(BLUE, VIOLET, min(1, (f - 8) / 11))
f = 0.0; rings = []
while f <= SPINE - 1 + 1e-6: rings.append(f); f += .5
for k in range(len(rings) - 1):
    fa, fb = rings[k], rings[k + 1]; za, zb = -STEP * fa, -STEP * fb; ra, rb = girth(fa), girth(fb); wa, wb = spineW(za), spineW(zb)
    for s in range(SIDES):
        a0, a1 = 2 * math.pi * (s - .5) / SIDES, 2 * math.pi * (s + .5) / SIDES; c = math.cos((a0 + a1) / 2)
        p = [ringPt(za, ra * .92, ra * 1.05, 0, a0, .10), ringPt(za, ra * .92, ra * 1.05, 0, a1, .10), ringPt(zb, rb * .92, rb * 1.05, 0, a1, .10), ringPt(zb, rb * .92, rb * 1.05, 0, a0, .10)]
        h = hue(fa); col = mix(BELLY, h, .18) if c < -.55 else mix(h, BELLY, .30) if c < -.1 else h if c < .55 else mix(h, DEEP, .42)
        quad(*p, mix(col, (255, 255, 255), .05 * ((k * 3 + s * 5) % 3)), ws=[wa, wa, wb, wb])
# its lights: a row down each side, small and even, that shine at night
for i in range(2, SPINE - 2):
    for half in (0, .5):
        f = i + half; z = -STEP * f; r = girth(f) * 1.02; q = (1.35 if not half else .8) * (1 if f < 14 else .75)
        for sx in (1, -1):
            a = 1.18; c = (sx * math.sin(a) * r * .93, math.cos(a) * r * 1.07, z); n = (sx * math.sin(a), math.cos(a), 0); up = (-sx * math.cos(a), math.sin(a), 0); c = add(c, n, .28)
            d = [add(c, up, q), add(c, (0, 0, 1), q * 1.5), add(c, up, -q), add(c, (0, 0, 1), -q * 1.5)]
            if sx < 0: d.reverse()
            quad(*d, SPOT, spineW(z), tag=LIT)
# a low soft ridge from behind the sail to the tail
for i in range(10, SPINE - 1):
    za, zb = -STEP * i, -STEP * (i + 1); ra, rb = girth(i), girth(i + 1); t = (0, ra + 4.6 * (1 - (i - 9) / 17), za - 6.5)
    two((0, ra * .9, za), (0, rb * .9, zb), t, mix(hue(i), SILK2, .5), [spineW(za), spineW(zb), spineW(za - 4)], tag=GLOW)

def web(rows, col, tag=GLOW):
    """rows: points across, each (position, weights); faces between one row and the next, both sides"""
    for r, (A, B) in enumerate(zip(rows, rows[1:])):
        for c in range(len(A) - 1):
            for t in ((A[c], A[c + 1], B[c + 1]), (A[c], B[c + 1], B[c])): two(*[q[0] for q in t], col(r, c), [q[1] for q in t], tag)

# ── the sail behind its neck: five ribs, each on a bone of its own, silk between them ──
ribs = [(4, 13.0), (5, 22.0), (6, 26.0), (7, 23.0), (8, 15.0)]
rib = {}
for i, h in ribs: rib[i] = strand('c', i, [(0, girth(i), -STEP * i)])
def sailAt(i, h, u):
    r = girth(i); return (0, r * .9 + h * u, -STEP * i - h * .55 * u * u)
cols = [(3.2, 0, None)] + [(i, h, rib[i]) for i, h in ribs] + [(9.6, 0, None)]
ROW = (0, .35, .7, 1.0)
rows = []
for u in ROW:
    row = []
    for k, (i, h, b) in enumerate(cols):
        z = -STEP * i; row.append((sailAt(i, h, u), spineW(z) if b is None or u == 0 else [(b, 1.0)]))
        if k + 1 < len(cols):                            # (the silk dips between two ribs)
            j, g, d = cols[k + 1]; m = (i + j) / 2; dip = 1 - .30 * u; q = sailAt(m, (h + g) / 2, u * dip); wz = spineW(-STEP * m)
            row.append((q, wz if u == 0 or (b is None and d is None) else [(x, .5 if (b is not None and d is not None) else 1.0) for x in (b, d) if x is not None]))
    rows.append(row)
web(rows, lambda r, c: mix(mix(SILK, SILK2, .30 + .28 * r), (255, 255, 255), .10 * (c % 2)))
for i, h in ribs:
    p = [sailAt(i, h * 1.07, u) for u in (0, .5, 1)]
    for a, b, t in ((p[0], p[1], .62), (p[1], p[2], .42)): spike(a, add(b, sub(b, a), .12), t, (226, 236, 250), [(rib[i], 1.0)], tag=GLOW)

# ── silky fins: long rays fanned from the root, scalloped at their ends, on a strand down their middle ──
def fin(joint, sx, length, n, spread=(16, 32, 48, 66, 86), long=(1.22, 1.06, .86, .64, .42), drop=.10, y=-.25):
    r = girth(joint); z = -STEP * joint; root = (sx * r * .72, r * y, z)
    mid = math.radians(36); d = (sx * math.sin(mid), -drop, -math.cos(mid)); seg = length * .86 / n
    b = strand('l' if sx > 0 else 'r', joint, [add(root, d, seg * i) for i in range(n)])
    R, rows = 5, []
    for k in range(R + 1):
        u = k / R; row = []
        for c in range(2 * len(spread) - 1):
            i, gap = c // 2, c % 2
            a = spread[i] if not gap else (spread[i] + spread[i + 1]) / 2; L = long[i] if not gap else (long[i] + long[i + 1]) / 2 * (1 - .16 * u ** 3)
            a = math.radians(a * (.55 + .45 * u) + (1 - u) * 12)            # (the rays curl back toward its tail)
            q = add(root, (sx * math.sin(a), -drop * (1 + u) + .10 * math.sin(c * 1.9) * u, -math.cos(a)), length * L * u)
            row.append((q, along(b, n, dot(sub(q, root), d) / seg)))
        rows.append(row)
    base = mix(hue(joint), SILK, .35)
    web(rows, lambda r, c: mix(mix(base, SILK2, .12 + .15 * r), (255, 255, 255), .16 if c % 4 in (0, 3) else .02))
for sx in (1, -1):
    fin(3, sx, 50, 4); fin(12, sx, 32, 3); fin(18, sx, 19, 1)

# ── its tail: two long ribbons, one up and one down, curling apart ──
for up in (1, -1):
    n = 5; root = (0, up * .3, -STEP * (SPINE - 1) + 1); P = [root]
    for i in range(1, 11):
        u = i / 10; P.append((up * 7 * math.sin(u * 2.6), up * (26 * u ** .8 - 9 * u * u), root[2] - 74 * u))
    b = strand('c', SPINE - 1, [P[2 * i] for i in range(n)])
    rows = []
    for i, p in enumerate(P):
        u = i / 10; w = 1.0 + 6.4 * math.sin(math.pi * min(1, u * 1.06) ** .75) if u < 1 else .25
        side = unit((.35 * up, 1, .25)); wt = along(b, n, i / 2)
        rows.append([(add(p, side, w), wt), (add(p, (up * 1.0, 0, 0), 1), wt), (add(p, side, -w * .8), wt)])
    web(rows, lambda r, c: mix(mix(VIOLET, SILK2, .35), SILK, .07 * r + .12 * (c % 2)))

# ── the head: long and gentle, its mouth nearly shut ──
H = [(0, 1.0)]
#        z     half w top   bottom
prof = [(-7., 4.1, 4.3, -4.2), (-2., 6.0, 7.2, -5.8), (3., 6.7, 8.1, -5.9), (8., 6.0, 7.2, -2.3), (13., 4.7, 5.0, -2.0), (18., 3.7, 3.4, -1.7), (21.5, 3.0, 2.5, -1.5), (24., 2.0, 1.5, -1.2), (25.2, .7, .4, -.7)]
def headRing(q):
    z, w, t, b = q; m, hh = (t + b) / 2, (t - b) / 2
    return [ringPt(z, w, hh, m, 2 * math.pi * (s + .5) / 12) for s in range(12)]
hr = [headRing(q) for q in prof]
for k in range(len(hr) - 1):
    for s in range(12):
        c = math.cos(2 * math.pi * (s + 1) / 12)
        col = GUM if k >= 3 and c < -.6 else BELLY if c < -.3 else PALE if c < .5 else mix(PALE, BLUE, .45 + .1 * (k % 2))
        a, b, c1, d = hr[k][s], hr[k][(s + 1) % 12], hr[k + 1][(s + 1) % 12], hr[k + 1][s]
        quad(b, a, d, c1, mix(col, (255, 255, 255), .08 * ((k * 5 + s * 3) % 3)), H)
cap(hr[-1], PALE, H, True); cap(hr[0], BLUE, H, False)
J = [(JAW, 1.0)]
jp = [(2., 5.8, -2.4, -6.0), (8., 5.4, -2.5, -5.6), (14., 4.1, -2.1, -4.6), (19., 2.9, -1.8, -3.6), (22.4, 1.7, -1.6, -2.8), (23.6, .5, -1.6, -2.0)]
jr = [[(-w, t, z), (-w * .82, (t + b) / 2 - .5, z), (-w * .35, b, z), (w * .35, b, z), (w * .82, (t + b) / 2 - .5, z), (w, t, z)] for z, w, t, b in jp]
for k in range(len(jr) - 1):
    for s in range(5): quad(jr[k][s], jr[k][s + 1], jr[k + 1][s + 1], jr[k + 1][s], mix(BELLY, PALE, .25 * (abs(s - 2) % 2) + .1 * (k % 2)), J)
    quad(jr[k][5], jr[k][0], jr[k + 1][0], jr[k + 1][5], GUM, J)
cap(jr[-1], BELLY, J, False)
for sx in (1, -1):
    # large soft eyes: dark violet, a glint, a lid over the top, a lash line sweeping back
    ball((sx * 5.2, 3.0, 8.6), 2.6, (52, 40, 92), H, n=10, m=6, glint=lambda d: (246, 250, 255) if d[1] > .2 and d[2] > .3 and d[0] * sx > .3 else (116, 104, 196) if d[1] < -.9 else (44, 36, 84))
    ball((sx * 4.2, 4.35, 7.6), 2.45, mix(PALE, BLUE, .35), H, n=10, m=6)
    spike((sx * 6.3, 3.6, 7.0), (sx * 7.6, 4.8, 1.6), .55, DEEP, H)
    # a nostril, and the ear fins
    spike((sx * 1.9, 2.0, 22.2), (sx * 2.5, 2.3, 20.4), .5, DEEP, H)
    e = (sx * 5.6, 1.6, -1.5); tips = [(sx * 13.5, 9.5, -9), (sx * 16, 3.5, -11.5), (sx * 13.5, -2.5, -10.5)]
    for t in tips: spike(e, t, .5, SILK, H, tag=GLOW)
    for a, b in zip(tips, tips[1:]):
        m = tuple((x + y) / 2 for x, y in zip(a, b)); m = add(m, sub(e, m), .28); two(e, a, m, SILK2, H, tag=GLOW); two(e, m, b, mix(SILK2, SILK, .4), H, tag=GLOW)
# three small ivory horns at its brow, the middle one the tallest
for x, z, h, lean in ((0, 4.5, 9.0, 0), (3.5, 2.2, 6.8, 1.8), (-3.5, 2.2, 6.8, -1.8)):
    a = (x, 7.4 - abs(x) * .22, z); m = (x + lean * .6, a[1] + h * .62, z - 1.6); t = (x + lean * 1.6, a[1] + h, z - 5.4)
    spike(a, add(m, sub(m, a), .35), 1.05, IVORY, H); spike(add(m, sub(m, a), -.12), t, .72, IVORY, H)
# the two long feelers, back from the corners of its mouth
for sx in (1, -1):
    P = [(sx * 3.4, .6, 18.5), (sx * 9.5, 3.4, 15), (sx * 14.5, 6.6, 6), (sx * 17, 8.6, -6), (sx * 18.4, 8.4, -19), (sx * 19.6, 6.0, -32), (sx * 21.4, 3.2, -44), (sx * 24, 1.4, -54)]
    b = strand('c', 0, [P[0], P[2], P[4], P[6]])
    for i in range(len(P) - 1):
        spike(P[i], add(P[i + 1], sub(P[i + 1], P[i]), .35 if i < len(P) - 2 else 0), 1.0 - .08 * i, mix(PALE, SILK2, i / 7), along(b, 4, i / 2) , tag=GLOW)
write(OUT, bones)
