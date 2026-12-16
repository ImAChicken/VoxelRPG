# Hair bones for the avatar bases: chains down the hair that hangs free (below the ears, or well off the skull:
# long hair, side locks, ponytails, twin tails), the hair's points weighted to them, and spheres the hair stays out
# of (head, neck, chest, upper back, shoulders). The game swings the chains (character/HairSim.h).
#   python3 hair_bones.py data/avatars          → data/avatars/<base>/hair_bones.bin
# Run after export_avatars.py (it doesn't touch these files, but the hair meshes' points must be the same).
#
# File (little-endian): "VHB1", u32 spheres, per sphere { u8 joint, 3 pad, f32 x y z (model space, metres), f32 r },
# u32 rigs, per rig { char[32] mesh, u32 points, u32 chains, per chain { u8 joints, 3 pad, joints × f32 x y z },
# u32 links, per link { u8 chain a, u8 chain b, 2 pad } (neighbouring chains, kept their distance apart: the hair
# moves as a sheet, not loose strands), per point { u8 bone[4] (0 the head, k ≥ 1 hair bone k-1: the chains'
# segments in order), u8 weight[4] } }. ("VHB2"; "VHB1" had no links.)
import sys, os, struct, math, numpy as np

REC = np.dtype([('p', '<f4', 3), ('n', 'i1', 3), ('h', 'u1'), ('uv', '<u2', 2), ('b', 'u1', 4), ('w', 'u1', 4)])
HAIR, CAP, BODY, FACE = 3, 2, 0, 1
J = {n: i for i, n in enumerate(['root', 'pelvis', 'spine_01', 'spine_02', 'spine_03', 'clavicle_l', 'upperarm_l', 'lowerarm_l', 'hand_l',
                                  'clavicle_r', 'upperarm_r', 'lowerarm_r', 'hand_r', 'neck_01', 'Head', 'thigh_l', 'calf_l', 'foot_l',
                                  'ball_l', 'thigh_r', 'calf_r', 'foot_r', 'ball_r'])}
MAX_BONES = 40        # the shader's 64 skin matrices, less the body's 23 (and one spare)
SECTORS = 12

def read_vav(path):
    b = open(path, 'rb').read(); assert b[:4] == b'VAV1'
    o = 4; nj = struct.unpack_from('<I', b, o)[0]; o += 4; joints = []
    for i in range(nj):
        nm, par, x, y, z = struct.unpack_from('<24si3f', b, o); o += struct.calcsize('<24si3f'); joints.append(np.array([x, y, z]))
    n = struct.unpack_from('<I', b, o)[0]; o += 4; meshes = []
    for i in range(n):
        name, kind, tex, nv, ni = struct.unpack_from('<32sB3x32sII', b, o); o += struct.calcsize('<32sB3x32sII')
        r = np.frombuffer(b, REC, nv, o); o += nv * REC.itemsize
        idx = np.frombuffer(b, '<u4', ni, o); o += ni * 4
        meshes.append(dict(name=name.split(b'\0')[0].decode(), kind=kind, P=r['p'].astype(float), B=r['b'], W=r['w'], idx=idx))
    return joints, meshes

def spheres_for(joints, body, cap):
    """Spheres the hair keeps out of, round the skin (model space: +Y up, +Z front, +X the left)."""
    P, B, W = body['P'], body['B'], body['W']; dom = B[np.arange(len(P)), np.argmax(W, 1)]
    out = []
    c = cap['P']; cc = (c.min(0) + c.max(0)) / 2; ch = (c.max(0) - c.min(0)) / 2
    out.append((J['Head'], cc, float(min(ch)) * 0.98))                  # the skull (the scalp cap's)
    nk = joints[J['neck_01']]; ring = P[np.abs(P[:, 1] - nk[1]) < 0.02]; ring = ring[np.hypot(ring[:, 0] - nk[0], ring[:, 2] - nk[2]) < 0.12]
    nc = np.array([nk[0], nk[1], ring[:, 2].mean()]); out.append((J['neck_01'], nc, float(np.median(np.hypot(ring[:, 0] - nc[0], ring[:, 2] - nc[2]))) * 0.9))
    for jn, dy in (('spine_03', 0.0), ('spine_02', 0.0)):
        jp = joints[J[jn]]; sl = P[(np.abs(P[:, 1] - jp[1] - dy) < 0.025) & (np.abs(P[:, 0]) < 0.25) & np.isin(dom, [J['spine_01'], J['spine_02'], J['spine_03'], J['clavicle_l'], J['clavicle_r']])]
        if len(sl) < 10: continue
        zc = (sl[:, 2].min() + sl[:, 2].max()) / 2; hd = (sl[:, 2].max() - sl[:, 2].min()) / 2; hw = (sl[:, 0].max() - sl[:, 0].min()) / 2
        r = hd * 0.95
        for xo in ((0.0,) if hw < 1.6 * hd else (-(hw - hd) * 0.8, 0.0, (hw - hd) * 0.8)):    # a broad back: three in a row
            out.append((J[jn], np.array([xo, jp[1] + dy, zc]), float(r)))
    for s in ('l', 'r'):
        ua = joints[J['upperarm_' + s]]; arm = P[(dom == J['upperarm_' + s]) & (np.linalg.norm(P - ua, axis=1) < 0.08)]
        r = float(np.median(np.linalg.norm(arm - ua, axis=1))) if len(arm) > 5 else 0.05
        out.append((J['upperarm_' + s], ua, r))
    return out

