# Draped tops for the avatar bases (used by add_shirts.py). A shirt for one base, generated from its body: a distance field round the torso that "hangs" going
# down (fabric falls from the bust / chest / shoulder blades instead of following the skin back in), sleeves round the
# upper arms that flare toward the opening, blended at the shoulder; the surface a few mm out, cut at the hem, neck
# and sleeve ends, smoothed and reduced; weights blended from the skin nearby and smoothed over the shirt.
import numpy as np, math
from scipy import ndimage
from scipy.spatial import cKDTree
from skimage import measure
TORSO = {'pelvis', 'spine_01', 'spine_02', 'spine_03', 'clavicle_l', 'clavicle_r', 'thigh_l', 'thigh_r'}
ARM = {'upperarm_l', 'lowerarm_l', 'upperarm_r', 'lowerarm_r'}
def sample_tris(P, T, sp):
    out = []
    a, b, c = P[T[:, 0]], P[T[:, 1]], P[T[:, 2]]
    L = np.maximum(np.maximum(np.linalg.norm(b - a, axis=1), np.linalg.norm(c - b, axis=1)), np.linalg.norm(a - c, axis=1))
    K = np.maximum(1, np.ceil(L / sp).astype(int))
    for k in np.unique(K):
        sel = K == k; i, j = np.meshgrid(np.arange(k + 1), np.arange(k + 1)); m = (i + j) <= k
        u, v = i[m] / k, j[m] / k; w = 1 - u - v
        pts = a[sel][:, None] * w[None, :, None] + b[sel][:, None] * u[None, :, None] + c[sel][:, None] * v[None, :, None]
        out.append(pts.reshape(-1, 3))
    return np.concatenate(out)
def seg_param(Q, A, B_, C):
    # position along shoulder->elbow->wrist: 0 at the shoulder, 1 at the elbow, 2 at the wrist; and distance to the bone
    def proj(Q, A, B):
        ab = B - A; t = np.clip(((Q - A) @ ab) / (ab @ ab), 0, 1); d = np.linalg.norm(Q - (A + t[:, None] * ab), axis=1); return t, d
    t1, d1 = proj(Q, A, B_); t2, d2 = proj(Q, B_, C)
    s = np.where(d1 <= d2, t1, 1 + t2)
    ab = B_ - A; raw = ((Q - A) @ ab) / (ab @ ab)          # (before the shoulder: negative)
    s = np.where((raw < 0) & (d1 <= d2), raw, s)
    return s
def smin(a, b, k):
    h = np.clip(0.5 + 0.5 * (b - a) / k, 0, 1); return b * (1 - h) + a * h - k * h * (1 - h)

