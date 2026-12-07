#!/usr/bin/env python3
"""Optimise a Meshy-generated landmark building (owner-supplied) for mobile: origin = footprint centre at ground level, scaled to metres,
   UV-aware vertex-cluster decimation to the triangle budget, textures 1024-2048. usage: opt_landmark.py <site|garage> <source.glb>"""
import json, struct, sys, io, os
import numpy as np
from PIL import Image
# The Meshy models are solid shells (windows/doors are painted recesses), so a doorway is cut and a real room is built behind it:
#  cut = (face axis, x0,x1, y0,y1, z0,z1) box whose triangles are removed; room = (x0,x1, y0,y1, z0,z1) interior box; door = (axis, lateral lo, lateral hi, y1, outer plane, inner plane)
CFG = {'site': dict(scale=10.0, tris=140000, out='Landmark_Obra.glb', cut=(-1.3, 1.3, 0.0, 2.8, -9.8, -6.9), room=(-5.6, 4.2, 0.05, 3.2, -6.8, 2.6), door=('z', -1.3, 1.3, 2.8, -9.75, -6.8),
                lights=[[-0.7, 2.4, -2.0], [-0.7, 2.4, -5.0]]),
       'garage': dict(scale=13.0, tris=100000, out='Landmark_Garaje.glb', cut=(11.5, 12.6, 0.0, 2.55, -5.4, -2.1), room=(-11.4, 11.4, 0.05, 4.2, -6.45, 6.45), door=('x', -5.4, -2.1, 2.55, 12.45, 11.4),
                lights=[[-6.0, 3.6, 0.0], [0.0, 3.6, 0.0], [6.0, 3.6, 0.0]])}
name = sys.argv[1]; src = sys.argv[2]; C = CFG[name]; out = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'assets', 'models', 'city', C['out'])
d = open(src, 'rb').read(); l = struct.unpack('<I', d[12:16])[0]; j = json.loads(d[20:20+l]); b = d[20+l+8:]
def view(i): bv = j['bufferViews'][i]; return b[bv.get('byteOffset', 0):bv.get('byteOffset', 0)+bv['byteLength']]
def acc(i, dt, n): a = j['accessors'][i]; return np.frombuffer(view(a['bufferView']), dt)[:a['count']*n].reshape(-1, n)
pr = j['meshes'][0]['primitives'][0]; at = pr['attributes']
pos = acc(at['POSITION'], np.float32, 3).astype(np.float64); nor = acc(at['NORMAL'], np.float32, 3).astype(np.float64); uv = acc(at['TEXCOORD_0'], np.float32, 2).astype(np.float64); ia = j['accessors'][pr['indices']]
idx = np.frombuffer(view(ia['bufferView']), {5123: np.uint16, 5125: np.uint32}[ia['componentType']])[:ia['count']].astype(np.int64).reshape(-1, 3)
c0 = (pos.min(0)+pos.max(0))/2; pos = (pos-np.array([c0[0], pos[:, 1].min(), c0[2]]))*C['scale']
def cluster(cell, uvres=96):
    key = np.concatenate([np.floor(pos/cell), np.floor(uv*uvres), (nor > 0)], 1).astype(np.int64); _, inv, cnt = np.unique(key, axis=0, return_inverse=True, return_counts=True); inv = inv.ravel(); n = len(cnt)
    P = np.zeros((n, 3)); N = np.zeros((n, 3)); U = np.zeros((n, 2)); np.add.at(P, inv, pos); np.add.at(N, inv, nor); np.add.at(U, inv, uv); P /= cnt[:, None]; U /= cnt[:, None]; N /= np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-9)
    t = inv[idx]; ok = (t[:, 0] != t[:, 1]) & (t[:, 1] != t[:, 2]) & (t[:, 0] != t[:, 2]); return P, N, U, t[ok]
