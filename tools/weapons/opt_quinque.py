#!/usr/bin/env python3
"""Optimise a Meshy-generated Quinque for mobile (own project asset, supplied by the owner): re-orient (grip centre = origin, blade +Y, width +X), scale to a target length,
   UV-aware vertex-cluster decimation to <= ~60k triangles, textures 4K -> 1024 (base) / 512 (metal-rough) / 1024 (normal).
   usage: opt_quinque.py <reaper|bone|lance|sable|case> <source.glb> [out.glb]"""
import json, struct, sys, io, os
import numpy as np
from PIL import Image
CFG = {   # blade = direction from butt to tip (old coords) ; width = flat side direction ; grip = fraction along the blade axis (0 butt .. 1 tip) ; length = target metres ; out = file
 'sable': dict(blade=(-1, 0, 0), width=(0, 1, 0), grip=.66, length=1.25, out='Quinque_Sable.glb', tris=70000),
 'reaper': dict(blade=(0, 1, 0), width=(1, 0, 0), grip=.30, length=1.7, out='Quinque_Reaper.glb', tris=60000),
 'bone': dict(blade=(-1, 0, 0), width=(0, 0, 1), grip=.14, length=1.35, out='Quinque_BoneBlade.glb', tris=60000),
 'case': dict(blade=(0, 1, 0), width=(1, 0, 0), grip=.96, length=.40, out='Maletin.glb', tris=30000, uvres=24),
 'lance': dict(blade=None, width=(0, 0, 1), grip=.18, length=1.9, out='Quinque_Lanza.glb', tris=60000)}
name = sys.argv[1]; src = sys.argv[2]; C = CFG[name]; out = sys.argv[3] if len(sys.argv) > 3 else os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'assets', 'models', C['out'])
d = open(src, 'rb').read(); l = struct.unpack('<I', d[12:16])[0]; j = json.loads(d[20:20+l]); b = d[20+l+8:]
def view(i): bv = j['bufferViews'][i]; return b[bv.get('byteOffset', 0):bv.get('byteOffset', 0)+bv['byteLength']]
def acc(i, dt, n): a = j['accessors'][i]; return np.frombuffer(view(a['bufferView']), dt)[:a['count']*n].reshape(-1, n)
pr = j['meshes'][0]['primitives'][0]; at = pr['attributes']
pos = acc(at['POSITION'], np.float32, 3).astype(np.float64); nor = acc(at['NORMAL'], np.float32, 3).astype(np.float64); uv = acc(at['TEXCOORD_0'], np.float32, 2).astype(np.float64); ia = j['accessors'][pr['indices']]
idx = np.frombuffer(view(ia['bufferView']), {5123: np.uint16, 5125: np.uint32}[ia['componentType']])[:ia['count']].astype(np.int64).reshape(-1, 3)
blade = C['blade']
if blade is None:                                                                      # lance lies diagonally: principal axis, sign so the thin tip end is +
    c = pos-pos.mean(0); w, V = np.linalg.eigh(c.T@c); ax = V[:, -1]; proj = c@ax; hi = proj > np.percentile(proj, 75); lo = proj < np.percentile(proj, 25)
    spread = lambda m: np.linalg.norm(c[m]-np.outer(proj[m], ax), axis=1).mean(); blade = ax if spread(hi) < spread(lo) else -ax          # thinner end = tip
blade = np.array(blade, float); blade /= np.linalg.norm(blade); width = np.array(C['width'], float); width -= blade*(width@blade); width /= np.linalg.norm(width); third = np.cross(width, blade)
R = np.stack([width, blade, third])                                                    # rows: new x, y, z
pb = pos@blade; lo_, hi_ = pb.min(), pb.max(); g = lo_+C['grip']*(hi_-lo_); sl = np.abs(pb-g) < (hi_-lo_)*.02; grip = pos[sl].mean(0) if sl.any() else pos.mean(0); grip = grip-blade*(grip@blade)+blade*g
SC = C['length']/(hi_-lo_); pos = ((pos-grip)@R.T)*SC; nor = nor@R.T; nor /= np.maximum(np.linalg.norm(nor, axis=1, keepdims=True), 1e-9)
def cluster(cell, uvres=96):
    key = np.concatenate([np.floor(pos/cell), np.floor(uv*uvres), (nor > 0)], 1).astype(np.int64); _, inv, cnt = np.unique(key, axis=0, return_inverse=True, return_counts=True); inv = inv.ravel(); n = len(cnt)
    P = np.zeros((n, 3)); N = np.zeros((n, 3)); U = np.zeros((n, 2)); np.add.at(P, inv, pos); np.add.at(N, inv, nor); np.add.at(U, inv, uv); P /= cnt[:, None]; U /= cnt[:, None]; N /= np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-9)
    t = inv[idx]; ok = (t[:, 0] != t[:, 1]) & (t[:, 1] != t[:, 2]) & (t[:, 0] != t[:, 2]); return P, N, U, t[ok]
