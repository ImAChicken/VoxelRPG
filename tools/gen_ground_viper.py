#!/usr/bin/env python3
"""The ground viper's model (Eddie, 2026-12-22, from a photo of a green bush viper: "I want a ground viper as well ... A
smaller snake that attacks from the ground"). Our own shapes, made here: a dark skin under rows of keeled leaf-shaped scales,
each a raised kite with yellow at its edges, and a broad arrow of a head.

    python3 tools/gen_ground_viper.py           writes data/models/monsters/ground_viper.vmon, and swarm_viper.vmon: the
                                                small one the viper swarm and the viper ball are made of, fewer scales, a third of the triangles

At rest it lies straight along -z from its head, as the serpents do (gen_sea_serpent.py): joint i at z = -2.08 i, a unit a
voxel. Bones: s0 .. s21, jaw, tongue. Keep SPINE and STEP the same as npcs.toml ground_viper's chain.
(Claude, 2026-12-22)"""
import math, os, random, subprocess, sys
from serpent_shapes import *
SMALL = '--small' in sys.argv
SPINE, STEP, SIZE = 22, 2.6, .56 if SMALL else .8
OUT = os.path.join(os.path.dirname(__file__), '..', 'data', 'models', 'monsters', 'swarm_viper.vmon' if SMALL else 'ground_viper.vmon')
line(SPINE, STEP); R = random.Random(7)
GREEN, TEAL, LIME, YELLOW, BELLY, DARK = (88, 156, 92) if SMALL else (104, 176, 108), (74, 140, 116) if SMALL else (92, 168, 134), (158, 200, 104), (216, 214, 96), (212, 210, 132), (20, 38, 30)
PINK, FANG, IRIS, SLIT = (206, 116, 124), (246, 242, 222), (206, 190, 70), (14, 16, 14)
bones = [('s%d' % i, i - 1, (0.0, 0.0, -STEP * i)) for i in range(SPINE)]
JAW, TONGUE = SPINE, SPINE + 1
bones += [('jaw', 0, (0, -.35, .6)), ('tongue', 0, (0, -.35, 4.2))]
END = SPINE - 1
def girth(f): return girth0(f) * (1.22 if SMALL else 1.0)         # (stouter small: it's seen from further off)
def girth0(f):
    if f < 2: return .95 + .12 * f                                   # (a thin neck behind a broad head)
    if f < 8: return 1.19 + .46 * math.sin((f - 2) / 6 * math.pi / 2)
    return 1.65 * (1 - ((f - 8) / (END - 7.6)) ** 1.7) + .16
def at(f, a, out=0.0):
    r = girth(f) + out; s, c = math.sin(a), math.cos(a)
    return (s * r * 1.06, c * r * .92, -STEP * f)
# ── the skin: a dark tube, its belly pale ──
SIDES = 6 if SMALL else 8; f = 0.0; step = 1.0 if SMALL else .5
while f < END - 1e-6:
    g = min(END, f + step); wa, wb = spineW(-STEP * f), spineW(-STEP * g)
    for s in range(SIDES):
        a0, a1 = 2 * math.pi * (s - .5) / SIDES, 2 * math.pi * (s + .5) / SIDES; c = math.cos((a0 + a1) / 2)
        quad(at(f, a0), at(f, a1), at(g, a1), at(g, a0), mix(BELLY, (160, 160, 96), .3 * (int(f * 2) % 2)) if c < -.6 else DARK, ws=[wa, wa, wb, wb])
    f = g
spike((0, 0, -STEP * END), (0, 0, -STEP * END - 1.8), .17, YELLOW, spineW(-STEP * END))
# ── the scales: rows round its back and sides, each row turned half a scale from the last, tips lifted over the next ──
def scale(f, a, half, length, k, tone):
    """root at f, its tip `length` joints further back; `half` its half width (radians)"""
    m = f + length * .52; t = min(f + length, END - .02)
    root, tip, left, right, keel = at(f, a, .02), at(t, a, .20 * k), at(m, a - half, .02), at(m, a + half, .02), at(m, a, .22 * k)
    w = [spineW(-STEP * x) for x in (f, t, m)]; dull = mix(tone, DARK, .16); edge = mix(tone, YELLOW, .62)
    tri(root, keel, left, tone, [w[0], w[2], w[2]]); tri(root, right, keel, dull, [w[0], w[2], w[2]])
    tri(left, keel, tip, mix(edge, (255, 255, 255), .08), [w[2], w[2], w[1]]); tri(keel, right, tip, mix(edge, DARK, .08), [w[2], w[2], w[1]])
row, f = 0, .35
while f < END - 1.0:
    thin = girth(f) / 1.65; n = (6 if thin > .72 else 5 if thin > .42 else 3) if SMALL else 10 if thin > .72 else 8 if thin > .42 else 5; span = 4.15               # (belly left bare)
    L = (.55 + .42 * thin) * (1.8 if SMALL else 1)
    for i in range(n - (row % 2)):
        a = -span / 2 + span * (i + .5 + .5 * (row % 2)) / n
        tone = mix(mix(GREEN, TEAL, R.random()), LIME, min(1, abs(a) / 2.2) ** 2 * .75)
        scale(f, a, span / n * .47, L * 1.12, thin ** .5, mix(tone, DARK, .10 * R.random()))
    f += L * .62; row += 1
