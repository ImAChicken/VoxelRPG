# The avatar tops (T-shirt, striped tee, flannel): generated for every base from its own body and written into
# data/avatars. Run after export_avatars.py (which rewrites avatar.vav and avatars.toml without them):
#   python3 add_shirts.py data/avatars
# Needs numpy, scipy, scikit-image, Pillow and Blender's Python module (pip install bpy) for smoothing and reducing.
#
# What it does per base (drape.py makes the shape):
#   - the shirt hangs from the shoulders, chest and bust instead of following the skin back in, sleeves flare toward
#     the opening; the flannel has long sleeves, a shirt-tail hem and a collar open at the front;
#   - weights blended from the skin under each point and smoothed over the shirt (the front below the bust moves as
#     one panel); the skin it covers gets a hide bit (and the shorts' and skirt's points under it too);
#   - a 256 × 256 colour-key texture per shirt (keys I main, D stripes / plaid bands, W thin lines, L darkest, H buttons),
#     the pattern painted in metres so it's the same size on every base; the [wear.*] colour presets in avatars.toml.
import sys, os, re, math, struct, numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy, bmesh
from mathutils import Vector
from mathutils.bvhtree import BVHTree
from scipy.spatial import cKDTree
import scipy.sparse as sp_
from PIL import Image
from drape import make_shirt

OUT = sys.argv[-1]
BASES = ['zzz', 'thick', 'young', 'buff']
# name → shape settings (metres; hem from the pelvis joint; sleeve: 1 at the elbow, 2 at the wrist), hide bit, colours
SHIRTS = {
    'Tee':        dict(hem=-0.04, taper=0.10, gap=0.006, arm_gap=0.009, flare=0.018, sleeve=0.42, neck_w=0.022, neck_z=0.055, neck_dip=0.035, bit=4),
    'StripedTee': dict(hem=-0.03, taper=0.12, gap=0.006, arm_gap=0.008, flare=0.014, sleeve=0.40, neck_w=0.030, neck_z=0.05, neck_dip=0.02, bit=8),
    'Flannel':    dict(hem=-0.065, taper=0.07, gap=0.009, arm_gap=0.011, flare=0.010, sleeve=1.85, blend=0.010, neck_w=0.016, neck_z=0.06, neck_dip=0.075,
                       tail=0.025, collar=True, bit=16),
}
PRESETS = {   # [name, I, D, W, L]; accent = H (buttons)
    'Tee': ('#d8d2c2', [['White', '#eeeeea', '#cfcfc9', '#ffffff', '#3a3a40'], ['Black', '#2a282e', '#1c1b20', '#4a4850', '#0e0d10'],
                        ['Heather grey', '#a9a9ad', '#8c8c92', '#c8c8cc', '#3e3e44'], ['Navy', '#2b3456', '#1f2742', '#47507a', '#11152a'],
                        ['Red', '#b8323a', '#94262d', '#d8656b', '#3a0f14'], ['Mustard', '#d9a930', '#b48a22', '#efcf74', '#4a3810'],
                        ['Sage', '#9cb39a', '#7f977d', '#c4d6c2', '#2f3d2e']]),
    'StripedTee': ('#d8d2c2', [['Navy stripe', '#f0ede4', '#26345f', '#ffffff', '#121a33'], ['Red stripe', '#f3eee6', '#b8323a', '#ffffff', '#3a0f14'],
                               ['Black stripe', '#efefec', '#26242b', '#ffffff', '#0d0c10'], ['Green stripe', '#efe9d8', '#3f6b4a', '#ffffff', '#1c2f21'],
                               ['Pink stripe', '#fbf3f4', '#e48aa6', '#ffffff', '#6a3a4f'], ['Mustard stripe', '#f3efe2', '#cf9e2b', '#ffffff', '#4a3810']]),
    'Flannel': ('#ddd5c4', [['Red', '#b02428', '#781619', '#d8786e', '#22161a'], ['Blue', '#2f5f9e', '#1d3b66', '#8fb4e0', '#111a2a'],
                            ['Green', '#3f7a4a', '#24492b', '#9cc79f', '#0f1d12'], ['Grey', '#8a8a90', '#55555c', '#d2d2d6', '#1c1c20'],
                            ['Yellow', '#d9b13a', '#8a6a1c', '#f3e3a0', '#2a2010'], ['Purple', '#6e4a96', '#43295f', '#c3a9e0', '#1a1024']]),
}
JOINTS = ['root', 'pelvis', 'spine_01', 'spine_02', 'spine_03', 'clavicle_l', 'upperarm_l', 'lowerarm_l', 'hand_l', 'clavicle_r', 'upperarm_r',
          'lowerarm_r', 'hand_r', 'neck_01', 'Head', 'thigh_l', 'calf_l', 'foot_l', 'ball_l', 'thigh_r', 'calf_r', 'foot_r', 'ball_r']
