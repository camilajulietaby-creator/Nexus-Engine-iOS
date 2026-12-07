#!/usr/bin/env python3
"""Post-process a decimated Meshy landmark GLB in place: flip triangles wound against their own vertex normals (they were back-face culled = holes seen from outside)
   and drop exact duplicate triangles. usage: fix_landmark.py Landmark_X.glb [...]   (same logic as gen_city_blocks.orient_and_dedupe)"""
import json, struct, sys, numpy as np
sys.path.insert(0, __import__('os').path.dirname(__import__('os').path.abspath(__file__)))
from gen_city_blocks import orient_and_dedupe
CT = {5121: np.uint8, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}; NC = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4, 'MAT4': 16}
for path in sys.argv[1:]:
    d = open(path, 'rb').read(); L = struct.unpack('<I', d[12:16])[0]; j = json.loads(d[20:20+L]); b = d[20+L+8:]
    def view(i): v = j['bufferViews'][i]; return b[v.get('byteOffset', 0):][:v['byteLength']]
    def acc(i): a = j['accessors'][i]; bv = j['bufferViews'][a['bufferView']]; nc = NC[a['type']]; return np.frombuffer(b, CT[a['componentType']], a['count']*nc, bv.get('byteOffset', 0)+a.get('byteOffset', 0)).reshape(a['count'], nc)
    newidx = {}; before = after = 0
    for me in j['meshes']:
        for p in me['primitives']:
            pos = acc(p['attributes']['POSITION']).astype(np.float32); nor = acc(p['attributes']['NORMAL']).astype(np.float32); idx = acc(p['indices'])[:, 0].astype(np.uint32)
            ni = orient_and_dedupe(pos, nor, idx); newidx[p['indices']] = ni; before += len(idx)//3; after += len(ni)//3
    out = bytearray(); views = []
    def add(data, target=None):
        while len(out) % 4: out.append(0)
        v = {'buffer': 0, 'byteOffset': len(out), 'byteLength': len(data)}
        if target: v['target'] = target
        out.extend(data); views.append(v); return len(views)-1
    remap = {}
    for ai, a in enumerate(j['accessors']):
        if 'bufferView' not in a: continue
        if ai in newidx: arr = newidx[ai].astype(np.uint32); a['count'] = len(arr); a['componentType'] = 5125; a.pop('byteOffset', None); a['bufferView'] = add(arr.tobytes(), 34963)
        else:
            bv = j['bufferViews'][a['bufferView']]; nc = NC[a['type']]; arr = acc(ai); st = bv.get('byteStride'); a.pop('byteOffset', None); a['bufferView'] = add(np.ascontiguousarray(arr).tobytes(), bv.get('target'))
    for im in j.get('images', []):
        if 'bufferView' in im: im['bufferView'] = add(view(im['bufferView']))
    j['bufferViews'] = views; j['buffers'] = [{'byteLength': len(out)}]
    js = json.dumps(j, separators=(',', ':')).encode(); js += b' '*(-len(js) % 4); bb = bytes(out)+b'\0'*(-len(out) % 4)
    open(path, 'wb').write(struct.pack('<III', 0x46546C67, 2, 28+len(js)+len(bb))+struct.pack('<II', len(js), 0x4E4F534A)+js+struct.pack('<II', len(bb), 0x004E4942)+bb)
    print(path.split('/')[-1], 'tris', before, '->', after)
