#!/usr/bin/env python3
"""NEXUS auto-rig v1: puts a Mixamo skeleton on an un-rigged humanoid mesh by copying the skeleton and skin weights from an already rigged reference.

  autorig.py REFERENCE_RIGGED.glb TARGET_STATIC.glb OUT.glb [--smooth N] [--knn K]

Steps: (1) align the target to the reference (same height, feet on the floor, centred in X/Z); (2) every target vertex takes the weights of its nearest reference
vertices (inverse-distance blend), which are then smoothed over the mesh (Laplacian) and cut to 4 influences; (3) the reference skeleton, scaled to the target, is
written with the mesh as a skinned glTF (bone names are kept, so clips from the shared animation library apply).
Limits (v1): humanoid in a pose close to the reference (T/A), one mesh, uniform scale only, no hair/cloth layers. Needs numpy + scipy.
"""
import sys, json, struct, argparse
import numpy as np
from scipy.spatial import cKDTree
import scipy.sparse as sp

CT = {5120: 'i1', 5121: 'u1', 5122: '<i2', 5123: '<u2', 5125: '<u4', 5126: '<f4'}
NC = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4, 'MAT4': 16}

def read_glb(path):
    d = open(path, 'rb').read(); off = 12; js = b = None
    while off < len(d):
        cl, ct = struct.unpack('<II', d[off:off + 8]); ch = d[off + 8:off + 8 + cl]; off += 8 + cl
        if ct == 0x4E4F534A: js = json.loads(ch)
        elif ct == 0x004E4942: b = ch
    return js, b

def accessor(j, b, i):
    a = j['accessors'][i]; bv = j['bufferViews'][a['bufferView']]; n = NC[a['type']]; dt = np.dtype(CT[a['componentType']])
    off = bv.get('byteOffset', 0) + a.get('byteOffset', 0); stride = bv.get('byteStride', 0)
    if stride and stride != dt.itemsize * n:
        raw = np.frombuffer(b, np.uint8, count=stride * (a['count'] - 1) + dt.itemsize * n, offset=off)
        arr = np.stack([np.frombuffer(raw[k * stride:k * stride + dt.itemsize * n].tobytes(), dt) for k in range(a['count'])])
    else:
        arr = np.frombuffer(b, dt, count=a['count'] * n, offset=off).reshape(a['count'], n)
    if a.get('normalized'):
        arr = arr.astype(np.float32) / np.iinfo(dt).max
    return arr

def node_local(n):
    t = np.array(n.get('translation', [0, 0, 0]), float); q = np.array(n.get('rotation', [0, 0, 0, 1]), float); s = np.array(n.get('scale', [1, 1, 1]), float)
    x, y, z, w = q / np.linalg.norm(q)
    R = np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)], [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)], [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])
    M = np.eye(4); M[:3, :3] = R * s; M[:3, 3] = t; return M

def node_world(j):
    N = j['nodes']; par = {}
    for i, n in enumerate(N):
        for c in n.get('children', []): par[c] = i
    W = {}
    def g(i):
        if i not in W: W[i] = (g(par[i]) if i in par else np.eye(4)) @ node_local(N[i])
        return W[i]
    for i in range(len(N)): g(i)
    return W, par

def load_mesh(j, b):
    pr = j['meshes'][0]['primitives'][0]; at = pr['attributes']
    P = accessor(j, b, at['POSITION']).astype(np.float64); idx = accessor(j, b, pr['indices']).astype(np.int64).reshape(-1, 3)
    out = {'P': P, 'idx': idx, 'N': accessor(j, b, at['NORMAL']).astype(np.float64) if 'NORMAL' in at else None}
    if 'TEXCOORD_0' in at: out['UV'] = accessor(j, b, at['TEXCOORD_0']).astype(np.float32)
    if 'JOINTS_0' in at: out['J'] = accessor(j, b, at['JOINTS_0']).astype(np.int64); out['W'] = accessor(j, b, at['WEIGHTS_0']).astype(np.float64)
    return out

def dense_weights(J, W, nb):
    D = np.zeros((len(J), nb))
    for k in range(4): np.add.at(D, (np.arange(len(J)), J[:, k]), W[:, k])
    return D

def adjacency(idx, nv):
    e = np.concatenate([idx[:, [0, 1]], idx[:, [1, 2]], idx[:, [2, 0]]]); A = sp.coo_matrix((np.ones(len(e)), (e[:, 0], e[:, 1])), shape=(nv, nv)).tocsr()
    A = ((A + A.T) > 0).astype(float); return A

def align(ref_P, tgt_P):
    """similarity (uniform scale k + offset) mapping target -> reference space: feet on the floor, same height, centred in X/Z."""
    rmin, rmax = ref_P.min(0), ref_P.max(0); tmin, tmax = tgt_P.min(0), tgt_P.max(0)
    k = (rmax[1] - rmin[1]) / (tmax[1] - tmin[1])
    off = np.array([(rmin[0] + rmax[0]) / 2 - k * (tmin[0] + tmax[0]) / 2, rmin[1] - k * tmin[1], (rmin[2] + rmax[2]) / 2 - k * (tmin[2] + tmax[2]) / 2])
    return k, off