KEY = {'I': (0, 160, 255), 'D': (0, 60, 140), 'W': (255, 255, 255), 'L': (0, 0, 0), 'H': (255, 255, 0)}
TEX = 256

# ── the .vav file (export_avatars.py pack_mesh): glTF axes, Y up, +Z front ──
REC = np.dtype([('p', '<f4', 3), ('n', 'i1', 3), ('h', 'u1'), ('uv', '<u2', 2), ('b', 'u1', 4), ('w', 'u1', 4)])
KIND = {'body': 0, 'face': 1, 'cap': 2, 'hair': 3, 'shoes': 4, 'wear': 5}
def read_vav(path):
    b = open(path, 'rb').read(); assert b[:4] == b'VAV1'
    o = 4; nj = struct.unpack_from('<I', b, o)[0]; o += 4; head_end = o + nj * struct.calcsize('<24si3f')
    joints = []
    for i in range(nj):
        nm, par, x, y, z = struct.unpack_from('<24si3f', b, o); o += struct.calcsize('<24si3f'); joints.append((nm.split(b'\0')[0].decode(), par, (x, y, z)))
    head = b[:head_end]
    n = struct.unpack_from('<I', b, o)[0]; o += 4; meshes = []
    for i in range(n):
        name, kind, tex, nv, ni = struct.unpack_from('<32sB3x32sII', b, o); o += struct.calcsize('<32sB3x32sII')
        r = np.frombuffer(b, REC, nv, o).copy(); o += nv * REC.itemsize
        idx = np.frombuffer(b, '<u4', ni, o).copy(); o += ni * 4
        meshes.append(dict(name=name.split(b'\0')[0].decode(), kind=kind, tex=tex.split(b'\0')[0].decode(), r=r, idx=idx))
    return head, joints, meshes
def write_vav(path, head, meshes):
    blob = bytearray(head) + struct.pack('<I', len(meshes))
    for m in meshes:
        blob += struct.pack('<32sB3x32sII', m['name'].encode()[:31], m['kind'], m['tex'].encode()[:31], len(m['r']), len(m['idx']))
        blob += m['r'].tobytes() + np.asarray(m['idx'], '<u4').tobytes()
    open(path, 'wb').write(bytes(blob))
def gl2bl(p): p = np.asarray(p, float); return np.c_[p[:, 0], -p[:, 2], p[:, 1]]
def bl2gl(p): p = np.asarray(p, float); return np.c_[p[:, 0], p[:, 2], -p[:, 1]]

# ── the pattern, painted per texel from its place on the shirt in metres (x round, y down) ──
def pattern(name, x, y, region):
    if name == 'Tee': return 'I'
    if name == 'StripedTee': return 'D' if (y % 0.05) < 0.025 else 'I'
    # flannel: a 0.12 m check, dark bands, darkest where they cross, thin light lines; the button strip down the front
    if region == 'torso' and abs(x) < 0.013:
        if abs(x) > 0.010: return 'L'
        if abs(x) < 0.004 and (y % 0.075) < 0.008: return 'H'
        return 'D'
    bx = (x % 0.12) < 0.045; by = (y % 0.12) < 0.045
    if bx and by: return 'L'
    if (x % 0.12) - 0.075 in (0,) or 0.074 < (x % 0.12) < 0.081 or 0.074 < (y % 0.12) < 0.081: return 'W' if not (bx or by) else 'D'
    return 'D' if (bx or by) else 'I'
# where each region sits in the texture (0..1, v down) and how many texture units a metre is
TORSO_U = (0.01, 0.63); SL_U = {'l': (0.655, 0.815), 'r': (0.83, 0.99)}; COLLAR_V = (0.86, 0.98); K = 0.66
def paint(name, ytop_m):
    im = np.zeros((TEX, TEX, 3), np.uint8)
    for py in range(TEX):
        for px in range(TEX):
            u, v = (px + 0.5) / TEX, (py + 0.5) / TEX
            if u <= TORSO_U[1] + 0.02:   # (a little past the torso's end: faces across the back seam reach in)
                c = pattern(name, (u - (TORSO_U[0] + TORSO_U[1]) / 2) / K, (v - 0.02) / K, 'torso')
            elif v >= COLLAR_V[0]: c = 'I' if name != 'Flannel' else pattern(name, u / K, v / K, 'collar')
            else:
                side = 'l' if u < 0.8225 else 'r'; a, b = SL_U[side]
                c = pattern(name, (u - a) / (b - a) * 2 * math.pi * 0.05, (v - 0.02) / K, 'sleeve')
            im[py, px] = KEY[c]
    return Image.fromarray(im)

