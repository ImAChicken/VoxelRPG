#!/usr/bin/env python3
"""The sea serpent's model (Eddie, 2026-12-21, from a picture: a spiny fish's head on a long finned body, "moved as a
line with bones ... We need a low poly model for this"). Our own shapes, made here from rings and fans: nothing imported.

    python3 tools/gen_sea_serpent.py            writes data/models/monsters/sea_serpent.vmon

At rest it lies straight along -z from its head: joint 0 at the skull's back, the snout at +z, joint i at z = -9 i.
One unit is one voxel. Bones: s0 .. s25 down the spine, then jaw, fin_l, fin_r (the big fans), gill_l, gill_r, crest.
entity/ChainBody.h places the spine; keep SPINE and STEP here the same as npcs.toml sea_serpent's chain.
(Claude, 2026-12-21)"""
import math, os
from serpent_shapes import *
SPINE, STEP = 26, 9.0
OUT = os.path.join(os.path.dirname(__file__), '..', 'data', 'models', 'monsters', 'sea_serpent.vmon')
BACK, SIDE, BELLY, STRIPE = (122, 40, 44), (158, 74, 48), (206, 170, 112), (66, 30, 44)
FIN, RAY, SPIKE, GUM, TOOTH = (196, 128, 58), (232, 190, 116), (222, 156, 118), (78, 18, 30), (244, 236, 210)
bones = [('s%d' % i, i - 1, (0.0, 0.0, -STEP * i)) for i in range(SPINE)]
JAW, FIN_L, FIN_R, GILL_L, GILL_R, CREST = range(SPINE, SPINE + 6)
bones += [('jaw', 0, (0, -4.0, 5.0)), ('fin_l', 0, (7.5, 3.0, -3.0)), ('fin_r', 0, (-7.5, 3.0, -3.0)),
          ('gill_l', 0, (7.5, -4.5, -1.0)), ('gill_r', 0, (-7.5, -4.5, -1.0)), ('crest', 0, (0, 9.0, -1.0))]
line(SPINE, STEP)
def shade(c, seg, side):                       # c: -1 belly .. 1 back
    col = BELLY if c < -0.55 else SIDE if c < 0.35 else BACK
    if c >= -0.55 and seg % 5 in (0, 1) and seg > 1: col = mix(col, STRIPE, 0.62)
    return mix(col, (255, 220, 180), 0.06 * ((seg * 7 + side * 5) % 3))

# ── the body: ten-sided rings, two a bone, thick at the shoulders, thin at the tail ──
SIDES = 10
def girth(f):                                  # f: joints from the head
    if f < 3: return 6.2 + 0.5 * f
    if f < 10: return 7.7
    return 7.7 * (1 - ((f - 10) / (SPINE - 9.2)) ** 1.35) + 0.5
rings = []
f = 0.0
while f <= SPINE - 1 + 1e-6: rings.append(f); f += 0.5
for k in range(len(rings) - 1):
    fa, fb = rings[k], rings[k + 1]; za, zb = -STEP * fa, -STEP * fb; ra, rb = girth(fa), girth(fb)
    wa, wb = spineW(za), spineW(zb)
    for s in range(SIDES):
        a0, a1 = 2 * math.pi * (s - .5) / SIDES, 2 * math.pi * (s + .5) / SIDES
        p = [ringPt(za, ra * .92, ra * 1.06, 0, a0, .12), ringPt(za, ra * .92, ra * 1.06, 0, a1, .12),
             ringPt(zb, rb * .92, rb * 1.06, 0, a1, .12), ringPt(zb, rb * .92, rb * 1.06, 0, a0, .12)]
        quad(p[0], p[1], p[2], p[3], shade(math.cos((a0 + a1) / 2), int(fa), s), ws=[wa, wa, wb, wb])
# the ridge: a thorn a bone, leaning back, longest over the shoulders
for i in range(2, SPINE - 2):
    r = girth(i); h = (6.5 if i < 14 else 6.5 * (SPINE - i) / 12.0) * (1.0 if i % 2 else .72)
    z = -STEP * i
    spike((0, r * .95, z), (0, r + h, z - 3.6), .85, SPIKE, spineW(z))

def fan(root, ends, bone, dip=.28, col=FIN, thick=.5, w=None):
    """A webbed fin: rays from the root to each end, the web's edge scooped in between them"""
    w = w or [(bone, 1.0)]
    for e in ends:
        spike(root, tuple(r + (x - r) * 1.12 for r, x in zip(root, e)), thick, RAY, w)
    for j, (a, b) in enumerate(zip(ends, ends[1:])):
        m = tuple((x + y) / 2 for x, y in zip(a, b)); m = tuple(x + (r - x) * dip for x, r in zip(m, root))
        n = tuple((r + x) / 2 for r, x in zip(root, m))
        c0, c1 = mix(col, BACK, .30), mix(col, RAY, .10 * (j % 2))
        half = lambda q: tuple((r + x) / 2 for r, x in zip(root, q))
        ha, hb = half(a), half(b)
        for t, c in (((root, ha, n), c0), ((root, n, hb), c0), ((ha, a, m), c1), ((ha, m, n), c1), ((n, m, b), c1), ((n, b, hb), c1)): two(*t, c, w)
# flippers behind the neck, small ones further down, and the tail's fan
for sx in (1, -1):
    for i, size in ((5, 17.0), (15, 9.0)):
        r = girth(i); z = -STEP * i; root = (sx * r * .8, -r * .45, z)
        fan(root, [(root[0] + sx * size * math.cos(a) * .95, root[1] - size * .42, root[2] - size * math.sin(a)) for a in (.1, .55, 1.0, 1.45)], i, w=spineW(z), thick=.55)
