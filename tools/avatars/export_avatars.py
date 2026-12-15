# The game's copy of the character builder's base models (data/avatars/): for each base, its skeleton and every mesh
# the game draws (body, face, scalp cap, each hairstyle as the builder bakes it, shoes, clothes) in one .vav file;
# the painted presets' slot maps and the baked hair's colour keys as small PNGs; avatars.toml with the rest (face
# feature positions, preset names, colour presets, the face sprite layout). Runs the builder headless for what it
# computes itself (the presets' painting, the hair bake).
#   python3 export_avatars.py <builder dir> <out dir>      (the builder served on :8766)
import sys, os, json, base64, struct, time, numpy as np, cv2
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gltfio import read_glb

BUILDER, OUT = sys.argv[1], sys.argv[2]
BASES = [('zzz', 'Woman', 'zzz_char.json', 'Woman'), ('thick', 'Thick woman', 'char_thick.json', 'Thick woman'),
         ('young', 'Young man', 'char_young.json', 'Young man'), ('buff', 'Buffed man', 'char_buff.json', 'Buffed man')]
JOINTS = ['root', 'pelvis', 'spine_01', 'spine_02', 'spine_03', 'clavicle_l', 'upperarm_l', 'lowerarm_l', 'hand_l', 'clavicle_r', 'upperarm_r',
          'lowerarm_r', 'hand_r', 'neck_01', 'Head', 'thigh_l', 'calf_l', 'foot_l', 'ball_l', 'thigh_r', 'calf_r', 'foot_r', 'ball_r']
PARENT = {'root': None, 'pelvis': 'root', 'spine_01': 'pelvis', 'spine_02': 'spine_01', 'spine_03': 'spine_02', 'neck_01': 'spine_03', 'Head': 'neck_01'}
for s in 'lr':
    PARENT.update({'clavicle_' + s: 'spine_03', 'upperarm_' + s: 'clavicle_' + s, 'lowerarm_' + s: 'upperarm_' + s, 'hand_' + s: 'lowerarm_' + s,
                   'thigh_' + s: 'pelvis', 'calf_' + s: 'thigh_' + s, 'foot_' + s: 'calf_' + s, 'ball_' + s: 'foot_' + s})
KIND = {'body': 0, 'face': 1, 'cap': 2, 'hair': 3, 'shoes': 4, 'wear': 5}
os.makedirs(OUT, exist_ok=True)

def b64f(s, dt): return np.frombuffer(base64.b64decode(s), dt)

def from_builder():
    from playwright.sync_api import sync_playwright
    NM = os.path.join(BUILDER, 'node_modules/three/')
    def route(r):
        u = r.request.url
        if 'cdn.jsdelivr.net/npm/three@0.160.0/' in u: r.fulfill(path=NM + u.split('three@0.160.0/')[1], content_type='application/javascript'); return
        r.continue_()
    got = {}
    with sync_playwright() as p:
        b = p.chromium.launch(args=["--use-gl=angle", "--use-angle=swiftshader", "--enable-unsafe-swiftshader"])
        pg = b.new_page(viewport={'width': 1400, 'height': 900}); pg.route('**/*', route)
        pg.goto('http://localhost:8766/index.html?v=%d' % time.time()); time.sleep(28)
        for bid, label, _, button in BASES:
            if bid != 'zzz': pg.get_by_role('button', name=button, exact=True).first.click(); time.sleep(22)
            names = pg.evaluate('__export.presets()'); layers = {}
            names = {k: v for k, v in names.items() if k != 'details'}   # (skin details: not offered in the game yet)
            for k, ns in names.items():
                layers[k] = {n: b64f(pg.evaluate(f'__export.preset({json.dumps(k)}, {json.dumps(n)})'), np.uint8) for n, _ in ns}
            hairs = {}
            for h in pg.evaluate('__export.hairs()'):
                hairs[h] = pg.evaluate(f'__export.hair({json.dumps(h)})')
            got[bid] = dict(layers=layers, names=names, hairs=hairs, fm=pg.evaluate('__export.fm()'))
            print(bid, {k: len(v) for k, v in layers.items()}, 'hairs', len(hairs))
        b.close()
    return got