def rig_for(m, skull_c, skull_r, free_y):
    P = m['P']; n = len(P)
    e = np.linalg.norm((P - skull_c) / skull_r, axis=1)
    free = (P[:, 1] < free_y) | (e > 1.8)          # (above the ears only what stands well off: not the hair's volume on top)
    ang = np.arctan2(P[:, 0] - skull_c[0], -(P[:, 2] - skull_c[2]))          # 0 at the back, ± round to the front
    sw = 2 * math.pi / SECTORS; sec = np.floor((ang + math.pi) / sw).astype(int) % SECTORS
    chains = []   # (sector, joints (k×3), y_top, y_bot, root_at_scalp)
    for s in range(SECTORS):
        q = free & (sec == s)
        if q.sum() < 25: continue
        ys = P[q, 1]; top, bot = ys.max(), ys.min()
        if top - bot < 0.08: continue                                       # (buns, short tufts: they stay put)
        k = int(np.clip(round((top - bot) / 0.075) + 1, 3, 5))
        js = []
        for t in np.linspace(0, 1, k):
            y = top + (bot - top) * t; band = max(0.015, (top - bot) / (k - 1) * 0.5)
            sel = q & (np.abs(P[:, 1] - y) < band)
            js.append(P[sel].mean(0) if sel.sum() else None)
        for i in range(k):                                                   # (a gap: between its neighbours)
            if js[i] is None:
                a = next((js[j] for j in range(i - 1, -1, -1) if js[j] is not None), None); b = next((js[j] for j in range(i + 1, k) if js[j] is not None), None)
                js[i] = a if b is None else b if a is None else (a + b) / 2
        chains.append([s, np.array(js), top, bot, set()])
    # neighbouring chains that run close together are one (a ponytail down the middle of the back falls in two
    # sectors): their points averaged, both sectors' hair on it
    merged = True
    while merged:
        merged = False
        for a in range(len(chains)):
            for b in range(a + 1, len(chains)):
                sa, sb = chains[a][0], chains[b][0]
                if (sa - sb) % SECTORS not in (1, SECTORS - 1): continue
                ja, jb = chains[a][1], chains[b][1]; k = min(len(ja), len(jb))
                if np.mean(np.linalg.norm(ja[:k] - jb[:k], axis=1)) < 0.05:
                    long_, short = (a, b) if len(ja) >= len(jb) else (b, a)
                    js = chains[long_][1].copy(); js[:k] = (ja[:k] + jb[:k]) / 2
                    chains[long_] = [chains[long_][0], js, max(chains[a][2], chains[b][2]), min(chains[a][3], chains[b][3]), chains[long_][4] | {chains[short][0]} | chains[short][4]]
                    chains.pop(short); merged = True; break
            if merged: break
    # too many bones: the shortest chains go first
    while sum(len(c[1]) - 1 for c in chains) > MAX_BONES and chains:
        chains.remove(min(chains, key=lambda c: c[2] - c[3]))
    by_sec = {}
    for i, c in enumerate(chains):
        for s in {c[0]} | c[4]: by_sec[s] = i
    first = []; acc = 0
    for c in chains: first.append(acc); acc += len(c[1]) - 1
    bone = np.zeros((n, 4), np.uint8); wt = np.zeros((n, 4), np.uint8); wt[:, 0] = 255
    for i in np.nonzero(free)[0]:
        p = P[i]; inf = {}
        fs = (ang[i] + math.pi) / sw - 0.5                                   # sector position, centres at integers
        s0 = int(math.floor(fs)); f = fs - s0
        for s, ws in ((s0 % SECTORS, 1 - f), ((s0 + 1) % SECTORS, f)):
            if ws <= 0.01 or s not in by_sec: continue
            ci = by_sec[s]; sct, js, top, bot, _ = chains[ci]; k = len(js)
            u = np.clip((top - p[1]) / max(top - bot, 1e-6), 0, 1) * (k - 1) - 0.5
            a = int(np.clip(math.floor(u), 0, k - 2)); b = min(a + 1, k - 2); fb = float(np.clip(u - a, 0, 1)) if b != a else 0.0
            # on the chain, except hair right at the top of its chain that hugs the scalp: hair standing off the
            # skull (a ponytail at its tie) turns about the chain's root, so it goes with it all the way
            g1 = float(np.clip((top - p[1]) / 0.05, 0, 1)); g2 = float(np.clip((e[i] - 1.08) / 0.25, 0, 1))
            g = max(g1 * g1 * (3 - 2 * g1), g2 * g2 * (3 - 2 * g2))
            inf[1 + first[ci] + a] = inf.get(1 + first[ci] + a, 0) + ws * g * (1 - fb)
            if fb > 0: inf[1 + first[ci] + b] = inf.get(1 + first[ci] + b, 0) + ws * g * fb
        tot = sum(inf.values())
        if tot <= 0: continue
        own = sum(w for s, w in ((s0 % SECTORS, 1 - f), ((s0 + 1) % SECTORS, f)) if s in by_sec)   # (no chain on one side: that share stays on the head)
        inf[0] = max(0.0, 1.0 - tot) if own > 0 else 1.0
        top4 = sorted(inf.items(), key=lambda kv: -kv[1])[:4]; s_ = sum(w for _, w in top4)
        q = [int(round(w / s_ * 255)) for _, w in top4]; q[0] += 255 - sum(q)
        for j, ((bk, _), w) in enumerate(zip(top4, q)): bone[i, j] = bk; wt[i, j] = w
    # links: chains in neighbouring sectors (or two sectors apart, where one between has none)
    secs = {}
    for i, c in enumerate(chains):
        for s in {c[0]} | c[4]: secs[s] = i
    links = set()
    for s, i in secs.items():
        for ds in (1, 2):
            j = secs.get((s + ds) % SECTORS)
            if j is None or j == i: continue
            if ds == 2 and ((s + 1) % SECTORS) in secs: continue
            links.add((min(i, j), max(i, j)))
    return [c[1] for c in chains], sorted(links), bone, wt