if len(idx) > C['tris']:
    lo_c, hi_c = .0005, .05
    for _ in range(14):                                                                # bisect the cell size to land just under the triangle budget
        mid = (lo_c+hi_c)/2; r = cluster(mid, C.get('uvres', 96))
        if len(r[3]) > C['tris']: lo_c = mid
        else: hi_c = mid
    pos, nor, uv, idx = cluster(hi_c, C.get('uvres', 96))
    used = np.unique(idx); remap = -np.ones(len(pos), np.int64); remap[used] = np.arange(len(used)); pos, nor, uv, idx = pos[used], nor[used], uv[used], remap[idx]
imgs = []
for k, (size, fmt) in enumerate(((1024, 'JPEG'), (512, 'JPEG'), (1024, 'PNG'))):
    im = Image.open(io.BytesIO(view(j['images'][k]['bufferView']))).convert('RGB').resize((size, size), Image.LANCZOS); bb = io.BytesIO(); im.save(bb, fmt, **({'quality': 88} if fmt == 'JPEG' else {'optimize': True})); imgs.append((bb.getvalue(), 'image/jpeg' if fmt == 'JPEG' else 'image/png'))
bin_ = bytearray(); views = []; accs = []
def add(data, target=None):
    while len(bin_) % 4: bin_.append(0)
    v = {'buffer': 0, 'byteOffset': len(bin_), 'byteLength': len(data)}
    if target: v['target'] = target
    bin_.extend(data); views.append(v); return len(views)-1
def addacc(arr, ct, typ, tgt, mm=False):
    dd = {'bufferView': add(arr.tobytes(), tgt), 'componentType': ct, 'count': len(arr), 'type': typ}
    if mm: dd['min'] = [float(x) for x in arr.min(0)]; dd['max'] = [float(x) for x in arr.max(0)]
    accs.append(dd); return len(accs)-1
use16 = len(pos) < 65535
a_pos = addacc(pos.astype(np.float32), 5126, 'VEC3', 34962, True); a_nor = addacc(nor.astype(np.float32), 5126, 'VEC3', 34962); a_uv = addacc(uv.astype(np.float32), 5126, 'VEC2', 34962)
a_idx = addacc(idx.reshape(-1).astype(np.uint16 if use16 else np.uint32), 5123 if use16 else 5125, 'SCALAR', 34963)
images = [{'bufferView': add(data), 'mimeType': mt} for data, mt in imgs]
mat = json.loads(json.dumps(j['materials'][0])); mat['doubleSided'] = False
out_j = {'asset': {'version': '2.0', 'generator': 'nexus opt_quinque.py'}, 'scene': 0, 'scenes': [{'nodes': [0]}], 'nodes': [{'mesh': 0, 'name': 'Quinque '+name}], 'meshes': [{'name': name, 'primitives': [{'attributes': {'POSITION': a_pos, 'NORMAL': a_nor, 'TEXCOORD_0': a_uv}, 'indices': a_idx, 'material': 0}]}],
         'materials': [mat], 'textures': [{'source': i, 'sampler': 0} for i in range(3)], 'images': images, 'samplers': [{'magFilter': 9729, 'minFilter': 9987, 'wrapS': 10497, 'wrapT': 10497}], 'accessors': accs, 'bufferViews': views, 'buffers': [{'byteLength': len(bin_)}]}
js = json.dumps(out_j, separators=(',', ':')).encode(); js += b' '*((4-len(js) % 4) % 4)
while len(bin_) % 4: bin_.append(0)
open(out, 'wb').write(struct.pack('<III', 0x46546C67, 2, 12+8+len(js)+8+len(bin_))+struct.pack('<II', len(js), 0x4E4F534A)+js+struct.pack('<II', len(bin_), 0x004E4942)+bytes(bin_))
print(name, os.path.basename(out), os.path.getsize(out)//1024, 'KB', len(idx), 'tris', len(pos), 'verts; extents', pos.min(0).round(2), pos.max(0).round(2))
