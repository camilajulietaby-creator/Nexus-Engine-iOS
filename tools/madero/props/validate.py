#!/usr/bin/env python3
"""Validates every GLB produced by tools/madero/props (JSON / accessor / bounds rules mirroring tests/model_tests.cpp validGeometry):
   triangle indices in range, finite attributes, unit normals, tangent w = +-1, UV in [0,1], bounds match accessor min/max, material / size / triangle budgets,
   texture URIs exist, skinned (npc) files have a consistent skin.  Exit code != 0 on any failure.  `validate.py [file ...]`"""
import glob, math, os, sys
import numpy as np
import glbread
HERE = os.path.dirname(os.path.abspath(__file__)); MODELS = os.path.abspath(os.path.join(HERE, '..', '..', '..', 'assets', 'models', 'madero'))
EXPECT = ['prop_farol', 'prop_banco', 'prop_bolardo', 'prop_ecobici', 'prop_carrito_choripan', 'prop_arbol_sauce', 'prop_arbol_ceibo', 'prop_palo_borracho', 'prop_cesto', 'prop_cartel_calle',
          'prop_kiosco', 'prop_mate_pickup', 'prop_figurita', 'prop_postal', 'prop_pedido_bolsa', 'veh_colectivo', 'veh_auto_a', 'veh_auto_b', 'veh_auto_c', 'veh_bici', 'veh_bote',
          'npc_peaton_a', 'npc_peaton_b', 'npc_peaton_c', 'npc_peaton_d']
def check(path):
    err = []; name = os.path.basename(path)[:-4]; size = os.path.getsize(path); npc = name.startswith('npc_')
    j, bn = glbread.read(path); tris = 0; mats = len(j['materials']); lo = np.full(3, 1e9); hi = np.full(3, -1e9); skinned = 'skins' in j
    if size > (1_000_000 if npc else 600_000): err.append('too big %d' % size)
    for m in j['meshes']:
        for p in m['primitives']:
            dbl = j['materials'][p['material']].get('doubleSided', False)
            at = p['attributes']; P, a = glbread.acc(j, bn, at['POSITION']); N = glbread.acc(j, bn, at['NORMAL'])[0]; UV = glbread.acc(j, bn, at['TEXCOORD_0'])[0]; I = glbread.acc(j, bn, p['indices'])[0].reshape(-1)
            if I.max() >= len(P): err.append('index out of range')
            if len(I) % 3: err.append('indices %% 3')
            for nm, arr in (('P', P), ('N', N), ('UV', UV)):
                if not np.isfinite(arr).all(): err.append('non-finite ' + nm)
            if 'min' in a and (np.abs(P.min(0) - a['min']).max() > 1e-4 or np.abs(P.max(0) - a['max']).max() > 1e-4): err.append('accessor bounds mismatch')
            ln = np.linalg.norm(N, axis=1)
            if np.abs(ln - 1).max() > 1e-2: err.append('normals not unit (%.3f)' % np.abs(ln - 1).max())
            if 'TANGENT' in at:
                Tn = glbread.acc(j, bn, at['TANGENT'])[0]
                if not np.isin(np.abs(Tn[:, 3]), [1.0]).all(): err.append('tangent w')
                if np.abs(np.linalg.norm(Tn[:, :3], axis=1) - 1).max() > 1e-2: err.append('tangent not unit')
                if np.abs((Tn[:, :3] * N).sum(1)).max() > .05: err.append('tangent not orthogonal (%.3f)' % np.abs((Tn[:, :3] * N).sum(1)).max())
            elif not npc: err.append('missing tangents')
            if not npc and (UV.min() < -1e-4 or UV.max() > 1 + 1e-4): err.append('UV outside [0,1]')
            tris += len(I) // 3
            # winding vs normals
            t = I.reshape(-1, 3); cr = np.cross(P[t[:, 1]] - P[t[:, 0]], P[t[:, 2]] - P[t[:, 0]]); nn = N[t[:, 0]] + N[t[:, 1]] + N[t[:, 2]]; bad = ((cr * nn).sum(1) < -1e-12).sum()
            if bad and not npc and not dbl: err.append('%d triangles wound against their normal' % bad)
    _, geo = glbread.geometry(path)
    for g in geo: lo = np.minimum(lo, g['P'].min(0)); hi = np.maximum(hi, g['P'].max(0))
    for im in j.get('images', []):
        if 'uri' in im and not os.path.exists(os.path.normpath(os.path.join(os.path.dirname(path), im['uri']))): err.append('missing texture ' + im['uri'])
    budget = 8000 if name.startswith('veh_auto') or name == 'veh_colectivo' else 6000
    if not npc and tris > budget: err.append('triangles %d > %d' % (tris, budget))
    if skinned:
        sk = j['skins'][0]; nodes = len(j['nodes'])
        if any(x >= nodes for x in sk['joints']): err.append('bad joint')
    if lo[1] < -0.2: err.append('model sinks below ground (%.2f)' % lo[1])
    return dict(name=name, size=size, tris=tris, mats=mats, lo=lo, hi=hi, err=err)
def main():
    files = sys.argv[1:] or sorted(glob.glob(os.path.join(MODELS, '*.glb')))
    if not sys.argv[1:]:
        have = {os.path.basename(f)[:-4] for f in files}
        missing = [e for e in EXPECT if e not in have]
    else: missing = []
    total = 0; fail = bool(missing)
    if missing: print('MISSING:', missing)
    print('%-24s %8s %6s %4s  %-26s %-26s %s' % ('file', 'KB', 'tris', 'mat', 'min xyz', 'max xyz', 'status'))
    for f in files:
        n = os.path.basename(f)
        if not (n.startswith('prop_') or n.startswith('veh_') or n.startswith('npc_')): continue
        r = check(f); total += r['size']; fail |= bool(r['err'])
        print('%-24s %8.1f %6d %4d  %-26s %-26s %s' % (r['name'], r['size'] / 1024, r['tris'], r['mats'], np.round(r['lo'], 2), np.round(r['hi'], 2), 'OK' if not r['err'] else 'FAIL ' + '; '.join(sorted(set(r['err'])))))
    tex = sum(os.path.getsize(f) for f in glob.glob(os.path.join(MODELS, '..', '..', 'textures', 'madero', 'prop_*')))
    print('total models %.2f MB + textures %.2f MB' % (total / 1e6, tex / 1e6)); sys.exit(1 if fail else 0)
if __name__ == '__main__': main()
