# Read a GLB into numpy (meshes by node name), write a GLB from numpy.
import json, struct, numpy as np
CT = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
NC = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4, 'MAT4': 16}
def read_glb(data):
    L = struct.unpack_from('<I', data, 12)[0]; G = json.loads(data[20:20 + L])
    off = 20 + L; bl = struct.unpack_from('<I', data, off)[0]; BIN = data[off + 8: off + 8 + bl]
    def acc(i):
        a = G['accessors'][i]; bv = G['bufferViews'][a['bufferView']]; dt = CT[a['componentType']]; n = NC[a['type']]
        o = bv.get('byteOffset', 0) + a.get('byteOffset', 0); stride = bv.get('byteStride')
        if stride and stride != n * np.dtype(dt).itemsize:
            raw = np.frombuffer(BIN, np.uint8, a['count'] * stride, o).reshape(a['count'], stride)[:, :n * np.dtype(dt).itemsize]
            arr = np.frombuffer(raw.tobytes(), dt).reshape(a['count'], n)
        else: arr = np.frombuffer(BIN, dt, a['count'] * n, o).reshape(a['count'], n)
        if a.get('normalized') and dt != np.float32: arr = arr.astype(np.float32) / np.iinfo(dt).max
        return arr.copy()
    meshes = {}
    for ni, nd in enumerate(G['nodes']):
        if 'mesh' not in nd: continue
        m = G['meshes'][nd['mesh']]; prims = []
        for p in m['primitives']:
            attrs = {k: acc(v) for k, v in p['attributes'].items()}
            idx = acc(p['indices']).ravel() if 'indices' in p else None
            mat = G['materials'][p['material']]['name'] if 'material' in p else None
            prims.append(dict(attrs=attrs, idx=idx, mat=mat))
        meshes[nd['name']] = dict(prims=prims, skin=nd.get('skin'), node=ni)
    skin = None
    if G.get('skins'):
        s = G['skins'][0]; skin = dict(joints=[G['nodes'][j]['name'] for j in s['joints']], ibm=acc(s['inverseBindMatrices']).reshape(-1, 4, 4))
    return G, meshes, skin
