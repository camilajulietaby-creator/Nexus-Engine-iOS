"""Tiny GLB reader (numpy) used by validate.py and preview.py"""
import json, struct, os
import numpy as np
_CT = {5121: np.uint8, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
_NC = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4}


def load(path):
    b = open(path, 'rb').read()
    magic, ver, total = struct.unpack('<III', b[:12])
    assert magic == 0x46546C67 and ver == 2 and total == len(b), 'bad GLB header'
    n, t = struct.unpack('<II', b[12:20]); assert t == 0x4E4F534A
    j = json.loads(b[20:20 + n]); o = 20 + n
    m, t2 = struct.unpack('<II', b[o:o + 8]); assert t2 == 0x004E4942
    bn = b[o + 8:o + 8 + m]
    return j, bn


def accessor(j, bn, i):
    a = j['accessors'][i]; bv = j['bufferViews'][a['bufferView']]
    dt = np.dtype(_CT[a['componentType']]); nc = _NC[a['type']]
    return np.frombuffer(bn, dt, a['count'] * nc, bv.get('byteOffset', 0) + a.get('byteOffset', 0)).reshape(a['count'], nc)


def primitives(path):
    j, bn = load(path); out = []
    for p in j['meshes'][0]['primitives']:
        at = p['attributes']
        out.append(dict(P=accessor(j, bn, at['POSITION']), N=accessor(j, bn, at['NORMAL']), UV=accessor(j, bn, at['TEXCOORD_0']),
                        T=accessor(j, bn, at['TANGENT']) if 'TANGENT' in at else None,
                        I=accessor(j, bn, p['indices']).reshape(-1, 3).astype(np.int64), mat=j['materials'][p['material']]))
    return j, out