if len(idx) > C['tris']:
    lo_c, hi_c = .01, 1.2
    for _ in range(14):                                                                # bisect the cell size to land just under the triangle budget
        mid = (lo_c+hi_c)/2; r = cluster(mid, 96)
        if len(r[3]) > C['tris']: lo_c = mid
        else: hi_c = mid
    pos, nor, uv, idx = cluster(hi_c, 96)
    used = np.unique(idx); remap = -np.ones(len(pos), np.int64); remap[used] = np.arange(len(used)); pos, nor, uv, idx = pos[used], nor[used], uv[used], remap[idx]

def quad(pts, n):                                                                      # interior quad facing along n, uv in metres/2 (tiling texture)
    pts = np.array(pts, float); e1 = pts[1]-pts[0]; e2 = pts[3]-pts[0]; u = np.array([np.linalg.norm(e1), 0]); v = np.array([0, np.linalg.norm(e2)])
    return pts, np.tile(np.array(n, float), (4, 1)), np.array([[0, 0], [u[0]/2, 0], [u[0]/2, v[1]/2], [0, v[1]/2]]), np.array([[0, 1, 2], [0, 2, 3]])
def build_room(C):
    x0, x1, y0, y1, z0, z1 = C['room']; ax, lo, hi, dy, outer, inner = C['door']; floor = []; walls = []
    floor.append(quad([(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)], (0, 1, 0))); floor.append(quad([(x0, y1, z1), (x1, y1, z1), (x1, y1, z0), (x0, y1, z0)], (0, -1, 0)))
    def wallq(a, b, c, d, n, hole=None): walls.append(quad([a, b, c, d], n))
    # four walls; the one holding the door is split around the opening
    if ax == 'z':
        wallq((x1, y0, z1), (x0, y0, z1), (x0, y1, z1), (x1, y1, z1), (0, 0, -1)); wallq((x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0), (0, 0, 1)) if False else None
        wallq((x0, y0, z1), (x0, y0, z0), (x0, y1, z0), (x0, y1, z1), (1, 0, 0)); wallq((x1, y0, z0), (x1, y0, z1), (x1, y1, z1), (x1, y1, z0), (-1, 0, 0))
        wallq((x0, y0, z0), (lo, y0, z0), (lo, y1, z0), (x0, y1, z0), (0, 0, 1)); wallq((hi, y0, z0), (x1, y0, z0), (x1, y1, z0), (hi, y1, z0), (0, 0, 1)); wallq((lo, dy, z0), (hi, dy, z0), (hi, y1, z0), (lo, y1, z0), (0, 0, 1))
        sgn = -1 if outer < inner else 1                                               # tunnel from the outer plane to the room wall
        tz0, tz1 = outer, inner
        wallq((lo, y0, tz0), (lo, y0, tz1), (lo, dy, tz1), (lo, dy, tz0), (1, 0, 0)); wallq((hi, y0, tz1), (hi, y0, tz0), (hi, dy, tz0), (hi, dy, tz1), (-1, 0, 0)); wallq((lo, dy, tz0), (lo, dy, tz1), (hi, dy, tz1), (hi, dy, tz0), (0, -1, 0))
        floor.append(quad([(lo, y0, tz0), (hi, y0, tz0), (hi, y0, tz1), (lo, y0, tz1)], (0, 1, 0)))
    else:
        wallq((x0, y0, z0), (x0, y0, z1), (x0, y1, z1), (x0, y1, z0), (1, 0, 0)); wallq((x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1), (0, 0, -1)); wallq((x1, y0, z0), (x0, y0, z0), (x0, y1, z0), (x1, y1, z0), (0, 0, 1))
        wallq((x1, y0, z1), (x1, y0, hi), (x1, y1, hi), (x1, y1, z1), (-1, 0, 0)); wallq((x1, y0, lo), (x1, y0, z0), (x1, y1, z0), (x1, y1, lo), (-1, 0, 0)); wallq((x1, dy, lo), (x1, dy, hi), (x1, y1, hi), (x1, y1, lo), (-1, 0, 0))
        tx0, tx1 = inner, outer
        wallq((tx0, y0, lo), (tx1, y0, lo), (tx1, dy, lo), (tx0, dy, lo), (0, 0, 1)); wallq((tx1, y0, hi), (tx0, y0, hi), (tx0, dy, hi), (tx1, dy, hi), (0, 0, -1)); wallq((tx0, dy, hi), (tx1, dy, hi), (tx1, dy, lo), (tx0, dy, lo), (0, -1, 0))
        floor.append(quad([(tx0, y0, lo), (tx1, y0, lo), (tx1, y0, hi), (tx0, y0, hi)], (0, 1, 0)))
    def merge(L):
        P, N, U, I, o = [], [], [], [], 0
        for p, n, u, i in L: P.append(p); N.append(n); U.append(u); I.append(i+o); o += len(p)
        return np.concatenate(P), np.concatenate(N), np.concatenate(U), np.concatenate(I)
    return merge(floor), merge(walls)