zt = -STEP * (SPINE - 1) + 3
fan((0, 0, zt), [(0, 15 * math.sin(a), zt - 17 * math.cos(a)) for a in (-1.15, -.7, -.25, .25, .7, 1.15)], SPINE - 1, thick=.5)

# ── the head: a deep, blunt fish's, its brow high, the upper jaw short, the lower one out past it ──
H = [(0, 1.0)]
#        z     half w  top    bottom (the upper half stops at the mouth's line)
prof = [(-6.0, 6.0,  7.0, -6.6), (-1.0, 8.2, 10.4, -8.6), (5.0, 8.8, 11.6, -8.4), (11.0, 8.2, 11.0, -3.2), (16.0, 6.6, 8.6, -2.6), (20.0, 4.6, 5.0, -2.2), (22.0, 2.2, 1.6, -1.8)]
def headRing(q):
    z, w, t, b = q; m, hh = (t + b) / 2, (t - b) / 2
    return [ringPt(z, w, hh, m, 2 * math.pi * (s + .5) / 12) for s in range(12)]
hr = [headRing(q) for q in prof]
for k in range(len(hr) - 1):
    for s in range(12):
        c = math.cos(2 * math.pi * (s + 1) / 12); under = k >= 2 and c < -.6
        col = GUM if under else mix(BELLY, SIDE, .35) if c < -.5 else SIDE if c < .3 else BACK
        a, b, c1, d = hr[k][s], hr[k][(s + 1) % 12], hr[k + 1][(s + 1) % 12], hr[k + 1][s]
        quad(b, a, d, c1, mix(col, (255, 210, 170), .07 * ((k * 5 + s * 3) % 3)), H)
cap(hr[-1], mix(SIDE, BELLY, .3), H, True); cap(hr[0], BACK, H, False)
# the lower jaw: a scoop on its own bone, pale, the chin jutting
J = [(JAW, 1.0)]
jp = [(3.0, 7.4, -3.6, -8.8), (10.0, 7.4, -4.0, -8.8), (17.0, 6.0, -3.8, -8.2), (22.5, 4.0, -2.8, -6.8), (25.0, 1.8, -2.4, -4.8)]
jr = []
for z, w, t, b in jp:
    jr.append([(-w, t, z), (-w * .82, (t + b) / 2 - .8, z), (-w * .35, b, z), (w * .35, b, z), (w * .82, (t + b) / 2 - .8, z), (w, t, z)])
for k in range(len(jr) - 1):
    for s in range(5): quad(jr[k][s], jr[k][s + 1], jr[k + 1][s + 1], jr[k + 1][s], mix(BELLY, SIDE, .12 * (abs(s - 2) + k % 2)), J)
    quad(jr[k][5], jr[k][0], jr[k + 1][0], jr[k + 1][5], GUM, J)
cap(jr[-1], BELLY, J, False)
# teeth: long and uneven, below from the jaw, above from the lip
for sx in (1, -1):
    for i, z in enumerate((11.0, 14.0, 17.0, 20.0, 22.8)):
        w = 7.2 - max(0, z - 10) * .30
        spike((sx * w * .93, -3.6, z), (sx * w * .84, -3.6 + (3.6 if i % 2 else 2.6), z + .4), .55, TOOTH, J)
    for i, z in enumerate((12.5, 15.4, 18.2, 20.6)):
        w = 7.6 - max(0, z - 11) * .46
        spike((sx * w * .86, -2.0, z), (sx * w * .82, -2.0 - (3.4 if i % 2 else 2.4), z + .3), .5, TOOTH, H)
# the eyes: big glassy balls in a pale rim, a glint on each
for sx in (1, -1):
    ball((sx * 6.9, 5.2, 11.6), 3.2, (150, 96, 66), H)
    ball((sx * 7.7, 5.3, 12.1), 2.95, (22, 26, 44), H, glint=lambda d: (232, 244, 255) if d[1] > 1.0 and d[2] > .2 and d[1] < 2.4 and d[0] * sx > .6 else (54, 74, 112) if d[1] < -1.0 else (20, 22, 38))
# whiskers from the chin's corners
for sx in (1, -1):
    pts = [(sx * 6.4, -6.0, 8.0), (sx * 9.6, -9.8, 4.0), (sx * 11.6, -12.6, -3.0), (sx * 11.2, -14.0, -11.0)]
    for i in range(3): spike(pts[i], tuple(a + (b - a) * 1.12 for a, b in zip(pts[i], pts[i + 1])), 1.0 - .22 * i, SPIKE, J)
# the crown of four tall spines, the big fans, the gill fins under them
C = [(CREST, 1.0)]
for i, (z, h) in enumerate(((5.5, 19.0), (1.0, 23.0), (-3.5, 21.0), (-7.5, 14.0))): spike((0, 9.0, z), (0, 9.0 + h, z - 2.5 - 1.5 * i), 1.25, SPIKE, C)
for sx, big, gill in ((1, FIN_L, GILL_L), (-1, FIN_R, GILL_R)):
    r = (sx * 7.5, 3.0, -3.0)
    fan(r, [(r[0] + sx * 27 * math.cos(a) * .72, r[1] + 27 * math.sin(a), r[2] - 27 * math.cos(a) * .70) for a in (-.12, .22, .56, .92)], big, dip=.36, thick=.95)
    g = (sx * 7.5, -4.5, -1.0)
    fan(g, [(g[0] + sx * 14 * math.cos(a) * .7, g[1] + 14 * math.sin(a), g[2] - 14 * math.cos(a) * .72) for a in (-.85, -.4, .05)], gill, dip=.3, thick=.55)

write(OUT, bones)
