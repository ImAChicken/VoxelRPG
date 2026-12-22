"""Shared by the chain bodies' models (tools/gen_sea_serpent.py, tools/gen_moon_serpent.py): flat-shaded triangles skinned
to a line of bones lying along -z, joint i at z = -step i, and the .vmon file they're written to. One unit is one voxel.
(Claude, 2026-12-22, out of gen_sea_serpent.py)"""
import math, struct
verts = []                       # (position, normal, colour, weights, tag)
LINE = [26, 9.0]                 # joints, step: set by the model first
def line(joints, step): LINE[:] = [joints, step]
def sub(a, b): return tuple(x - y for x, y in zip(a, b))
def cross(a, b): return (a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0])
def tri(a, b, c, col, w, tag=0):
    """w: one weight list for all, or one a corner: [(bone, share), ...]. tag: 1 lit in one colour when the body's lit up
    (render/CharacterRenderer.cpp aTag), 3 its own colours shining through the dark"""
    n = cross(sub(b, a), sub(c, a)); L = math.sqrt(sum(x*x for x in n))
    if L < 1e-6: return
    n = tuple(x / L for x in n)
    ws = w if isinstance(w[0], list) else [w, w, w]
    for p, q in zip((a, b, c), ws): verts.append((p, n, col, q, tag))
def quad(a, b, c, d, col, w=None, ws=None, tag=0):
    ws = ws or [w] * 4
    tri(a, b, c, col, [ws[0], ws[1], ws[2]], tag); tri(a, c, d, col, [ws[0], ws[2], ws[3]], tag)
def two(a, b, c, col, w, tag=0): tri(a, b, c, col, w, tag); tri(a, c, b, col, w if not isinstance(w[0], list) else [w[0], w[2], w[1]], tag)
def spineW(z):
    n, step = LINE
    f = max(0.0, min(n - 1.0, -z / step)); i = min(n - 2, int(f)); k = f - i
    k = k * k * (3 - 2 * k)
    return [(i, 1 - k), (i + 1, k)]
def mix(a, b, k): return tuple(int(round(x + (y - x) * k)) for x, y in zip(a, b))
def ringPt(z, w, h, y, a, narrow=0.0):
    s, c = math.sin(a), math.cos(a)
    return (s * w * (1 - narrow * max(0.0, c)), y + c * h, z)
def spike(base, tip, r, col, w, tag=0):
    d = sub(tip, base); ax = (1, 0, 0) if abs(d[0]) < abs(d[1]) + abs(d[2]) else (0, 1, 0)
    u = cross(d, ax); L = math.sqrt(sum(x*x for x in u)); u = tuple(x / L * r for x in u)
    v = cross(d, u); L = math.sqrt(sum(x*x for x in v)); v = tuple(x / L * r for x in v)
    c = [tuple(base[i] + u[i] * math.cos(t) + v[i] * math.sin(t) for i in range(3)) for t in (0, 2.0944, 4.18879)]
    for i in range(3): tri(c[i], c[(i + 1) % 3], tip, mix(col, (255, 255, 255), .08 * i), w, tag)
def cap(r, col, w, flip):
    m = tuple(sum(p[i] for p in r) / len(r) for i in range(3))
    for s in range(len(r)):
        a, b = r[s], r[(s + 1) % len(r)]
        tri(m, *((b, a) if flip else (a, b)), col, w)
def ball(c, r, col, w, n=8, m=5, glint=None):
    P = [[(c[0] + r * math.sin(math.pi * j / m) * math.cos(2 * math.pi * i / n), c[1] + r * math.cos(math.pi * j / m), c[2] + r * math.sin(math.pi * j / m) * math.sin(2 * math.pi * i / n)) for i in range(n)] for j in range(m + 1)]
    for j in range(m):
        for i in range(n):
            a, b, d, e = P[j][i], P[j][(i + 1) % n], P[j + 1][(i + 1) % n], P[j + 1][i]
            q = glint(tuple((a[k] + d[k]) / 2 - c[k] for k in range(3))) if glint else col
            tri(a, b, d, q, w); tri(a, d, e, q, w)
def ident(t=(0, 0, 0)): return [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, t[0], t[1], t[2], 1]
def write(path, bones):
    """bones: (name, parent, where it is at rest)"""
    assert len(bones) <= 64, 'the shader has 64'
    with open(path, 'wb') as o:
        o.write(b'VMON' + struct.pack('<II', 1, len(bones)))
        for name, par, at in bones:
            n = name.encode(); p = bones[par][2] if par >= 0 else (0, 0, 0)
            o.write(struct.pack('<B', len(n)) + n + struct.pack('<i', par) + struct.pack('<16f', *ident()))
            o.write(struct.pack('<10f', at[0] - p[0], at[1] - p[1], at[2] - p[2], 0, 0, 0, 1, 1, 1, 1))
            o.write(struct.pack('<16f', *ident((-at[0], -at[1], -at[2]))))
        o.write(struct.pack('<I', len(verts)))
        for p, n, col, w, tag in verts:
            w = (sorted(w, key=lambda x: -x[1]) + [(0, 0)] * 4)[:4]
            q = [int(round(255 * x[1])) for x in w]; q[0] += 255 - sum(q)
            o.write(struct.pack('<3f3bB4B4B4B', *p, *[int(round(127 * x)) for x in n], 0, *[max(0, min(255, c)) for c in col], tag, *[x[0] for x in w], *q))
        lo = [min(v[0][i] for v in verts) for i in range(3)]; hi = [max(v[0][i] for v in verts) for i in range(3)]
        o.write(struct.pack('<6f', *lo, *hi) + struct.pack('<I', 0))
    print('%s: %d bones, %d triangles, %.0f long' % (path.replace('\\', '/').split('/')[-1], len(bones), len(verts) // 3, hi[2] - lo[2]))