# ── the head: broad at the back, flat, coming to a blunt nose ──
H = [(0, 1.0)]
#        z     half w  top   bottom
prof = [(-1.6, 1.0, 1.0, -.95), (-.6, 2.1, 1.45, -1.05), (.6, 2.75, 1.65, -1.0), (2.0, 2.6, 1.7, -.42), (3.6, 1.95, 1.45, -.34), (5.0, 1.35, 1.0, -.3), (5.9, .85, .55, -.25)]
def headRing(q):
    z, w, t, b = q; m, hh = (t + b) / 2, (t - b) / 2
    out = []
    for s in range(12):
        a = 2 * math.pi * (s + .5) / 12; x, y = math.sin(a), math.cos(a)
        out.append((math.copysign(abs(x) ** .8, x) * w, m + math.copysign(abs(y) ** .75, y) * hh, z))
    return out
hr = [headRing(q) for q in prof]
for k in range(len(hr) - 1):
    for s in range(12):
        c = math.cos(2 * math.pi * (s + 1) / 12); under = k >= 2 and c < -.6
        lip = -.6 <= c < -.1
        col = PINK if under else BELLY if c < -.6 else mix(YELLOW, LIME, .35) if lip else mix(mix(GREEN, TEAL, R.random()), LIME, .15 + .25 * (s % 2))
        a, b, d, e = hr[k][s], hr[k][(s + 1) % 12], hr[k + 1][(s + 1) % 12], hr[k + 1][s]
        quad(b, a, e, d, mix(col, DARK, .05 * R.randrange(3)) if not under else col, H)
cap(hr[-1], mix(LIME, YELLOW, .4), H, True); cap(hr[0], DARK, H, False)
# small scales over the crown, laid back like the body's
for r, z in enumerate((3.4, 1.4, -.5) if SMALL else (4.6, 3.7, 2.8, 1.9, 1.0, .1, -.7)):
    i = max(j for j in range(len(prof)) if prof[j][0] <= z); p, q = prof[i], prof[min(i + 1, len(prof) - 1)]; k = (z - p[0]) / max(1e-3, q[0] - p[0])
    w, t = p[1] + (q[1] - p[1]) * k, p[2] + (q[2] - p[2]) * k; n = 3 if r < 2 else 5 if r < 6 else 4
    for i in range(n - (r % 2)):
        x = (-1 + 2 * (i + .5 + .5 * (r % 2)) / n) * w * .78; y = t * (1 - .35 * (x / w) ** 2) + .02; h = w * .78 / n * .95
        tone = mix(mix(GREEN, TEAL, R.random()), LIME, .3 * R.random()); T, K = (x * 1.02, y + .20, z - 1.05), (x, y + .22, z - .35)
        root, left, right = (x, y, z + .25), (x - h, y - .12, z - .35), (x + h, y - .12, z - .35)
        tri(root, K, left, tone, H); tri(root, right, K, mix(tone, DARK, .14), H); tri(left, K, T, mix(tone, YELLOW, .6), H); tri(K, right, T, mix(tone, YELLOW, .5), H)
# a hood over each eye, and the eye: yellow with an upright slit
for sx in (1, -1):
    e = (sx * 1.72, .74, 3.15)
    ball(e, .68, IRIS, H, n=5 if SMALL else 8, m=3 if SMALL else 5)
    if True:
        p = list(((e[0] + sx * .53, e[1] + .46, e[2] + .16), (e[0] + sx * .72, e[1], e[2] + .26), (e[0] + sx * .53, e[1] - .46, e[2] + .16), (e[0] + sx * .74, e[1], e[2] + .04)))
        two(p[0], p[1], p[2], SLIT, H); two(p[0], p[2], p[3], SLIT, H)
    tri(*(((sx * 1.2, 1.55, 2.2), (sx * 2.25, 1.15, 2.7), (sx * 1.75, 1.32, 4.1)) if sx < 0 else ((sx * 2.25, 1.15, 2.7), (sx * 1.2, 1.55, 2.2), (sx * 1.75, 1.32, 4.1))), mix(GREEN, YELLOW, .45), H)
    spike((sx * .45, .5, 5.75), (sx * .5, .46, 6.05), .14, DARK, H)
    spike((sx * .72, -.3, 4.6), (sx * .66, -1.12, 4.1), .2, FANG, H)           # the fangs, folded down over the lip as it opens
# the lower jaw, pink inside, and the forked tongue
J = [(JAW, 1.0)]
jp = [(-.2, 2.35, -.42, -1.2), (1.8, 2.3, -.5, -1.2), (3.6, 1.7, -.45, -1.05), (5.0, 1.1, -.4, -.85), (5.7, .5, -.38, -.65)]
jr = [[(-w, t, z), (-w * .8, (t + b) / 2 - .15, z), (-w * .35, b, z), (w * .35, b, z), (w * .8, (t + b) / 2 - .15, z), (w, t, z)] for z, w, t, b in jp]
for k in range(len(jr) - 1):
    for s in range(5): quad(jr[k][s], jr[k][s + 1], jr[k + 1][s + 1], jr[k + 1][s], mix(BELLY, YELLOW, .3 * (abs(s - 2) % 2) + .12 * (k % 2)), J)
    quad(jr[k][5], jr[k][0], jr[k + 1][0], jr[k + 1][5], PINK, J)
cap(jr[-1], YELLOW, J, False)
G = [(TONGUE, 1.0)]
spike((0, -.35, 3.4), (0, -.35, 5.4), .11, (150, 30, 44), G)
for sx in (1, -1): spike((0, -.35, 5.1), (sx * .42, -.28, 6.5), .09, (150, 30, 44), G)
# (made at 2.6 voxels a joint, worn at SIZE of that: npcs.toml has the size it's worn at)
verts[:] = [(tuple(x * SIZE for x in p), n, c, w, t) for p, n, c, w, t in verts]
write(OUT, [(n, p, tuple(x * SIZE for x in at)) for n, p, at in bones])
if not SMALL: subprocess.run([sys.executable, os.path.abspath(__file__), '--small'], check=True)
