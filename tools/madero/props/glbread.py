"""Minimal GLB reader (numpy) shared by validate.py and preview.py."""
import json, os, struct
import numpy as np
_CT = {5121: np.uint8, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}; _NC = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4, 'MAT4': 16}
def read(path):
    d = open(path, 'rb').read(); assert d[:4] == b'glTF', 'bad magic'
    ver, total = struct.unpack('<II', d[4:12]); assert ver == 2 and total == len(d), 'bad header/length'
    jl, jt = struct.unpack('<II', d[12:20]); assert jt == 0x4E4F534A; j = json.loads(d[20:20 + jl]); o = 20 + jl; bl, bt = struct.unpack('<II', d[o:o + 8]); assert bt == 0x004E4942
    return j, d[o + 8:o + 8 + bl]
def acc(j, bn, i):
    a = j['accessors'][i]; bv = j['bufferViews'][a['bufferView']]; dt = np.dtype(_CT[a['componentType']]); nc = _NC[a['type']]
    return np.frombuffer(bn, dt, a['count'] * nc, bv.get('byteOffset', 0) + a.get('byteOffset', 0)).reshape(a['count'], nc), a
def node_mats(j):
    """world matrices per node (column vectors)"""
    nodes = j['nodes']; W = {}
    def local(n):
        M = np.eye(4); t = n.get('translation', [0, 0, 0]); q = n.get('rotation', [0, 0, 0, 1]); x, y, z, w = q
        R = np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)], [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)], [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])
        M[:3, :3] = R * np.array(n.get('scale', [1, 1, 1])); M[:3, 3] = t; return M
    def walk(i, P):
        W[i] = P @ local(nodes[i])
        for c in nodes[i].get('children', []): walk(c, W[i])
    for r in j['scenes'][j.get('scene', 0)]['nodes']: walk(r, np.eye(4))
    return W
def geometry(path):
    """-> list of dict(P,N,UV,I,material) in world space (node transforms applied)"""
    j, bn = read(path); W = node_mats(j); out = []
    for ni, n in enumerate(j['nodes']):
        if 'mesh' not in n or (ni not in W and 'skin' not in n): continue
        M = np.eye(4) if 'skin' in n else W[ni]            # skinned meshes are in world (bind) space; the node transform is ignored per glTF spec
        for p in j['meshes'][n['mesh']]['primitives']:
            at = p['attributes']; P = acc(j, bn, at['POSITION'])[0].astype(float); N = acc(j, bn, at['NORMAL'])[0].astype(float); UV = acc(j, bn, at['TEXCOORD_0'])[0].astype(float); I = acc(j, bn, p['indices'])[0].reshape(-1).astype(int)
            out.append(dict(P=P @ M[:3, :3].T + M[:3, 3], N=N @ np.linalg.inv(M[:3, :3]).T, UV=UV, I=I, mat=j['materials'][p['material']]))
    return j, out