def main(root):
    for base in sorted(os.listdir(root)):
        path = os.path.join(root, base, 'avatar.vav')
        if not os.path.exists(path): continue
        joints, meshes = read_vav(path)
        extra = os.path.join(root, base, 'hair_extra.vav')
        if os.path.exists(extra): meshes += [m for m in read_vav(extra)[1] if m['kind'] == HAIR]
        body = next(m for m in meshes if m['kind'] == BODY); cap = next(m for m in meshes if m['kind'] == CAP)
        c = cap['P']; sc = (c.min(0) + c.max(0)) / 2; sr = (c.max(0) - c.min(0)) / 2
        free_y = sc[1] - 0.35 * sr[1]                                        # (about the bottom of the ears)
        sph = spheres_for(joints, body, cap)
        blob = bytearray(b'VHB2') + struct.pack('<I', len(sph))
        for j, cc, r in sph: blob += struct.pack('<B3x4f', j, *cc, r)
        rigs = [m for m in meshes if m['kind'] == HAIR]
        blob += struct.pack('<I', len(rigs)); report = []
        for m in rigs:
            chains, links, bone, wt = rig_for(m, sc, sr, free_y)
            blob += struct.pack('<32sII', m['name'].encode()[:31], len(m['P']), len(chains))
            for js in chains: blob += struct.pack('<B3x', len(js)) + np.asarray(js, '<f4').tobytes()
            blob += struct.pack('<I', len(links))
            for a, b in links: blob += struct.pack('<BB2x', a, b)
            blob += np.concatenate([bone, wt], 1).astype(np.uint8).tobytes()
            report.append('%s:%d' % (m['name'], sum(len(j) - 1 for j in chains)))
        open(os.path.join(root, base, 'hair_bones.bin'), 'wb').write(bytes(blob))
        print(base, len(sph), 'spheres;', 'bones per hairstyle', ' '.join(report))

if __name__ == '__main__':
    main(sys.argv[-1])
