#!/usr/bin/env python3
"""Reduce a .glb (e.g. a Meshy export) for mobile: fewer triangles (meshoptimizer simplifier, UV/normal aware) and smaller textures.
   usage: glb_optimize.py in.glb out.glb --triangles 60000 --texture 2048
   Needs numpy + Pillow and libmeshopt (build: g++ -O2 -shared -fPIC -o libmeshopt.so third_party/meshoptimizer/src/{simplifier,allocator,indexgenerator}.cpp).
   One mesh / one primitive per file (what Meshy exports). Textures: base colour + normal + metallic-roughness are resized (Lanczos) and re-encoded as JPEG."""
import argparse, ctypes, io, json, os, struct, sys
import numpy as np
from PIL import Image
Image.MAX_IMAGE_PIXELS = None
CT = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
NC = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4}

def read_glb(path):
    b = open(path, 'rb').read(); n = struct.unpack('<I', b[12:16])[0]
    j = json.loads(b[20:20 + n]); o = 20 + n; m = struct.unpack('<I', b[o:o + 4])[0]; return j, b[o + 8:o + 8 + m]
def accessor(j, bin0, i):
    a = j['accessors'][i]; bv = j['bufferViews'][a['bufferView']]; nc = NC[a['type']]; dt = np.dtype(CT[a['componentType']])
    off = bv.get('byteOffset', 0) + a.get('byteOffset', 0); stride = bv.get('byteStride', nc * dt.itemsize)
    if stride == nc * dt.itemsize: return np.frombuffer(bin0, dt, a['count'] * nc, off).reshape(a['count'], nc).copy()
    return np.stack([np.frombuffer(bin0, dt, nc, off + k * stride) for k in range(a['count'])])

def simplify(lib, pos, nrm, uv, idx, target_tris):
    attr = np.ascontiguousarray(np.hstack([nrm, uv]), np.float32); w = np.array([.6, .6, .6, 1.5, 1.5], np.float32)
    dst = np.zeros(len(idx), np.uint32); err = ctypes.c_float(0); P = ctypes.c_void_p
    lib.meshopt_simplifyWithAttributes.restype = ctypes.c_size_t
    n = lib.meshopt_simplifyWithAttributes(dst.ctypes.data_as(P), idx.ctypes.data_as(P), ctypes.c_size_t(len(idx)), pos.ctypes.data_as(P), ctypes.c_size_t(len(pos)), ctypes.c_size_t(12),
        attr.ctypes.data_as(P), ctypes.c_size_t(20), w.ctypes.data_as(P), ctypes.c_size_t(5), None, ctypes.c_size_t(target_tris * 3), ctypes.c_float(1.0), ctypes.c_uint(0), ctypes.byref(err))
    return dst[:n], err.value

def simplify_sloppy(lib, pos, idx, target_tris):
    """fallback for meshes the attribute-aware simplifier cannot reduce (thin railings, disconnected scraps): position-only, ignores topology"""
    dst = np.zeros(len(idx), np.uint32); err = ctypes.c_float(0); P = ctypes.c_void_p; lib.meshopt_simplifySloppy.restype = ctypes.c_size_t
    n = lib.meshopt_simplifySloppy(dst.ctypes.data_as(P), idx.ctypes.data_as(P), ctypes.c_size_t(len(idx)), pos.ctypes.data_as(P), ctypes.c_size_t(len(pos)), ctypes.c_size_t(12), None, ctypes.c_size_t(target_tris*3), ctypes.c_float(1.0), ctypes.byref(err))
    return dst[:n], err.value

