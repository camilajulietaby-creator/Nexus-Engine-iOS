#!/usr/bin/env python3
"""Validates assets/models/madero/arch_*.glb: GLB container, glTF accessor/bounds rules, size/triangle/texture budgets, geometry sanity.
Optionally (--importer) also builds + runs a tiny tool against the repo's own engine/assets/GltfImporter (needs g++, ~10 s).
   python3 tools/madero/arch/validate.py [--importer] [files...]"""
import os, sys, json, subprocess, glob
import numpy as np
from PIL import Image
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import glbload
from common import MODELS, TEXD, ROOT

MAX_TRIS = 15000; MAX_BYTES = int(1.5 * 1024 * 1024); MAX_TOTAL = 25 * 1024 * 1024; MAX_TEX = 1024
# name: (min extents (x,y,z), max extents) loose contract checks (metres)
CONTRACT = {
    'arch_galpon_a': ((38, 15, 20), (46, 32, 28)), 'arch_galpon_b': ((38, 15, 20), (54, 32, 28)),
    'arch_galpon_c': ((28, 15, 20), (40, 32, 28)), 'arch_galpon_d': ((38, 15, 20), (46, 32, 28)),
    'arch_torre_vidrio_a': ((24, 80, 24), (32, 150, 32)), 'arch_torre_vidrio_b': ((24, 80, 24), (32, 150, 32)),
    'arch_torre_vidrio_c': ((24, 80, 24), (32, 150, 32)), 'arch_torre_icono': ((20, 190, 20), (30, 230, 30)),
    'arch_puente_mujer_mastil': ((10, 35, 5), (130, 50, 20)), 'arch_puente_mujer_tablero': ((95, 1, 9), (110, 12, 12)),
    'arch_nave_fragata': ((75, 30, 10), (90, 60, 25)), 'arch_nave_corbeta': ((55, 10, 7), (70, 30, 12)),
    'arch_grua_portuaria': ((12, 15, 10), (40, 35, 40)), 'arch_pasarela': ((28, 3, 3), (36, 10, 6)),
}


def check(path, errs, warns):
    name = os.path.basename(path)[:-4]
    j, bn = glbload.load(path)
    # container + schema level
    assert j['asset']['version'] == '2.0'
    assert j['buffers'][0]['byteLength'] <= len(bn) and len(bn) % 4 == 0, 'buffer length'
    for k, bv in enumerate(j['bufferViews']):
        if bv['byteOffset'] % 4: errs.append('bufferView %d not 4-aligned' % k)
        if bv['byteOffset'] + bv['byteLength'] > len(bn): errs.append('bufferView %d outside buffer' % k)
    used = set(j.get('extensionsUsed', []))
    for mt in j['materials']:
        for e in mt.get('extensions', {}):
            if e not in used: errs.append('extension %s not in extensionsUsed' % e)
    # textures exist, <= 1024
    texinfo = {}
    for im in j.get('images', []):
        f = os.path.normpath(os.path.join(os.path.dirname(path), im['uri']))
        if not os.path.isfile(f): errs.append('missing texture ' + im['uri']); continue
        w, h = Image.open(f).size; texinfo[im['uri']] = (w, h)
        if max(w, h) > MAX_TEX: errs.append('texture %s is %dx%d' % (im['uri'], w, h))
    tri_total = 0; allP = []; vol = 0.0; edges = {}
    nbad_n = nbad_t = nbad_w = ndeg = 0
    for p in j['meshes'][0]['primitives']:
        at = p['attributes']
        for key in ('POSITION', 'NORMAL', 'TANGENT', 'TEXCOORD_0'):
            if key not in at: errs.append('missing ' + key)
        P = glbload.accessor(j, bn, at['POSITION']).astype(np.float64)
        N = glbload.accessor(j, bn, at['NORMAL']).astype(np.float64)
        T = glbload.accessor(j, bn, at['TANGENT']).astype(np.float64)
        UV = glbload.accessor(j, bn, at['TEXCOORD_0']).astype(np.float64)
        I = glbload.accessor(j, bn, p['indices']).reshape(-1)
        a = j['accessors'][at['POSITION']]
        if not (np.allclose(P.min(0), a['min'], atol=1e-4) and np.allclose(P.max(0), a['max'], atol=1e-4)): errs.append('POSITION min/max mismatch')
        if not np.isfinite(P).all() or not np.isfinite(UV).all() or not np.isfinite(N).all(): errs.append('non-finite data')
        if len(I) % 3: errs.append('index count not multiple of 3')
        if I.max() >= len(P): errs.append('index out of range')
        if not (len(P) == len(N) == len(T) == len(UV)): errs.append('attribute counts differ')
        if np.abs(np.linalg.norm(N, axis=1) - 1).max() > 1e-3: errs.append('normals not unit length')
        if np.abs(np.linalg.norm(T[:, :3], axis=1) - 1).max() > 1e-3 or not np.all(np.abs(np.abs(T[:, 3]) - 1) < 1e-6): errs.append('tangents invalid')
        if np.abs((T[:, :3] * N).sum(1)).max() > 0.05: warns.append('tangent not perpendicular to normal (max dot %.3f)' % np.abs((T[:, :3] * N).sum(1)).max())
        Ti = I.reshape(-1, 3).astype(np.int64)
        tri_total += len(Ti); allP.append(P)
        A, B, C = P[Ti[:, 0]], P[Ti[:, 1]], P[Ti[:, 2]]
        g = np.cross(B - A, C - A); area = np.linalg.norm(g, axis=1)
        ndeg += int((area < 1e-10).sum())
        ok = area > 1e-10
        nm = N[Ti].sum(1)
        nbad_n += int(((g[ok] * nm[ok]).sum(1) < 0).sum())            # winding vs. vertex normals
        vol += float(((A * np.cross(B, C)).sum(1)).sum() / 6.0)
        # open edges (welded by position, rounded to 1 mm)
        key = np.round(P * 1000).astype(np.int64)
        kid = {}
        ids = np.array([kid.setdefault(tuple(k), len(kid)) for k in key])
        for t in Ti[ok]:
            v = ids[t]
            for u, w in ((v[0], v[1]), (v[1], v[2]), (v[2], v[0])):
                if u == w: continue
                e = (min(u, w), max(u, w)); edges[e] = edges.get(e, 0) + 1
        # tangent handedness consistency not checked further (computed by common.compute_tangents from UVs)
    allP = np.concatenate(allP)
    lo, hi = allP.min(0), allP.max(0)
    ext = hi - lo
    open_e = sum(1 for c in edges.values() if c == 1); tot_e = len(edges)
    if tri_total >= MAX_TRIS: errs.append('%d triangles >= %d' % (tri_total, MAX_TRIS))
    size = os.path.getsize(path)
    if size > MAX_BYTES: errs.append('file %d bytes > 1.5 MB' % size)
    if nbad_n: errs.append('%d triangles wound against their vertex normals' % nbad_n)
    if vol < 0: warns.append('negative signed volume %.0f (inverted?)' % vol)
    if name in CONTRACT:
        mn, mx = CONTRACT[name]
        if not all(mn[i] <= ext[i] <= mx[i] for i in range(3)): errs.append('extents %s outside contract %s..%s' % (np.round(ext, 1), mn, mx))
    if 'tablero' in name or 'mastil' in name:
        pass
    return dict(name=name, tris=tri_total, size=size, lo=lo, hi=hi, mats=[m['name'] for m in j['materials']], vol=vol, open=open_e, edges=tot_e, deg=ndeg, tex=len(texinfo))