def align_icp(ref_P, tgt_P, iters=30, keep=0.5):
    """refines `align` with a trimmed ICP (uniform scale + translation): only the best `keep` fraction of correspondences count, so limbs that are posed
    differently (T vs A pose) and a missing head do not drag the fit. Several starting scales are tried; the lowest trimmed error wins."""
    k0, off0 = align(ref_P, tgt_P); tree = cKDTree(ref_P); sub = tgt_P[::max(1, len(tgt_P) // 20000)]; best = None
    for f in (0.8, 0.86, 0.92, 1.0, 1.08, 1.16):
        k, off = k0 * f, off0.copy(); off[1] = ref_P[:, 1].min() - k * tgt_P[:, 1].min()
        for _ in range(iters):
            q = sub * k + off; d, nn = tree.query(q); sel = d <= np.quantile(d, keep); a = sub[sel]; b = ref_P[nn[sel]]
            ac, bc = a.mean(0), b.mean(0); k = float(((a - ac) * (b - bc)).sum() / ((a - ac) ** 2).sum()); off = bc - k * ac
        q = sub * k + off; d, _ = tree.query(q); err = np.quantile(d, keep) ** 2 + np.sqrt(np.mean(np.sort(d)[:int(len(d) * keep)] ** 2))
        if best is None or err < best[0]: best = (err, k, off)
    return best[1], best[2]

def transfer_weights(ref_P, ref_D, tgt_P, idx, k, off, knn=6, smooth=6, lam=0.5):
    q = tgt_P * k + off; tree = cKDTree(ref_P); dist, nn = tree.query(q, k=knn)
    h = np.maximum(dist[:, :1], 1e-4) * 1.5; w = np.exp(-(dist / h) ** 2); w /= w.sum(1, keepdims=True)
    D = np.einsum('vk,vkb->vb', w, ref_D[nn])
    A = adjacency(idx, len(tgt_P)); deg = np.asarray(A.sum(1)).ravel(); deg[deg == 0] = 1; Dg = sp.diags(1 / deg)
    for _ in range(smooth): D = (1 - lam) * D + lam * (Dg @ A @ D)
    return D

def top4(D):
    J = np.argsort(-D, axis=1)[:, :4]; W = np.take_along_axis(D, J, 1); W /= np.maximum(W.sum(1, keepdims=True), 1e-9); return J.astype(np.uint16), W.astype(np.float32)

def write_glb(path, tgt, jointsJ, jointsW, rj, k, off):
    """new glTF: target mesh + reference skeleton (translations scaled by 1/k, root placed at the aligned position)."""
    skin = rj['skins'][0]; jn = skin['joints']; Wref, par = node_world(rj); N = rj['nodes']
    inv = 1.0 / k; idxmap = {n: i for i, n in enumerate(jn)}
    nodes = []; ibm = []
    for n in jn: nodes.append({'name': N[n].get('name', str(n))})
    gw = {}
    for si, n in enumerate(jn):
        L = node_local(N[n]); p = par.get(n)
        if p in idxmap:
            L = L.copy(); L[:3, 3] *= inv; nodes[idxmap[p]].setdefault('children', []).append(si)
        else:                                                           # root joint: world position mapped target-side, rotation kept
            Wm = Wref[n].copy(); Wm[:3, 3] = (Wm[:3, 3] - off) * inv; L = Wm
        nodes[si]['_L'] = L
    for si, n in enumerate(jn):
        L = nodes[si].pop('_L'); R = L[:3, :3]; sc = np.linalg.norm(R, axis=0); R = R / sc
        q = _mat2quat(R); nodes[si]['translation'] = L[:3, 3].tolist(); nodes[si]['rotation'] = q.tolist()
        if not np.allclose(sc, 1, atol=1e-4): nodes[si]['scale'] = sc.tolist()
    # world matrices of the new skeleton -> inverse bind
    Wn = {}
    npar = {c: i for i, n in enumerate(nodes) for c in n.get('children', [])}
    def g(i):
        if i not in Wn: Wn[i] = (g(npar[i]) if i in npar else np.eye(4)) @ node_local(nodes[i])
        return Wn[i]
    ibm = np.stack([np.linalg.inv(g(i)).T for i in range(len(nodes))]).astype('<f4')     # glTF stores column-major
    roots = [i for i in range(len(nodes)) if i not in npar]
    mesh_node = len(nodes); nodes.append({'name': 'Body', 'mesh': 0, 'skin': 0})
    out = bytearray(); bvs = []; accs = []
    def add(arr, typ, ct, target=None, mm=None):
        while len(out) % 4: out.append(0)
        bv = {'buffer': 0, 'byteOffset': len(out), 'byteLength': arr.nbytes}
        if target: bv['target'] = target
        bvs.append(bv); out.extend(arr.tobytes()); a = {'bufferView': len(bvs) - 1, 'componentType': ct, 'count': int(len(arr)), 'type': typ}
        if mm: a['min'], a['max'] = mm
        accs.append(a); return len(accs) - 1
    P = tgt['P'].astype('<f4'); pa = add(P, 'VEC3', 5126, 34962, (P.min(0).tolist(), P.max(0).tolist()))
    attrs = {'POSITION': pa}
    if tgt.get('N') is not None: typ = 'VEC3'; attrs['NORMAL'] = add(tgt['N'].astype('<f4'), 'VEC3', 5126, 34962)
    if 'UV' in tgt: attrs['TEXCOORD_0'] = add(tgt['UV'], 'VEC2', 5126, 34962)
    attrs['JOINTS_0'] = add(jointsJ.astype('<u2'), 'VEC4', 5123, 34962); attrs['WEIGHTS_0'] = add(jointsW.astype('<f4'), 'VEC4', 5126, 34962)
    ia = add(tgt['idx'].astype('<u4').ravel().reshape(-1, 1), 'SCALAR', 5125, 34963); accs[ia]['count'] = int(tgt['idx'].size)
    ba = add(ibm.reshape(-1, 16), 'MAT4', 5126)
    skin_o = {'joints': list(range(len(jn))), 'inverseBindMatrices': ba, 'skeleton': roots[0], 'name': 'Armature'}
    doc = {'asset': {'version': '2.0', 'generator': 'NEXUS ENGINE autorig v1'}, 'scene': 0, 'scenes': [{'nodes': roots + [mesh_node]}], 'nodes': nodes,
           'meshes': [{'name': 'Body', 'primitives': [{'attributes': attrs, 'indices': ia, 'material': 0}]}], 'materials': [{'name': 'Material_0', 'doubleSided': False}],
           'skins': [skin_o], 'accessors': accs, 'bufferViews': bvs, 'buffers': [{'byteLength': len(out)}]}
    js = json.dumps(doc, separators=(',', ':')).encode(); js += b' ' * ((4 - len(js) % 4) % 4); bn = bytes(out) + b'\0' * ((4 - len(out) % 4) % 4)
    open(path, 'wb').write(struct.pack('<4sII', b'glTF', 2, 12 + 8 + len(js) + 8 + len(bn)) + struct.pack('<I4s', len(js), b'JSON') + js + struct.pack('<I4s', len(bn), b'BIN\0') + bn)

def _mat2quat(R):
    t = np.trace(R)
    if t > 0: s = np.sqrt(t + 1) * 2; q = [(R[2, 1] - R[1, 2]) / s, (R[0, 2] - R[2, 0]) / s, (R[1, 0] - R[0, 1]) / s, .25 * s]
    else:
        i = int(np.argmax(np.diag(R)))
        if i == 0: s = np.sqrt(1 + R[0, 0] - R[1, 1] - R[2, 2]) * 2; q = [.25 * s, (R[0, 1] + R[1, 0]) / s, (R[0, 2] + R[2, 0]) / s, (R[2, 1] - R[1, 2]) / s]
        elif i == 1: s = np.sqrt(1 + R[1, 1] - R[0, 0] - R[2, 2]) * 2; q = [(R[0, 1] + R[1, 0]) / s, .25 * s, (R[1, 2] + R[2, 1]) / s, (R[0, 2] - R[2, 0]) / s]
        else: s = np.sqrt(1 + R[2, 2] - R[0, 0] - R[1, 1]) * 2; q = [(R[0, 2] + R[2, 0]) / s, (R[1, 2] + R[2, 1]) / s, .25 * s, (R[1, 0] - R[0, 1]) / s]
    q = np.array(q); return q / np.linalg.norm(q)

def autorig(ref_path, tgt_path, out_path, knn=6, smooth=6):
    rj, rb = read_glb(ref_path); tj, tb = read_glb(tgt_path); ref = load_mesh(rj, rb); tgt = load_mesh(tj, tb)
    nb = len(rj['skins'][0]['joints']); rD = dense_weights(ref['J'], ref['W'], nb)
    k, off = align_icp(ref['P'], tgt['P']); D = transfer_weights(ref['P'], rD, tgt['P'], tgt['idx'], k, off, knn, smooth); J, W = top4(D)
    write_glb(out_path, tgt, J, W, rj, k, off); return D, k, off

if __name__ == '__main__':
    ap = argparse.ArgumentParser(); ap.add_argument('reference'); ap.add_argument('target'); ap.add_argument('out'); ap.add_argument('--knn', type=int, default=6); ap.add_argument('--smooth', type=int, default=6)
    a = ap.parse_args(); D, k, off = autorig(a.reference, a.target, a.out, a.knn, a.smooth); print('scale %.4f  offset %s  -> %s' % (k, np.round(off, 3), a.out))