def is_extra(h): return h.startswith('VR')   # the SirLancelot pack's hairstyles

def weld(P, N, UV, JI, JW):
    key = np.c_[np.round(P * 1e5), np.round(UV * 1e5), np.round(N * 100)].astype(np.int64)
    _, first, inv = np.unique(key, axis=0, return_index=True, return_inverse=True)
    return first, inv.ravel()

def pack_mesh(name, kind, tex, P, N, UV, JI, JW, idx, hide=None):
    n = len(P); N = N / (np.linalg.norm(N, axis=1, keepdims=True) + 1e-9)
    W = np.round(JW / np.maximum(JW.sum(1, keepdims=True), 1e-9) * 255).astype(int)
    W[:, 0] += 255 - W.sum(1)
    rec = np.zeros(n, dtype=[('p', '<f4', 3), ('n', 'i1', 3), ('h', 'u1'), ('uv', '<u2', 2), ('b', 'u1', 4), ('w', 'u1', 4)])
    rec['p'] = P; rec['n'] = np.clip(np.round(N * 127), -127, 127); rec['h'] = 0 if hide is None else hide
    rec['uv'] = np.clip(np.round(np.clip(UV, 0, 1) * 65535), 0, 65535); rec['b'] = JI; rec['w'] = np.clip(W, 0, 255)
    hdr = struct.pack('<32sB3x32sII', name.encode()[:31], KIND[kind], tex.encode()[:31], n, len(idx))
    return hdr + rec.tobytes() + np.asarray(idx, '<u4').tobytes()