cx0, cx1, cy0, cy1, cz0, cz1 = C['cut']
def clip_poly(poly, ax, val, keep_ge):                                                 # Sutherland-Hodgman against one axis-aligned plane; poly = list of (pos3, nor3, uv2) tuples
    out = []
    for k in range(len(poly)):
        a, b = poly[k], poly[(k+1) % len(poly)]; da = a[0][ax]-val; db = b[0][ax]-val; ina = (da >= 0) if keep_ge else (da <= 0); inb = (db >= 0) if keep_ge else (db <= 0)
        if ina: out.append(a)
        if ina != inb:
            t = da/(da-db); out.append(tuple(a[q]+(b[q]-a[q])*t for q in range(3)))
    return out
def cut_doorway(pos, nor, uv, idx, C):
    """remove the door rectangle exactly: wall triangles are CLIPPED against it (no ragged holes from dropping whole triangles)"""
    dax = 0 if C['door'][0] == 'x' else 2; lax = 2 if dax == 0 else 0; dlo, dhi = (cx0, cx1) if dax == 0 else (cz0, cz1); llo, lhi = (cz0, cz1) if dax == 0 else (cx0, cx1)
    P, N, U = [pos], [nor], [uv]; keep = []; newtris = []; base = len(pos)
    for ti, t in enumerate(idx):
        pp = pos[t]; c = pp.mean(0)
        if not (dlo <= c[dax] <= dhi): keep.append(t); continue
        if pp[:, lax].max() < llo or pp[:, lax].min() > lhi or pp[:, 1].max() < cy0 or pp[:, 1].min() > cy1: keep.append(t); continue
        rem = [(pos[v].astype(float), nor[v].astype(float), uv[v].astype(float)) for v in t]; pieces = []
        for ax, val, ge in ((lax, llo, False), (lax, lhi, True), (1, cy0, False), (1, cy1, True)):       # the parts of the triangle outside the rectangle, one half-plane at a time
            part = clip_poly(rem, ax, val, ge)
            if len(part) >= 3: pieces.append(part)
            rem = clip_poly(rem, ax, val, not ge)
            if len(rem) < 3: break
        for part in pieces:
            for k in range(1, len(part)-1): newtris.append((part[0], part[k], part[k+1]))
    if newtris:
        np_, nn_, nu_ = [], [], []
        for tri in newtris:
            for v in tri: np_.append(v[0]); nn_.append(v[1]/ (np.linalg.norm(v[1])+1e-9)); nu_.append(v[2])
        pos = np.concatenate([pos, np.array(np_, np.float32)]); nor = np.concatenate([nor, np.array(nn_, np.float32)]); uv = np.concatenate([uv, np.array(nu_, np.float32)])
        keep += [np.array([base+3*k, base+3*k+1, base+3*k+2]) for k in range(len(newtris))]
    return pos, nor, uv, np.array(keep, np.int64)
