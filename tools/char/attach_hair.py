#!/usr/bin/env python3
"""Attach a (decimated) hair GLB to a rigged body GLB: the hair becomes a second primitive of the body mesh, rigidly skinned to mixamorig:Head.
   usage: attach_hair.py BODY_RIGGED.glb HAIR.glb OUT.glb [--width 1.25] [--rim .45] [--back .0] [--lift 0]
   Placement is fitted to the body's own head: the hair's core width (~1.2 in source units) becomes `width` x the head width; its rim (source y=.55) lands at `rim` of the head height
   (0 = chin, 1 = top); the fringe faces +z. Needs numpy."""
import json, struct, sys, argparse
import numpy as np
CT = {5121: np.uint8, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}; NC = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4, 'MAT4': 16}
def read(path):
    d = open(path, 'rb').read(); l = struct.unpack('<I', d[12:16])[0]; return json.loads(d[20:20+l]), d[20+l+8:]
def acc(j, b, i):
    a = j['accessors'][i]; bv = j['bufferViews'][a['bufferView']]; nc = NC[a['type']]; return np.frombuffer(b, CT[a['componentType']], a['count']*nc, bv.get('byteOffset', 0)+a.get('byteOffset', 0)).reshape(a['count'], nc)
ap = argparse.ArgumentParser(); ap.add_argument('body'); ap.add_argument('hair'); ap.add_argument('out'); ap.add_argument('--width', type=float, default=1.25); ap.add_argument('--rim', type=float, default=.45)
ap.add_argument('--back', type=float, default=0.0); ap.add_argument('--lift', type=float, default=0.0); ap.add_argument('--skin', type=float, nargs=3, default=None, help='body base colour r g b (0..1): the mannequin is white'); a = ap.parse_args()
bj, bb = read(a.body); hj, hb = read(a.hair)
bp = bj['meshes'][0]['primitives'][0]; at = bp['attributes']; pos = acc(bj, bb, at['POSITION']).astype(float); J = acc(bj, bb, at['JOINTS_0']).astype(int); W = acc(bj, bb, at['WEIGHTS_0'])
joints = bj['skins'][0]['joints']; hidx = [bj['nodes'][n]['name'] for n in joints].index('mixamorig:Head')
dom = J[np.arange(len(J)), W.argmax(1)]; hv = pos[dom == hidx]; lo, hi = hv.min(0), hv.max(0); height = hi[1]-lo[1]; hw = hi[0]-lo[0]; c = (lo+hi)/2
print(f'head verts {len(hv)}  width {hw:.3f} height {height:.3f} depth {hi[2]-lo[2]:.3f}')
hp = hj['meshes'][0]['primitives'][0]; hpos = acc(hj, hb, hp['attributes']['POSITION']).astype(float); hnor = acc(hj, hb, hp['attributes']['NORMAL']).astype(np.float32); huv = acc(hj, hb, hp['attributes']['TEXCOORD_0']).astype(np.float32); hidx_ = acc(hj, hb, hp['indices'])[:, 0].astype(np.uint32)
s = hw*a.width/1.2; newpos = (hpos-np.array([0, .55, 0]))*s+np.array([c[0], lo[1]+a.rim*height+a.lift, c[2]+a.back]); print('scale', round(s, 3))
if a.skin: bj['materials'][0].setdefault('pbrMetallicRoughness', {})['baseColorFactor'] = list(a.skin)+[1.0]; bj['materials'][0]['pbrMetallicRoughness'].update(metallicFactor=0.0, roughnessFactor=.8)
bin_ = bytearray(bb)
def add(arr, target=None):
    while len(bin_) % 4: bin_.append(0)
    bv = {'buffer': 0, 'byteOffset': len(bin_), 'byteLength': arr.nbytes}
    if target: bv['target'] = target
    bin_.extend(arr.tobytes()); bj['bufferViews'].append(bv); return len(bj['bufferViews'])-1
def addacc(arr, ct, typ, target=None, mm=False):
    d = {'bufferView': add(arr, target), 'componentType': ct, 'count': int(len(arr)), 'type': typ}
    if mm: d['min'] = [float(x) for x in arr.min(0)]; d['max'] = [float(x) for x in arr.max(0)]
    bj['accessors'].append(d); return len(bj['accessors'])-1
n = len(newpos); jn = np.zeros((n, 4), np.uint16); jn[:, 0] = hidx; wt = np.zeros((n, 4), np.float32); wt[:, 0] = 1
him = hj['images'][0]; hbv = hj['bufferViews'][him['bufferView']]; tex = hb[hbv.get('byteOffset', 0):][:hbv['byteLength']]
bj.setdefault('images', []).append({'bufferView': add(np.frombuffer(tex, np.uint8)), 'mimeType': him.get('mimeType', 'image/jpeg'), 'name': 'hair'})
bj.setdefault('samplers', [{'magFilter': 9729, 'minFilter': 9987, 'wrapS': 10497, 'wrapT': 10497}]); bj.setdefault('textures', []).append({'source': len(bj['images'])-1, 'sampler': 0})
bj['materials'].append({'name': 'hair', 'pbrMetallicRoughness': {'baseColorTexture': {'index': len(bj['textures'])-1}, 'metallicFactor': 0.0, 'roughnessFactor': .9}, 'doubleSided': True})
prim = {'attributes': {'POSITION': addacc(newpos.astype(np.float32), 5126, 'VEC3', 34962, True), 'NORMAL': addacc(hnor, 5126, 'VEC3', 34962), 'TEXCOORD_0': addacc(huv, 5126, 'VEC2', 34962),
        'JOINTS_0': addacc(jn, 5123, 'VEC4', 34962), 'WEIGHTS_0': addacc(wt, 5126, 'VEC4', 34962)}, 'indices': addacc(hidx_.reshape(-1, 1), 5125, 'SCALAR', 34963), 'material': len(bj['materials'])-1}
bj['meshes'][0]['primitives'].append(prim); bj['buffers'][0]['byteLength'] = len(bin_)
js = json.dumps(bj, separators=(',', ':')).encode(); js += b' '*((4-len(js) % 4) % 4)
while len(bin_) % 4: bin_.append(0)
open(a.out, 'wb').write(struct.pack('<III', 0x46546C67, 2, 28+len(js)+len(bin_)) + struct.pack('<II', len(js), 0x4E4F534A) + js + struct.pack('<II', len(bin_), 0x004E4942) + bytes(bin_))
print('wrote', a.out, len(bin_)//1024, 'KB')
