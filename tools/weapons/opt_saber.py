#!/usr/bin/env python3
"""Optimise the starter Quinque (Meshy 'Ornate Curved Saber', supplied by the project owner) for mobile: textures 4K -> 1024/512, re-orient so the grip centre is the origin and the blade points +Y, scale to ~1.25 m.
   usage: opt_saber.py <source.glb> [out.glb]   (default out: assets/models/Quinque_Sable.glb)"""
import json, struct, sys, io, os
import numpy as np
from PIL import Image
src = sys.argv[1]; out = sys.argv[2] if len(sys.argv) > 2 else os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'assets', 'models', 'Quinque_Sable.glb')
d = open(src, 'rb').read(); l = struct.unpack('<I', d[12:16])[0]; j = json.loads(d[20:20+l]); b = d[20+l+8:]
def view(i): bv = j['bufferViews'][i]; return b[bv.get('byteOffset', 0):bv.get('byteOffset', 0)+bv['byteLength']]
def acc(i, dt, n): a = j['accessors'][i]; return np.frombuffer(view(a['bufferView']), dt)[:a['count']*n].reshape(-1, n) if n > 1 else np.frombuffer(view(a['bufferView']), dt)[:a['count']]
pr = j['meshes'][0]['primitives'][0]; at = pr['attributes']
pos = acc(at['POSITION'], np.float32, 3).copy(); nor = acc(at['NORMAL'], np.float32, 3).copy(); uv = acc(at['TEXCOORD_0'], np.float32, 2).copy(); ia = j['accessors'][pr['indices']]; idx = np.frombuffer(view(ia['bufferView']), {5123: np.uint16, 5125: np.uint32}[ia['componentType']])[:ia['count']].astype(np.uint32)
GRIP = np.array([.65, pos[:, 1].mean(), 0.0], np.float32); SC = 1.25/1.9                                   # grip centre (handle spans x .35 .. .95), total length 1.9 m -> 1.25 m
def rot(v): return np.stack([v[:, 1], -v[:, 0], v[:, 2]], 1)                                              # (x,y,z) -> (y,-x,z): blade (-x) now points +y
pos = rot(pos-GRIP)*SC; nor = rot(nor); nor /= np.maximum(np.linalg.norm(nor, axis=1, keepdims=True), 1e-9)
imgs = []
for k, (size, fmt) in enumerate(((1024, 'JPEG'), (512, 'JPEG'), (1024, 'PNG'))):                         # base colour, metal/roughness, normal
    im = Image.open(io.BytesIO(view(j['images'][k]['bufferView']))).convert('RGB'); im = im.resize((size, size), Image.LANCZOS); bb = io.BytesIO()
    im.save(bb, fmt, **({'quality': 88} if fmt == 'JPEG' else {'optimize': True})); imgs.append((bb.getvalue(), 'image/jpeg' if fmt == 'JPEG' else 'image/png'))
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
a_pos = addacc(pos.astype(np.float32), 5126, 'VEC3', 34962, True); a_nor = addacc(nor.astype(np.float32), 5126, 'VEC3', 34962); a_uv = addacc(uv.astype(np.float32), 5126, 'VEC2', 34962); a_idx = addacc(idx, 5125, 'SCALAR', 34963)
images = [{'bufferView': add(data), 'mimeType': mt} for data, mt in imgs]
mat = json.loads(json.dumps(j['materials'][0])); mat['doubleSided'] = False; mat['pbrMetallicRoughness']['metallicFactor'] = 1.0; mat['pbrMetallicRoughness']['roughnessFactor'] = 1.0
out_j = {'asset': {'version': '2.0', 'generator': 'nexus opt_saber.py'}, 'scene': 0, 'scenes': [{'nodes': [0]}], 'nodes': [{'mesh': 0, 'name': 'Quinque Sable'}], 'meshes': [{'name': 'Sable', 'primitives': [{'attributes': {'POSITION': a_pos, 'NORMAL': a_nor, 'TEXCOORD_0': a_uv}, 'indices': a_idx, 'material': 0}]}],
         'materials': [mat], 'textures': [{'source': i, 'sampler': 0} for i in range(3)], 'images': images, 'samplers': [{'magFilter': 9729, 'minFilter': 9987, 'wrapS': 10497, 'wrapT': 10497}], 'accessors': accs, 'bufferViews': views, 'buffers': [{'byteLength': len(bin_)}]}
js = json.dumps(out_j, separators=(',', ':')).encode(); js += b' '*((4-len(js) % 4) % 4)
while len(bin_) % 4: bin_.append(0)
open(out, 'wb').write(struct.pack('<III', 0x46546C67, 2, 12+8+len(js)+8+len(bin_))+struct.pack('<II', len(js), 0x4E4F534A)+js+struct.pack('<II', len(bin_), 0x004E4942)+bytes(bin_))
print(out, os.path.getsize(out)//1024, 'KB', len(idx)//3, 'tris; extents', pos.min(0).round(2), pos.max(0).round(2))