def main():
    B = from_builder()
    meta = {'bases': []}
    for bid, label, fn, _ in BASES:
        j = json.load(open(os.path.join(BUILDER, 'models', fn)))
        G, M, S = read_glb(base64.b64decode(j['glb'])); names = S['joints']; ibm = S['ibm']
        rest = {nm: np.linalg.inv(ibm[i].T)[:3, 3] for i, nm in enumerate(names)}   # (each joint's place at rest)
        jmap = np.array([JOINTS.index(n) for n in names])
        d = os.path.join(OUT, bid); os.makedirs(d, exist_ok=True)
        blob = bytearray(b'VAV1') + struct.pack('<I', len(JOINTS))
        for nm in JOINTS:
            p = PARENT[nm]; blob += struct.pack('<24si3f', nm.encode(), JOINTS.index(p) if p else -1, *rest[nm])
        meshes = []
        def glb_mesh(node, kind, mname, tex, hide=False):
            pr = M[node]['prims'][0]; a = pr['attrs']
            h = None
            if hide: h = ((a['_HIDE_SHORTS'][:, 0] > 0.5).astype(np.uint8) | ((a['_HIDE_SKIRT'][:, 0] > 0.5).astype(np.uint8) << 1))
            Nn = a['NORMAL'].astype(float)
            if kind == 'face':   # (the builder's trick: the face shades like a smooth ball, no blotchy bands from nose and cheeks)
                P = a['POSITION'].astype(float); lo, hi = P.min(0), P.max(0); c = (lo + hi) / 2; sz = hi - lo
                back = np.array([c[0], c[1] + sz[1] * 0.1, hi[2] - sz[2] * 2.2]); sph = P - back; sph /= np.linalg.norm(sph, axis=1, keepdims=True)
                Nn = Nn + (sph - Nn) * 0.85
            meshes.append(pack_mesh(mname, kind, tex, a['POSITION'], Nn, a['TEXCOORD_0'], jmap[a['JOINTS_0'].astype(int)], a['WEIGHTS_0'], pr['idx'], h))
        glb_mesh('body', 'body', 'body', 'body', hide=True)
        glb_mesh('face', 'face', 'face', 'face')
        for s in ('Chunky', 'Boots', 'Sneakers', 'HighTops'): glb_mesh('shoes_' + s, 'shoes', s, 'shoes_' + s)
        for w in ('Shorts', 'Skirt', 'Legwarmers'): glb_mesh('wear_' + w, 'wear', w, 'wear_' + w)
        # the baked hair (and the scalp cap): welded back from the bake's loose triangles
        hairs = []; extra = []   # (extra: the SirLancelot pack's styles, VR*: their own file)
        for h, H in B[bid]['hairs'].items():
            P = b64f(H['pos'], np.float32).reshape(-1, 3); N = b64f(H['nrm'], np.float32).reshape(-1, 3); UV = b64f(H['uv'], np.float32).reshape(-1, 2)
            JI = b64f(H['ji'], np.uint16).reshape(-1, 4).astype(int); JW = b64f(H['jw'], np.float32).reshape(-1, 4)
            hb = np.array([JOINTS.index(n) for n in H['bones']]); JI = hb[JI]
            first, inv = weld(P, N, UV, JI, JW)
            kind = 'cap' if h == 'cap' else 'hair'
            (extra if is_extra(h) else meshes).append(pack_mesh(h, kind, 'hair_' + h, P[first], N[first], UV[first], JI[first], JW[first], inv))
            K = b64f(H['k'], np.uint8).reshape(H['h'], H['w'])
            img = np.zeros((H['h'], H['w'], 2), np.uint8); img[..., 0] = np.where(K == 254, 0, K); img[..., 1] = np.where(K == 254, 0, 255)
            cv2.imwrite(os.path.join(d, f'hair_{h}.png'), cv2.cvtColor(np.dstack([img[..., 0]] * 3 + [img[..., 1]]), cv2.COLOR_RGBA2BGRA))
            if h != 'cap': hairs.append(h)
        head = bytes(blob)
        blob += struct.pack('<I', len(meshes))
        for m in meshes: blob += m
        open(os.path.join(d, 'avatar.vav'), 'wb').write(blob)
        if extra:
            xb = bytearray(head) + struct.pack('<I', len(extra))
            for m in extra: xb += m
            open(os.path.join(d, 'hair_extra.vav'), 'wb').write(xb)
        for k, ps in B[bid]['layers'].items():
            for n, arr in ps.items():
                cv2.imwrite(os.path.join(d, f'layer_{k}_{n.replace("+", "_").replace(" ", "_")}.png'), arr.reshape(256, 256))
        m = j.get('meta', {})
        FM = B[bid]['fm']
        top = max(float(np.max(a['attrs']['POSITION'][:, 1])) for nm, a0 in M.items() if nm in ('body', 'face') for a in a0['prims'])
        meta['bases'].append(dict(id=bid, name=label, height=top, face=FM, presets=B[bid]['names'], hairs=hairs, male=bid in ('young', 'buff'),
                                  shoeK=m.get('shoeK', 1.0), size=len(blob)))
        print(bid, 'avatar.vav', len(blob) // 1024, 'KB', len(meshes), 'meshes')
    write_toml(meta)

HAIRS = [['Spiked', 'Long spiked'], ['Long', 'Long layered'], ['Straight', 'Long straight'], ['Wavy', 'Side-swept wavy'], ['Twintails', 'Twin tails'],
         ['Bob', 'Blunt bob'], ['Ryuko', 'Messy short'], ['Frieren', 'Low twin tails'], ['Marcille', 'Long braided'], ['Ruka', 'Short layered'],
         ['Hualei', 'Side braids'], ['Qxl', 'Big twin tails'], ['Supa', 'Long flowing'], ['Labi', 'Shoulder length'], ['Hai', 'High ponytail'],
         ['Liuying', 'Long wavy'], ['Free6', 'Short tousled'], ['Scarlet', 'Two-tone buns'], ['None', 'Bald'],
         # (after Bald, so the looks saved before them keep their hairstyle; the creator lists Bald last)
         ['VR2_1', 'Side-swept short'], ['VR2_2', 'Rounded bob'], ['VR2_3', 'Spiky side lock'], ['VR2_4', 'Side ponytail'],
         ['VR2_5', 'Shaggy short'], ['VR2_6', 'Long waves'], ['VR2_7', 'Low braids'], ['VR2_8', 'Bowl cut'],
         ['VR1_7', 'Very long'], ['VR1_8', 'Short parted'], ['VR_M4', 'Braided locks']]

def write_toml(meta):
    import shutil
    C = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'builder_consts.json')))   # (builder_consts.py makes it)
    SM = json.load(open(os.path.join(BUILDER, 'models', 'face_sprites.json')))
    for f in ['face_sprites.png'] + [f'shoes_{n}.png' for n in ('Chunky', 'Boots', 'Sneakers', 'HighTops')] + [f'wear_{n}.png' for n in ('Shorts', 'Skirt', 'Legwarmers')]:
        shutil.copy(os.path.join(BUILDER, 'models', f), os.path.join(OUT, f))
    q = lambda v: json.dumps(v)
    L = ['# ══════════════════════════════════════════════════════════', '# Avatars: the character builder\'s base models (character/Avatar.h)',
         '# ══════════════════════════════════════════════════════════', '# Made by tools/export_avatars.py from the builder (charbuilder): do',
         '# not edit by hand; export again. Each base: <id>/avatar.vav (its skeleton and', '# meshes), <id>/layer_*.png (the painted presets: a slot per texel),',
         '# <id>/hair_*.png (the baked hair: a colour key per texel).', '']
    L.append('hairs = [' + ', '.join(q(h) for h in HAIRS) + ']   # [mesh name, label]; None: the scalp cap only')
    L.append('')
    L.append('[sprites]   # face_sprites.png: cells of colour keys, rows of 8 a set')
    L.append('keys = { ' + ', '.join(f'{k} = {q(v)}' for k, v in SM['keys'].items()) + ' }')
    for k, v in SM['sets'].items():
        L.append(f'{k} = {{ cell = {q(v["cell"])}, y = {v["y"]}, names = {q(v["names"])} }}')
    L.append('')
    L.append('[colours]   # the builder\'s defaults: face sprite keys, the painted layers\' slots')
    for k, v in C['fslots'].items(): L.append(f'face_{k} = {{ ' + ', '.join(f'{a} = {q(b)}' for a, b in v) + ' }')
    for k, v in C['slots'].items(): L.append(f'layer_{k} = {q(v)}')
    L.append('')
    for k, v in C['wear'].items():
        L.append(f'[wear.{k}]   # keys I main, D shade, W trim, L darkest, H accent')
        L.append(f'accent = {q(v["H"])}')
        L.append('presets = [' + ', '.join(q(list(p)) for p in v['presets']) + ']   # [name, I, D, W, L]')
        L.append('')
    for b in meta['bases']:
        F = b['face']
        L.append('[[base]]')
        L.append(f'id = {q(b["id"])}\nname = {q(b["name"])}\nmale = {str(b["male"]).lower()}\nheight = {b["height"]:.4f}   # metres, the body\'s top\nshoe_k = {b["shoeK"]:.4f}')
        L.append(f'face = {{ w = {F["W"]:.5f}, cx = {F["cx"]:.5f}, cz = {F["cz"]:.5f}, eyes = {q([[round(e["x"], 5), round(e["z"], 5)] for e in F["eyes"]])}, '
                 f'mouth = {q([round(x, 5) for x in F["mouth"]])}, nose = {q([round(x, 5) for x in F["nose"]])} }}')
        L.append('presets = { ' + ', '.join(f'{k} = {q([i for i, _ in v])}' for k, v in b['presets'].items()) + ' }')
        L.append('preset_labels = { ' + ', '.join(f'{k} = {q([t for _, t in v])}' for k, v in b['presets'].items()) + ' }')
        L.append(f'hairs = {q(b["hairs"])}')
        L.append('')
    open(os.path.join(OUT, 'avatars.toml'), 'w').write('\n'.join(L) + '\n')

if __name__ == '__main__':
    main()
