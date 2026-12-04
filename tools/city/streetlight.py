#!/usr/bin/env python3
"""Street lamp from the user's Meshy model (Lonely_Streetlight, decimated to 2.6k triangles / 512 px textures by tools/models/glb_optimize.py -> src/streetlight_2600.glb).
   add_streetlight(g, x, y, z, toward) bakes one copy into a block: scaled to 6 m, base at (x, y, z), cobra-head arm pointing along +x (toward=1) or -x (toward=-1)."""
import io, json, os, struct
import numpy as np
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__)); SRC = os.path.join(HERE, 'src', 'streetlight_2600.glb'); TEX = os.path.join(HERE, 'tex') + os.sep
HEIGHT = 6.0
_CT = {5121: np.uint8, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}; _NC = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4}
def _load():
    b = open(SRC, 'rb').read(); n = struct.unpack('<I', b[12:16])[0]; j = json.loads(b[20:20+n]); o = 20+n; m = struct.unpack('<I', b[o:o+4])[0]; bn = b[o+8:o+8+m]
    def acc(i):
        a = j['accessors'][i]; bv = j['bufferViews'][a['bufferView']]; dt = np.dtype(_CT[a['componentType']]); nc = _NC[a['type']]
        return np.frombuffer(bn, dt, a['count']*nc, bv.get('byteOffset', 0)+a.get('byteOffset', 0)).reshape(a['count'], nc).copy()
    p = j['meshes'][0]['primitives'][0]; at = p['attributes']
    mat = j['materials'][0]; pb = mat['pbrMetallicRoughness']
    def img(ti):
        bv = j['bufferViews'][j['images'][j['textures'][ti]['source']]['bufferView']]; return Image.open(io.BytesIO(bn[bv.get('byteOffset', 0):][:bv['byteLength']])).convert('RGB')
    img(pb['baseColorTexture']['index']).save(TEX+'streetlight_albedo.jpg', quality=92); img(pb['metallicRoughnessTexture']['index']).save(TEX+'streetlight_mr.jpg', quality=92); img(mat['normalTexture']['index']).save(TEX+'streetlight_normal.png')
    return acc(at['POSITION']), acc(at['NORMAL']), acc(at['TEXCOORD_0']), acc(p['indices']).reshape(-1)
_P, _N, _UV, _I = _load()
# orientation: find the base (lowest vertices) = pole axis; the lamp head is where the top vertices stick out the furthest sideways
_ymin, _ymax = _P[:, 1].min(), _P[:, 1].max(); _base = _P[_P[:, 1] < _ymin+.05]; _cx, _cz = _base[:, 0].mean(), _base[:, 2].mean()
_top = _P[_P[:, 1] > _ymax-.25]; _arm = _top[np.argmax(np.abs(_top[:, 2]-_cz))]; _ad = 1.0 if _arm[2] > _cz else -1.0                                 # arm points along model z * _ad
_S = HEIGHT/(_ymax-_ymin)
_head = _P[(_P[:, 1] > _ymax-.3) & ((_P[:, 2]-_cz)*_ad > .5*abs(_arm[2]-_cz))]; HEAD = np.array([_head[:, 0].mean()-_cx, _head[:, 1].min()-_ymin, (_head[:, 2].mean()-_cz)*_ad])*_S    # lamp head underside, (sideways, up, outwards) in metres

def add_streetlight(g, x, y, z, toward):
    """returns the world position of the light (just under the lamp head)"""
    if 'streetlight' not in g.prims:
        g.mats.append(dict(name='streetlight', base='streetlight_albedo.jpg', nrm='streetlight_normal.png', mr='streetlight_mr.jpg', rough=1.0, metal=1.0)); g.prims['streetlight'] = dict(p=[], n=[], uv=[], i=[])
    a = toward*_ad                                                                                                           # rotation about y: model (0,+-1) -> world (toward, 0)
    def tf(v, is_pos):
        mx, my, mz = v[:, 0]-(_cx if is_pos else 0), v[:, 1]-(_ymin if is_pos else 0), v[:, 2]-(_cz if is_pos else 0)
        wx, wz = a*mz, -a*mx; out = np.stack([wx, my, wz], 1)
        return out*_S+np.array([x, y, z]) if is_pos else out
    P = g.prims['streetlight']; b = len(P['p']); P['p'] += tf(_P, True).tolist(); P['n'] += tf(_N, False).tolist(); P['uv'] += _UV.tolist(); P['i'] += (_I+b).tolist()
    hx, hy, hz = HEAD                                                                                                         # head underside in (sideways, up, outwards) metres
    return np.array([x+toward*hz, y+hy, z-a*hx])