def run_importer(files):
    scratch = os.environ.get('SCRATCH', '/tmp/claude-0/s/852181465326/scratchpad/arch')
    os.makedirs(scratch, exist_ok=True)
    src = os.path.join(scratch, 'imp.cpp'); exe = os.path.join(scratch, 'imp')
    open(src, 'w').write(r'''#include "engine/assets/GltfImporter.h"
#include <cstdio>
using namespace nx;
int main(int argc,char**argv){ int bad=0;
 for(int i=1;i<argc;i++){ ModelData m; std::string err; bool ok=importGltf(argv[i],m,&err);
  size_t tris=0; for(auto&me:m.meshes) for(auto&p:me.primitives) tris+=p.mesh.indices.size()/3;
  printf("%s %s tris=%zu materials=%zu images=%zu warnings=%zu %s\n",ok?"OK  ":"FAIL",argv[i],tris,m.materials.size(),m.images.size(),m.warnings.size(),err.c_str());
  for(auto&w:m.warnings) printf("   warn: %s\n",w.c_str());
  for(auto&im:m.images){ FILE*f=fopen(im.path.c_str(),"rb"); if(!f){printf("   MISSING image %s\n",im.path.c_str()); ok=false;} else fclose(f); }
  if(!ok) bad++; }
 return bad; }''')
    if not os.path.exists(exe):
        cmd = ['g++', '-std=c++17', '-O1', '-I' + ROOT, '-o', exe, src] + [os.path.join(ROOT, 'engine/assets', f) for f in ('Mesh.cpp', 'Image.cpp', 'Model.cpp', 'GltfImporter.cpp', 'ObjLoader.cpp')]
        print('building importer tool:', ' '.join(cmd[:4]), '...')
        subprocess.check_call(cmd)
    r = subprocess.run([exe] + files, capture_output=True, text=True)
    print(r.stdout, end='')
    return r.returncode == 0


def main():
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    files = args or sorted(glob.glob(os.path.join(MODELS, 'arch_*.glb')))
    exp = set(CONTRACT)
    have = {os.path.basename(f)[:-4] for f in files}
    failed = False
    if not args and exp - have:
        print('MISSING models:', sorted(exp - have)); failed = True
    total = 0
    print('%-28s %6s %8s  %-30s %-30s %s' % ('model', 'tris', 'KB', 'min xyz', 'max xyz', 'materials'))
    for f in files:
        errs, warns = [], []
        try:
            r = check(f, errs, warns)
        except Exception as e:
            print(os.path.basename(f), 'EXCEPTION', e); failed = True; continue
        total += r['size']
        print('%-28s %6d %8.1f  %-30s %-30s %d (%s)' % (r['name'], r['tris'], r['size'] / 1024, np.round(r['lo'], 1), np.round(r['hi'], 1), len(r['mats']), ','.join(r['mats'])))
        print('    textures=%d degenerate_tris=%d open_edges=%d/%d (%.1f%%) signed_volume=%.0f m3' % (r['tex'], r['deg'], r['open'], r['edges'], 100.0 * r['open'] / max(r['edges'], 1), r['vol']))
        for w in warns: print('    warn:', w)
        for e in errs: print('    ERROR:', e); failed = True
    print('total model size %.2f MB (limit %.0f MB)' % (total / 1048576, MAX_TOTAL / 1048576))
    if total > MAX_TOTAL: print('ERROR total size'); failed = True
    tsz = sum(os.path.getsize(os.path.join(TEXD, f)) for f in os.listdir(TEXD) if f.startswith('arch_'))
    print('textures arch_*: %.2f MB' % (tsz / 1048576))
    if '--importer' in sys.argv:
        if not run_importer(files): failed = True
    print('VALIDATION', 'FAILED' if failed else 'PASSED')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
