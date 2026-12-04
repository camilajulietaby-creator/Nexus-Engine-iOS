#!/usr/bin/env python3
"""Meshy modules (balcony, shopfront, rooftop, wall; decimated by tools/models/glb_optimize.py into src/mod_*.glb) baked into the city blocks.
   add_module(g, name, base, yaw_to, scale): `base` = world point at the module's attach plane (bottom centre), `yaw_to` = world direction the module's front (+z) should face."""
import io, json, os, struct
import numpy as np
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__)); TEX = os.path.join(HERE, 'tex') + os.sep
_CT = {5121: np.uint8, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}; _NC = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4}
_cache = {}
def _load(name, tex_px=(1024, 512, 1024)):
    if name in _cache: return _cache[name]
    b = open(os.path.join(HERE, 'src', 'mod_%s.glb' % name), 'rb').read(); n = struct.unpack('<I', b[12:16])[0]; j = json.loads(b[20:20+n]); o = 20+n; m = struct.unpack('<I', b[o:o+4])[0]; bn = b[o+8:o+8+m]
    def acc(i):
        a = j['accessors'][i]; bv = j['bufferViews'][a['bufferView']]; dt = np.dtype(_CT[a['componentType']]); nc = _NC[a['type']]
        return np.frombuffer(bn, dt, a['count']*nc, bv.get('byteOffset', 0)+a.get('byteOffset', 0)).reshape(a['count'], nc).copy()
    p = j['meshes'][0]['primitives'][0]; at = p['attributes']; mat = j['materials'][0]; pb = mat['pbrMetallicRoughness']
    def img(ti, px):
        bv = j['bufferViews'][j['images'][j['textures'][ti]['source']]['bufferView']]; im = Image.open(io.BytesIO(bn[bv.get('byteOffset', 0):][:bv['byteLength']])).convert('RGB')
        return im.resize((px, px), Image.LANCZOS) if im.size[0] > px else im
    img(pb['baseColorTexture']['index'], tex_px[0]).save(TEX+'mod_%s_albedo.jpg' % name, quality=90); img(pb['metallicRoughnessTexture']['index'], tex_px[1]).save(TEX+'mod_%s_mr.jpg' % name, quality=90)
    img(mat['normalTexture']['index'], tex_px[2]).save(TEX+'mod_%s_normal.png' % name)
    P = acc(at['POSITION']); lo, hi = P.min(0), P.max(0); r = (P, acc(at['NORMAL']), acc(at['TEXCOORD_0']), acc(p['indices']).reshape(-1), lo, hi); _cache[name] = r; return r

def size(name):
    """native size (x, y, z) of the module in its own units"""
    r = _load(name); return r[5]-r[4]

def add_module(g, name, base, face_dir, scale, back=0.0):
    """scale = (sx, sy, sz) applied to the native units; `base` is the world position of the module's bottom-centre; the module's +z axis is rotated to face `face_dir` (x, z);
       `back` slides it along its own z so that z = `back` (in scaled metres from the module centre) sits at `base` (0 = centre of the depth)"""
    P, N, UV, I, lo, hi = _load(name); key = 'mod_'+name
    if key not in g.prims:
        g.mats.append(dict(name=key, base='mod_%s_albedo.jpg' % name, nrm='mod_%s_normal.png' % name, mr='mod_%s_mr.jpg' % name, rough=1.0, metal=1.0)); g.prims[key] = dict(p=[], n=[], uv=[], i=[])
    th = np.arctan2(face_dir[0], face_dir[1]); c, s_ = np.cos(th), np.sin(th); sx, sy, sz = scale; cx, cz = (lo[0]+hi[0])/2, (lo[2]+hi[2])/2
    loc = np.stack([(P[:, 0]-cx)*sx, (P[:, 1]-lo[1])*sy, (P[:, 2]-cz)*sz-back], 1)
    w = np.stack([loc[:, 0]*c+loc[:, 2]*s_, loc[:, 1], -loc[:, 0]*s_+loc[:, 2]*c], 1)+np.asarray(base, float)
    nn = N/np.array([sx, sy, sz]); nn /= np.maximum(np.linalg.norm(nn, axis=1, keepdims=True), 1e-9); nw = np.stack([nn[:, 0]*c+nn[:, 2]*s_, nn[:, 1], -nn[:, 0]*s_+nn[:, 2]*c], 1)
    Q = g.prims[key]; b = len(Q['p']); Q['p'] += w.tolist(); Q['n'] += nw.tolist(); Q['uv'] += UV.tolist(); Q['i'] += (I+b).tolist()