def build(base, name, D, head, joints, meshes):
    names = [j[0] for j in joints]; rest = gl2bl([j[2] for j in joints]); par = [j[1] for j in joints]
    J = {n: i for i, n in enumerate(names)}
    M = {}
    for m in meshes:
        if m['name'] in ('body', 'face') or m['kind'] in (KIND['body'], KIND['face']):
            M['body' if m['kind'] == KIND['body'] else 'face'] = dict(P=gl2bl(m['r']['p']), N=gl2bl(m['r']['n'].astype(float) / 127),
                                                                      B=m['r']['b'].astype(int), W=m['r']['w'].astype(float) / 255, idx=m['idx'].reshape(-1, 3).astype(np.int64))
    r = make_shirt(names, rest, M, D)
    # smooth the voxel steps, gentle folds where it hangs off the skin, reduce
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bm = bmesh.new(); vv = [bm.verts.new(p) for p in r['V']]
    for f in r['F']:
        try: bm.faces.new((vv[f[0]], vv[f[1]], vv[f[2]]))
        except ValueError: pass
    bm.verts.ensure_lookup_table()
    ls = bm.verts.layers.float.new('s'); la = bm.verts.layers.int.new('arm'); lf = bm.verts.layers.float.new('free')
    for v, s, a, fr in zip(bm.verts, r['s'], r['arm'], r['free']): v[ls] = s; v[la] = int(a); v[lf] = fr
    for it in range(6): bmesh.ops.smooth_vert(bm, verts=[v for v in bm.verts if not v.is_boundary], factor=0.5, use_axis_x=True, use_axis_y=True, use_axis_z=True)
    bm.normal_update()
    cy = rest[J['spine_02']][1]
    for v in bm.verts:
        if v[la]: continue
        fr = min(max(v[lf], 0.0), 0.03)
        if fr > 0.002: v.co += v.normal * (0.30 * fr * math.cos(math.atan2(v.co.x, -(v.co.y - cy)) * 11 + v.co.z * 6))
    me = bpy.data.meshes.new('shirt'); bm.to_mesh(me); bm.free()
    ob = bpy.data.objects.new('shirt', me); bpy.context.collection.objects.link(ob); bpy.context.view_layer.objects.active = ob
    d = ob.modifiers.new('dec', 'DECIMATE'); d.ratio = 5000 / max(1, len(me.polygons)); bpy.ops.object.modifier_apply(modifier='dec')
    me = ob.data
    out = sum(np.dot(np.array(p.normal[:2]), np.array(p.center[:2]) - np.array([0, cy])) for p in me.polygons)
    if out < 0:
        for p in me.polygons: p.flip()
    me.update()
    SV = np.array([v.co[:] for v in me.vertices]); NS = len(SV)
    sA = np.array([me.attributes['s'].data[i].value for i in range(NS)]); aA = np.array([me.attributes['arm'].data[i].value for i in range(NS)])
    F = [list(p.vertices) for p in me.polygons]
    # the collar: a fold-over band from the neckline, open at the front
    if D.get('collar'):
        nk = rest[J['neck_01']]
        bm = bmesh.new(); bm.from_mesh(me); bm.verts.ensure_lookup_table()
        la_ = bm.verts.layers.int['arm']
        bnd = [v for v in bm.verts if v.is_boundary and v.co.z > rest[J['spine_03']][2] - 0.02 and not v[la_]]
        bnd.sort(key=lambda v: math.atan2(v.co.x - nk[0], -(v.co.y - nk[1])))
        start = len(SV); ring = []
        for v in bnd:
            dd = np.array([v.co.x - nk[0], v.co.y - nk[1], 0.0]); dd /= np.linalg.norm(dd) + 1e-9
            ring.append(np.array(v.co[:]) + dd * 0.028 + np.array([0, 0, -0.002]))
        ang = [math.atan2(v.co.x - nk[0], -(v.co.y - nk[1])) for v in bnd]
        bidx = [v.index for v in bnd]
        bm.free()
        SV = np.r_[SV, np.array(ring)]; sA = np.r_[sA, np.zeros(len(ring))]; aA = np.r_[aA, np.zeros(len(ring), int)]
        collar_faces = []
        for i in range(len(bnd)):
            j = (i + 1) % len(bnd)
            if abs(ang[i]) < 0.35 or abs(ang[j]) < 0.35 or abs(ang[i] - ang[j]) > 1.0: continue
            collar_faces.append([bidx[i], bidx[j], start + j, start + i])
        cang = {bidx[i]: ang[i] for i in range(len(bnd))}; cang.update({start + i: ang[i] for i in range(len(bnd))})
    else: collar_faces = []; cang = {}
    NS = len(SV)
    # weights: from the skin near each point (not head, hands, calves, feet), smoothed over the shirt (sleeves less)
    BP, BB, BW, dom = M['body']['P'], M['body']['B'], M['body']['W'], r['dom']
    okb = np.array([x not in ('Head', 'neck_01', 'hand_l', 'hand_r', 'calf_l', 'calf_r', 'foot_l', 'foot_r', 'ball_l', 'ball_r') for x in dom])
    tree = cKDTree(BP[okb]); BBk, BWk = BB[okb], BW[okb]
    Wt = np.zeros((NS, len(names))); dist, ii = tree.query(SV, k=12)
    for k in range(12):
        w = 1 / (dist[:, k] + 0.01) ** 2
        for c in range(4): np.add.at(Wt, (np.arange(NS), BBk[ii[:, k], c]), w * BWk[ii[:, k], c])
    Wt /= Wt.sum(1, keepdims=True)
    E = set()
    for f in F + collar_faces:
        for a in range(len(f)): E.add((f[a], f[(a + 1) % len(f)]))
    E = np.array(list(E))
    A_ = sp_.coo_matrix((np.ones(2 * len(E)), (np.r_[E[:, 0], E[:, 1]], np.r_[E[:, 1], E[:, 0]])), shape=(NS, NS)).tocsr()
    deg = np.asarray(A_.sum(1)).ravel() + 1e-9; passes = np.where(aA > 0, 2, 8)
    for it in range(8):
        Wn = (A_ @ Wt) / deg[:, None]; Wt = np.where((passes > it)[:, None], 0.5 * Wt + 0.5 * Wn, Wt)
    top = np.argsort(-Wt, 1)[:, :4]; tw = np.take_along_axis(Wt, top, 1); tw /= tw.sum(1, keepdims=True)
    # uv per corner (torso round the body, seam at the back; sleeves round each arm; the collar its own strip)
    ytop = SV[aA == 0][:, 2].max()
    def uv_of(vi, unwrap_ref=None):
        p = SV[vi]
        if aA[vi]:
            side = 'l' if p[0] >= 0 else 'r'
            A, B = rest[J['upperarm_' + side]], rest[J['lowerarm_' + side]]
            ax = (B - A) / np.linalg.norm(B - A); ref = np.array([0, -1.0, 0]); ref -= ax * (ref @ ax); ref /= np.linalg.norm(ref); oth = np.cross(ax, ref)
            q = p - A; ang = math.atan2(q @ oth, q @ ref); a, b = SL_U[side]
            return [a + (ang + math.pi) / (2 * math.pi) * (b - a), 0.02 + max(0.0, q @ ax) * K, ang]
        th = math.atan2(p[0], -(p[1] - cy))
        return [TORSO_U[0] + (th + math.pi) / (2 * math.pi) * (TORSO_U[1] - TORSO_U[0]), 0.02 + (ytop - p[2]) * K, th]
    corners = []   # (vertex, u, v) per face corner, then welded
    faces_out = []
    for f in F:
        uvs = [uv_of(vi) for vi in f]
        angs = [x[2] for x in uvs]
        if max(angs) - min(angs) > math.pi:   # across the back seam / the sleeve's seam: all to one side
            for x in uvs:
                if x[2] < 0: x[0] += (TORSO_U[1] - TORSO_U[0]) if not aA[f[0]] else (SL_U['l'][1] - SL_U['l'][0])
        faces_out.append([(vi, min(max(x[0], 0.0), 1.0), min(max(x[1], 0.0), 0.84)) for vi, x in zip(f, uvs)])
    nb = len(cang) // 2 if D.get('collar') else 0
    for f in collar_faces:
        def cuv(vi): a = cang[vi]; return 0.01 + (a + math.pi) / (2 * math.pi) * 0.98
        outer = set(range(len(SV) - nb, len(SV)))
        faces_out.append([(vi, cuv(vi), COLLAR_V[1] if vi in outer else COLLAR_V[0]) for vi in f])
    key = {}; P_, UV_, src = [], [], []; tris = []
    for f in faces_out:
        ids = []
        for vi, u, v in f:
            k = (vi, round(u, 5), round(v, 5))
            if k not in key: key[k] = len(src); src.append(vi); UV_.append((u, v))
            ids.append(key[k])
        for t in range(1, len(ids) - 1): tris.append((ids[0], ids[t], ids[t + 1]))
    src = np.array(src); UV_ = np.array(UV_)
    # normals: Blender's vertex normals for the shirt, the collar's from its faces
    me2 = bpy.data.meshes.new('n'); me2.from_pydata([tuple(p) for p in SV], [], [tuple(f) for f in F + collar_faces]); me2.update()
    NV = np.array([v.normal[:] for v in me2.vertices])
    rec = np.zeros(len(src), REC)
    rec['p'] = bl2gl(SV[src]); rec['n'] = np.clip(np.round(bl2gl(NV[src]) * 127), -127, 127)
    rec['uv'] = np.clip(np.round(UV_ * 65535), 0, 65535); rec['b'] = top[src]
    Wq = np.round(tw[src] * 255).astype(int); Wq[:, 0] += 255 - Wq.sum(1); rec['w'] = np.clip(Wq, 0, 255)
    # what it covers: the skin (and the shorts / skirt) under it, a ray out along their normal meets the shirt
    gb = BVHTree.FromPolygons([tuple(p) for p in SV], [tuple(f) for f in F])
    def covered(m, deep, sideways=False):
        P, N = gl2bl(m['r']['p']), gl2bl(m['r']['n'].astype(float) / 127); h = np.zeros(len(P), bool)
        for i, (p, n) in enumerate(zip(P, N)):
            n = Vector(n).normalized()
            if n.length > 0.5: h[i] = gb.ray_cast(Vector(p) - n * deep, n, deep + 0.08)[0] is not None
            if sideways and not h[i]:   # (a waistband's normals point up: is the point inside the shirt, seen from the spine?)
                d = Vector((p[0], p[1] - cy, 0.0))
                if d.length > 1e-6: h[i] = gb.ray_cast(Vector(p), d.normalized(), 0.15)[0] is not None
        return h
    cov = {}
    for m in meshes:
        if m['kind'] == KIND['body']:
            h = covered(m, 0.02); hd = np.isin(np.array(dom), ['Head', 'neck_01', 'hand_l', 'hand_r']); h &= ~hd; cov[m['name']] = h
        elif m['name'] in ('Shorts', 'Skirt'): cov[m['name']] = covered(m, 0.05, sideways=True)
    print('  %s %s: %d triangles, %d points; covers %d skin points' % (base, name, len(tris), len(src), int(cov.get('body', np.zeros(1)).sum())))
    return dict(name=name, kind=KIND['wear'], tex='wear_' + name, r=rec, idx=np.array(tris, '<u4').ravel()), cov, ytop