def make_shirt(names, rest, meshes, D):
    J = {n: i for i, n in enumerate(names)}
    body = meshes['body']; P, T, Bi, W = body['P'], body['idx'], body['B'], body['W']
    dom = np.array([names[Bi[i, np.argmax(W[i])]] for i in range(len(P))])
    pelv = rest[J['pelvis']]; neck = rest[J['neck_01']]; spine3 = rest[J['spine_03']]
    hem_z = pelv[2] + D['hem']
    vt = np.array([d in TORSO for d in dom]) & (P[:, 2] > hem_z - 0.08)
    va = np.array([d in ARM for d in dom])
    tri_t = T[vt[T].sum(1) >= 2]; tri_a = T[va[T].sum(1) >= 2]
    res = D.get('res', 0.004)
    St = sample_tris(P, tri_t, res * 0.7); Sa = sample_tris(P, tri_a, res * 0.7)
    CORE = {'pelvis', 'spine_01', 'spine_02', 'spine_03'}
    vc = np.array([d in CORE for d in dom]) & (P[:, 2] > hem_z - 0.08)
    Sc = sample_tris(P, T[vc[T].sum(1) >= 2], res * 0.7)   # (only the ribcage, bust and belly hang: not the shoulders)
    # each side's arm line
    arms = {}
    for s, sg in (('l', 1), ('r', -1)):
        A, B_, C = rest[J['upperarm_' + s]], rest[J['lowerarm_' + s]], rest[J['hand_' + s]]
        arms[s] = (A, B_, C)
    def sparam(Q):
        sl = seg_param(Q, *arms['l']); sr = seg_param(Q, *arms['r'])
        return np.where(Q[:, 0] >= 0, sl, sr)
    sa = sparam(Sa); Sa = Sa[(sa > -0.4) & (sa < D['sleeve'] + 0.25)]
    lo = np.minimum(St.min(0), Sa.min(0)) - 0.07; hi = np.maximum(St.max(0), Sa.max(0)) + 0.07
    lo[2] = hem_z - 0.04; hi[2] = neck[2] + 0.03
    St = St[(St[:, 2] >= lo[2]) & (St[:, 2] <= hi[2])]; Sc = Sc[(Sc[:, 2] >= lo[2]) & (Sc[:, 2] <= hi[2])]
    shape = np.ceil((hi - lo) / res).astype(int) + 1
    def field(S):
        g = np.ones(shape, bool); ij = np.clip(np.round((S - lo) / res).astype(int), 0, shape - 1); g[ij[:, 0], ij[:, 1], ij[:, 2]] = False
        return ndimage.distance_transform_edt(g) * res
    Dt = field(St); Da = field(Sa); Dc = field(Sc)
    # the hang: going down, a point is at most `taper` further per step than the point above it (from the core only)
    Dh = Dc.copy()
    for k in range(shape[2] - 2, -1, -1):
        Dh[:, :, k] = np.minimum(Dc[:, :, k], Dh[:, :, k + 1] + D['taper'] * res)
    Dd = np.minimum(Dt, Dh)
    free = Dd - Dt                                   # how far the cloth hangs off the skin (<= 0: touching)
    X = lo[0] + np.arange(shape[0]) * res; Y = lo[1] + np.arange(shape[1]) * res; Z = lo[2] + np.arange(shape[2]) * res
    G = np.stack(np.meshgrid(X, Y, Z, indexing='ij'), -1).reshape(-1, 3)
    sg = sparam(G).reshape(shape); sn = np.clip(sg / D['sleeve'], 0, 1)
    ga = D['arm_gap'] + D['flare'] * sn
    F = smin(Dd - D['gap'], Da - ga, D.get('blend', 0.018))
    F[0], F[-1], F[:, 0], F[:, -1], F[:, :, 0], F[:, :, -1] = 1, 1, 1, 1, 1, 1
    V, Fc, Nrm, _ = measure.marching_cubes(F, 0.0, spacing=(res, res, res))
    V = V + lo
    # per vertex: arm or torso, sleeve position, how free it hangs
    def trilin(A_, Q):
        q = (Q - lo) / res; return ndimage.map_coordinates(A_, q.T, order=1, mode='nearest')
    vs = sparam(V); armv = trilin(Da - ga, V) < trilin(Dd - D['gap'], V)
    fr = trilin(free, V)
    c = V[Fc].mean(1); cs = vs[Fc].mean(1); carm = armv[Fc].mean(1) > 0.5
    # cuts: hem (a shirt-tail dip at the back and front if asked), neckline, sleeve ends
    ny = neck[1]
    nv = P[dom == 'neck_01']
    if len(nv) < 10:   # (a base with no points mostly on the neck bone: the skin at neck height, near the middle)
        nv = P[(np.abs(P[:, 2] - neck[2]) < 0.03) & (np.hypot(P[:, 0] - neck[0], P[:, 1] - neck[1]) < 0.12)]
    nrx = np.max(np.abs(nv[:, 0] - neck[0])) + D['neck_w']; nry = (nv[:, 1].max() - nv[:, 1].min()) / 2 + D['neck_w']
    ncy = (nv[:, 1].max() + nv[:, 1].min()) / 2
    e = ((c[:, 0] - neck[0]) / nrx) ** 2 + ((c[:, 1] - ncy) / nry) ** 2
    front = np.clip(-(c[:, 1] - ncy) / nry, 0, 1)
    neckcut = (e < 1) & (c[:, 2] > spine3[2] + D['neck_z'] - D['neck_dip'] * front)
    tail = D.get('tail', 0) * np.clip(np.abs(c[:, 1] - pelv[1]) / 0.12, 0, 1)
    hemcut = c[:, 2] < hem_z - tail
    slcut = carm & (cs > D['sleeve'])
    keep = ~(neckcut | hemcut | slcut)
    Fc = Fc[keep]
    # largest connected piece (the outer cloth)
    n = len(V); import scipy.sparse as sp_
    e_ = np.r_[Fc[:, [0, 1]], Fc[:, [1, 2]], Fc[:, [2, 0]]]
    A_ = sp_.coo_matrix((np.ones(len(e_)), (e_[:, 0], e_[:, 1])), shape=(n, n))
    ncomp, lab = sp_.csgraph.connected_components(A_, directed=False)
    big = np.bincount(lab[Fc[:, 0]]).argmax(); Fc = Fc[lab[Fc[:, 0]] == big]
    used = np.unique(Fc); remap = -np.ones(n, int); remap[used] = np.arange(len(used))
    V, Fc, vs, armv, fr = V[used], remap[Fc], vs[used], armv[used], fr[used]
    return dict(V=V, F=Fc, s=vs, arm=armv, free=fr, dom=dom, hem=hem_z, J=J)