def main():
    ap = argparse.ArgumentParser(); ap.add_argument('src'); ap.add_argument('dst'); ap.add_argument('--triangles', type=int, default=60000); ap.add_argument('--texture', type=int, default=2048)
    ap.add_argument('--lib', default=os.path.join(os.path.dirname(os.path.abspath(__file__)), 'libmeshopt.so')); ap.add_argument('--quality', type=int, default=90); a = ap.parse_args()
    lib = ctypes.CDLL(a.lib); j, bin0 = read_glb(a.src)
    prim = j['meshes'][0]['primitives'][0]; at = prim['attributes']
    pos = np.ascontiguousarray(accessor(j, bin0, at['POSITION']), np.float32); nrm = np.ascontiguousarray(accessor(j, bin0, at['NORMAL']), np.float32) if 'NORMAL' in at else np.zeros_like(pos)
    uv = np.ascontiguousarray(accessor(j, bin0, at['TEXCOORD_0']), np.float32); idx = np.ascontiguousarray(accessor(j, bin0, prim['indices'])[:, 0], np.uint32)
    t0 = len(idx) // 3; print(f'{os.path.basename(a.src)}: {t0:,} tris, {len(pos):,} verts')
    if t0 > a.triangles:
        idx, err = simplify(lib, pos, nrm, uv, idx, a.triangles); print(f'  -> {len(idx)//3:,} tris (relative error {err:.4f})')
        if len(idx)//3 > a.triangles*1.3: idx, err = simplify_sloppy(lib, pos, idx, a.triangles); print(f'  -> sloppy pass: {len(idx)//3:,} tris (relative error {err:.4f})')
    used, inv = np.unique(idx, return_inverse=True); pos, nrm, uv = pos[used], nrm[used], uv[used]; idx = inv.astype(np.uint32)
    nv = np.linalg.norm(nrm, axis=1, keepdims=True); nrm = np.where(nv > 1e-8, nrm / np.maximum(nv, 1e-8), nrm).astype(np.float32)
    # textures
    out = io.BytesIO(); views = []; images = []
    def add(data, target=None):
        while out.tell() % 4: out.write(b'\0')
        v = {'buffer': 0, 'byteOffset': out.tell(), 'byteLength': len(data)}
        if target: v['target'] = target
        out.write(data); views.append(v); return len(views) - 1
    accs = []
    def acc(arr, ct, typ, target, minmax=False):
        d = {'bufferView': add(arr.tobytes(), target), 'componentType': ct, 'count': int(len(arr)), 'type': typ}
        if minmax: d['min'] = [float(x) for x in arr.min(0)]; d['max'] = [float(x) for x in arr.max(0)]
        accs.append(d); return len(accs) - 1
    pa = acc(pos, 5126, 'VEC3', 34962, True); na = acc(nrm, 5126, 'VEC3', 34962); ua = acc(uv, 5126, 'VEC2', 34962); ia = acc(idx.reshape(-1, 1), 5125, 'SCALAR', 34963)
    for k, im in enumerate(j.get('images', [])):
        bv = j['bufferViews'][im['bufferView']]; I = Image.open(io.BytesIO(bin0[bv.get('byteOffset', 0):][:bv['byteLength']])).convert('RGB')
        if max(I.size) > a.texture: I = I.resize((a.texture, a.texture), Image.LANCZOS)
        buf = io.BytesIO(); I.save(buf, 'JPEG', quality=a.quality, subsampling=0 if k == 2 else 2); images.append({'bufferView': add(buf.getvalue()), 'mimeType': 'image/jpeg', 'name': im.get('name', f'img{k}')})
        print(f'  texture {k}: {I.size[0]}x{I.size[1]} {len(buf.getvalue())//1024} KB')
    g = {'asset': {'version': '2.0', 'generator': 'nexus glb_optimize'}, 'scene': j.get('scene', 0), 'scenes': j['scenes'], 'nodes': j['nodes'], 'materials': j.get('materials', []),
         'textures': j.get('textures', []), 'images': images, 'accessors': accs, 'bufferViews': views, 'buffers': [{'byteLength': out.tell()}],
         'meshes': [{'name': j['meshes'][0].get('name', 'mesh'), 'primitives': [{'attributes': {'POSITION': pa, 'NORMAL': na, 'TEXCOORD_0': ua}, 'indices': ia, 'material': prim.get('material', 0), 'mode': 4}]}]}
    if 'samplers' in j: g['samplers'] = j['samplers']
    js = json.dumps(g, separators=(',', ':')).encode(); js += b' ' * (-len(js) % 4); bn = out.getvalue(); bn += b'\0' * (-len(bn) % 4)
    open(a.dst, 'wb').write(struct.pack('<III', 0x46546C67, 2, 28 + len(js) + len(bn)) + struct.pack('<II', len(js), 0x4E4F534A) + js + struct.pack('<II', len(bn), 0x004E4942) + bn)
    print(f'  wrote {a.dst} ({os.path.getsize(a.dst)//1024} KB)')
main()