def main():
    for base in BASES:
        path = os.path.join(OUT, base, 'avatar.vav')
        if not os.path.exists(path): continue
        head, joints, meshes = read_vav(path)
        meshes = [m for m in meshes if m['name'] not in SHIRTS]
        for m in meshes:                       # (clear the shirts' hide bits, then set them afresh)
            if m['kind'] == KIND['body'] or m['name'] in ('Shorts', 'Skirt'): m['r']['h'] &= 0x03
        for name, D in SHIRTS.items():
            mesh, cov, _ = build(base, name, D, head, joints, meshes)
            for m in meshes:
                if m['name'] in cov: m['r']['h'] |= np.where(cov[m['name']], D['bit'], 0).astype(np.uint8)
            meshes.append(mesh)
        write_vav(path, head, meshes)
        print(base, 'avatar.vav written')
    for name in SHIRTS: paint(name, 0).save(os.path.join(OUT, 'wear_%s.png' % name))
    # the colour presets in avatars.toml (a block per shirt, replaced if there)
    tp = os.path.join(OUT, 'avatars.toml'); t = open(tp, encoding='utf-8').read()
    for name, (acc, ps) in PRESETS.items():
        block = (f'[wear.{name}]   # keys I main, D shade / stripes / plaid bands, W thin lines, L darkest, H buttons (add_shirts.py)\n'
                 f'accent = "{acc}"\npresets = [' + ', '.join('[' + ', '.join(f'"{x}"' for x in p) + ']' for p in ps) + ']   # [name, I, D, W, L]\n\n')
        t = re.sub(r'(?ms)^\[wear\.' + name + r'\][^\n]*\n.*?(?=^\[)', '', t)   # (the old block: its header line up to the next header)
        i = t.index('[[base]]'); t = t[:i] + block + t[i:]
    open(tp, 'w', encoding='utf-8').write(t)
    print('avatars.toml: presets for', ', '.join(SHIRTS))

if __name__ == '__main__':
    main()