n0 = len(idx); pos, nor, uv, idx = cut_doorway(pos, nor, uv, idx, C); print('doorway: clipped, triangles', n0, '->', len(idx))
used = np.unique(idx); remap = -np.ones(len(pos), np.int64); remap[used] = np.arange(len(used)); pos, nor, uv, idx = pos[used], nor[used], uv[used], remap[idx]
ROOM = build_room(C)
def tex_png(base, grain, size=256, seed=1):
    r = np.random.default_rng(seed); a = np.clip(np.array(base, float)[None, None, :]+r.normal(0, grain, (size, size, 1)), 0, 255).astype(np.uint8)
    for k in range(0, size, 64): a[k:k+1] = (a[k:k+1]*.8).astype(np.uint8); a[:, k:k+1] = (a[:, k:k+1]*.8).astype(np.uint8)
    b = io.BytesIO(); Image.fromarray(a, 'RGB').save(b, 'PNG', optimize=True); return b.getvalue()
imgs = []
for k, (size, fmt) in enumerate(((2048, 'JPEG'), (1024, 'JPEG'), (1024, 'PNG'))):
    im = Image.open(io.BytesIO(view(j['images'][k]['bufferView']))).convert('RGB').resize((size, size), Image.LANCZOS); bb = io.BytesIO(); im.save(bb, fmt, **({'quality': 88} if fmt == 'JPEG' else {'optimize': True})); imgs.append((bb.getvalue(), 'image/jpeg' if fmt == 'JPEG' else 'image/png'))
imgs.append((tex_png((92, 92, 96), 7, seed=3), 'image/png')); imgs.append((tex_png((150, 142, 128), 5, seed=4), 'image/png'))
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
prims = [{'attributes': {'POSITION': a_pos, 'NORMAL': a_nor, 'TEXCOORD_0': a_uv}, 'indices': a_idx, 'material': 0}]
for mi, (pp, nn, uu, ii) in ((1, ROOM[0]), (2, ROOM[1])):
    prims.append({'attributes': {'POSITION': addacc(pp.astype(np.float32), 5126, 'VEC3', 34962, True), 'NORMAL': addacc(nn.astype(np.float32), 5126, 'VEC3', 34962), 'TEXCOORD_0': addacc(uu.astype(np.float32), 5126, 'VEC2', 34962)}, 'indices': addacc(ii.reshape(-1).astype(np.uint16), 5123, 'SCALAR', 34963), 'material': mi})
images = [{'bufferView': add(data), 'mimeType': mt} for data, mt in imgs]
mat = json.loads(json.dumps(j['materials'][0])); mat['doubleSided'] = False
out_j = {'asset': {'version': '2.0', 'generator': 'nexus opt_landmark.py'}, 'scene': 0, 'scenes': [{'nodes': [0]}], 'nodes': [{'mesh': 0, 'name': 'Landmark '+name}], 'meshes': [{'name': name, 'primitives': prims}],
         'materials': [mat, {'pbrMetallicRoughness': {'baseColorTexture': {'index': 3}, 'metallicFactor': 0.0, 'roughnessFactor': .9}, 'doubleSided': True}, {'pbrMetallicRoughness': {'baseColorTexture': {'index': 4}, 'metallicFactor': 0.0, 'roughnessFactor': .95}, 'doubleSided': True}], 'textures': [{'source': i, 'sampler': 0} for i in range(5)], 'images': images, 'samplers': [{'magFilter': 9729, 'minFilter': 9987, 'wrapS': 10497, 'wrapT': 10497}], 'accessors': accs, 'bufferViews': views, 'buffers': [{'byteLength': len(bin_)}]}
js = json.dumps(out_j, separators=(',', ':')).encode(); js += b' '*((4-len(js) % 4) % 4)
while len(bin_) % 4: bin_.append(0)
open(out, 'wb').write(struct.pack('<III', 0x46546C67, 2, 12+8+len(js)+8+len(bin_))+struct.pack('<II', len(js), 0x4E4F534A)+js+struct.pack('<II', len(bin_), 0x004E4942)+bytes(bin_))
print(name, os.path.basename(out), os.path.getsize(out)//1024, 'KB', len(idx), 'tris', len(pos), 'verts; extents', pos.min(0).round(2), pos.max(0).round(2))

json.dump([dict(pos=p, color=[1.0, .93, .8], intensity=26.0, range=9.0, kind='lamp') for p in C['lights']], open(out.replace('.glb', '.lights.json'), 'w'))
