#!/usr/bin/env python3
"""NEXUS auto-rig v2: puts a Mixamo skeleton on an un-rigged humanoid mesh by copying the skeleton and skin weights from an already rigged reference.

  autorig.py REFERENCE_RIGGED.glb TARGET_STATIC.glb OUT.glb [--smooth N] [--knn K]

Steps: (1) align the target to the reference (trimmed ICP: scale + position); (1b) articulated ICP rotates the reference limbs (arms/legs, with angle limits) onto the target so T-pose and A-pose bodies match; (2) every target vertex takes the weights of its nearest reference
vertices (inverse-distance blend), which are then smoothed over the mesh (Laplacian) and cut to 4 influences; (3) the reference skeleton, scaled to the target, is
written with the mesh as a skinned glTF (bone names are kept, so clips from the shared animation library apply).
Vertices with no reference surface nearby get their weights by diffusion over the mesh (hands the fit could not reach). The skeleton is written in the TARGET's pose; the engine retargets clips by rest-rotation delta.
Limits (v2): humanoid, one mesh, hands/fingers and toes are the weak spot (see tools/autorig_eval.py), uniform scale only, no hair/cloth layers. Needs numpy + scipy.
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
    if js is not None: read_glb.cache[id(js)] = b
    return js, b
read_glb.cache = {}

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

def _rot_about(p, R):
    M = np.eye(4); M[:3, :3] = R; M[:3, 3] = p - R @ p; return M

def _kabsch(a, b):
    H = a.T @ b; U, _, Vt = np.linalg.svd(H); d = np.sign(np.linalg.det(Vt.T @ U.T)); return Vt.T @ np.diag([1, 1, d]) @ U.T

def _axis_angle(ax, ang):
    ax = np.asarray(ax, float); ax /= np.linalg.norm(ax); K = np.array([[0, -ax[2], ax[1]], [ax[2], 0, -ax[0]], [-ax[1], ax[0], 0]]); return np.eye(3) + np.sin(ang) * K + (1 - np.cos(ang)) * K @ K

CHAINS = [['LeftArm', 'LeftForeArm', 'LeftHand'], ['RightArm', 'RightForeArm', 'RightHand'], ['LeftUpLeg', 'LeftLeg', 'LeftFoot', 'LeftToeBase'], ['RightUpLeg', 'RightLeg', 'RightFoot', 'RightToeBase']]

LIMITS = {'Arm': 110, 'ForeArm': 60, 'Hand': 20, 'UpLeg': 40, 'Leg': 35, 'Foot': 40, 'ToeBase': 40}   # max rotation (degrees) the fit may apply to each bone

def _angle(R):
    return float(np.degrees(np.arccos(np.clip((np.trace(R) - 1) / 2, -1, 1))))

def _clamp(R, lim):
    a = _angle(R)
    if a <= lim or a < 1e-6: return R
    w, v = np.linalg.eig(R); ax = np.real(v[:, np.argmin(np.abs(w - 1))]); ax /= np.linalg.norm(ax)
    if np.dot(np.cross(ax, [1, 0, 0]), R @ np.array([1, 0, 0]) - np.array([1, 0, 0])) < -1e-9 and False: ax = -ax
    for sgn in (1, -1):                                                # pick the sign whose rotation matches R
        Rc = _axis_angle(sgn * ax, np.radians(lim))
        if _angle(Rc.T @ R) < a - lim + 1e-3: return Rc
    return _axis_angle(ax, np.radians(lim))

def pose_reference(ref, rj, rD_J, rD_W, tgt_Pq, passes=3):
    """Articulated ICP: rotates the limbs of the reference (about their joints) until the reference surface lies on the target surface, so the weights can be
    copied between bodies in different poses (T vs A). Returns the per-bone world deltas D (nb,4,4) and the posed reference vertices."""
    jn = rj['skins'][0]['joints']; names = [rj['nodes'][n]['name'].replace('mixamorig:', '') for n in jn]; nb = len(jn)
    ibm = np.stack([m.T for m in accessor(rj, read_glb.cache[id(rj)], rj['skins'][0]['inverseBindMatrices']).reshape(-1, 4, 4)])
    bindW = np.stack([np.linalg.inv(m) for m in ibm]); piv = bindW[:, :3, 3]
    idxmap = {n: i for i, n in enumerate(jn)}; _, par = node_world(rj); parent = [idxmap.get(par.get(n), -1) for n in jn]
    kids = [[] for _ in range(nb)]
    for i, p in enumerate(parent):
        if p >= 0: kids[p].append(i)
    def subtree(b):
        out = [b]
        for c in kids[b]: out += subtree(c)
        return out
    D = np.stack([np.eye(4)] * nb); tree = cKDTree(tgt_Pq)
    def posed():
        out = np.zeros_like(ref['P']); vh = np.c_[ref['P'], np.ones(len(ref['P']))]
        for k in range(4): out += rD_W[:, k:k + 1] * np.einsum('vij,vj->vi', D[rD_J[:, k]], vh)[:, :3]
        return out
    Mx = np.diag([-1.0, 1, 1])
    def fit_bone(nm):
        """best limited rotation about the bone's joint (not applied yet): (rotation, trimmed error after, S) or None."""
        if nm not in names: return None
        b = names.index(nm); S = subtree(b); inS = np.zeros(nb, bool); inS[S] = True; wS = np.zeros(len(ref['P']))
        for k in range(4): wS += rD_W[:, k] * inS[rD_J[:, k]]
        sel = wS > 0.5
        if sel.sum() < 8: return None
        P0 = posed()[sel]; pv = (D[b] @ np.r_[piv[b], 1])[:3]
        def trimmed(R):
            q = (P0 - pv) @ R.T + pv; d, _ = tree.query(q); return np.sqrt(np.mean(np.sort(d)[:int(len(d) * .7)] ** 2))
        lim = next((v for kk, v in LIMITS.items() if nm.endswith(kk) and (kk != 'Arm' or not nm.endswith('ForeArm'))), 60)
        starts = [np.eye(3)] + [_axis_angle(ax, np.radians(a)) for ax in ([0, 0, 1], [1, 0, 0], [0, 1, 0]) for a in range(-80, 81, 20) if a]
        starts = [R_ for R_ in starts if _angle(R_) <= lim]; Rt = min(starts, key=trimmed)
        for _i in range(15):
            q = (P0 - pv) @ Rt.T + pv; d, nn = tree.query(q); keep = d <= np.quantile(d, .7)
            Rt = _clamp(_kabsch(q[keep] - pv, tgt_Pq[nn[keep]] - pv) @ Rt, lim)
        e0, e1 = trimmed(np.eye(3)), trimmed(Rt)
        return (Rt, e1, S, pv) if e1 < e0 else (np.eye(3), e0, S, pv)
    def apply(res, R):
        _, _, S, pv = res; M = _rot_about(pv, R)
        for s_ in S: D[s_] = M @ D[s_]
    for _ in range(passes):
        for ci in range(0, len(CHAINS), 2):                            # (left, right) chains fitted bone by bone, in step
            for L, R_ in zip(CHAINS[ci], CHAINS[ci + 1]):
                fl, fr = fit_bone(L), fit_bone(R_)
                if fl is None or fr is None:
                    for f_ in (fl, fr):
                        if f_ is not None: apply(f_, f_[0])
                    continue
                Rl, Rr = fl[0], fr[0]                                  # a body is (nearly) symmetric: when one side fits clearly worse, copy the mirrored rotation of the better side
                if fr[1] > 1.3 * fl[1] + 1e-4: Rr = Mx @ Rl @ Mx
                elif fl[1] > 1.3 * fr[1] + 1e-4: Rl = Mx @ Rr @ Mx
                apply(fl, Rl); apply(fr, Rr)
    return D, posed()

def transfer_weights(ref_P, ref_D, tgt_P, idx, k, off, knn=6, smooth=6, lam=0.5, tau=0.03, fill_iters=300):
    """weights of the nearest reference vertices (inverse-distance blend). Target vertices with no reference surface within `tau` x body height are 'unmatched'
    (typically a limb the pose fit could not reach): they get their weights by diffusion from the matched neighbours over the mesh instead of from a wrong body part."""
    q = tgt_P * k + off; tree = cKDTree(ref_P); dist, nn = tree.query(q, k=knn)
    h = np.maximum(dist[:, :1], 1e-4) * 1.5; w = np.exp(-(dist / h) ** 2); w /= w.sum(1, keepdims=True)
    D = np.einsum('vk,vkb->vb', w, ref_D[nn]); H = ref_P[:, 1].max() - ref_P[:, 1].min(); ok = dist[:, 0] <= tau * H
    # work on WELDED vertices: UV seams duplicate vertices, so a limb that is its own UV island is not connected to the body by index -> diffusion never reached it (zero weights)
    _, wid = np.unique(np.round(tgt_P, 5), axis=0, return_inverse=True); wid = wid.ravel(); nw = int(wid.max()) + 1; idxw = wid[idx]
    cnt = np.bincount(wid[ok], minlength=nw).astype(float); okw = cnt > 0; Dw = np.zeros((nw, D.shape[1])); np.add.at(Dw, wid[ok], D[ok]); Dw[okw] /= cnt[okw, None]
    A = adjacency(idxw, nw); deg = np.asarray(A.sum(1)).ravel(); deg[deg == 0] = 1; Dg = sp.diags(1 / deg); T = Dg @ A
    if not okw.all():
        fixed = Dw[okw].copy()
        for _ in range(fill_iters):
            Dw = T @ Dw; Dw[okw] = fixed
    for _ in range(smooth): Dw = (1 - lam) * Dw + lam * (T @ Dw)
    D = Dw[wid]
    return D

def top4(D):
    J = np.argsort(-D, axis=1)[:, :4]; W = np.take_along_axis(D, J, 1); W /= np.maximum(W.sum(1, keepdims=True), 1e-9); return J.astype(np.uint16), W.astype(np.float32)

def write_glb(path, tgt, jointsJ, jointsW, rj, k, off, jointWorld):
    """new glTF: target mesh + reference skeleton (translations scaled by 1/k, root placed at the aligned position)."""
    skin = rj['skins'][0]; jn = skin['joints']; N = rj['nodes']; _, par = node_world(rj); idxmap = {n: i for i, n in enumerate(jn)}; inv = 1.0 / k
    nodes = [{'name': N[n].get('name', str(n))} for n in jn]; Wt = []
    for i in range(len(jn)):                                            # posed reference joint -> target space (rotation kept, position (p-off)/k)
        M = jointWorld[i].copy(); R = M[:3, :3]; R = R / np.linalg.norm(R, axis=0); M[:3, :3] = R; M[:3, 3] = (M[:3, 3] - off) * inv; Wt.append(M)
    for si, n in enumerate(jn):
        p = idxmap.get(par.get(n)); L = np.linalg.inv(Wt[p]) @ Wt[si] if p is not None else Wt[si]
        if p is not None: nodes[p].setdefault('children', []).append(si)
        nodes[si]['translation'] = L[:3, 3].tolist(); nodes[si]['rotation'] = _mat2quat(L[:3, :3]).tolist()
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

def fit(ref_path, tgt_path, knn=6, smooth=6, pose=True):
    """the whole weight/skeleton fit; returns everything the writer and the evaluator need."""
    rj, rb = read_glb(ref_path); tj, tb = read_glb(tgt_path); ref = load_mesh(rj, rb); tgt = load_mesh(tj, tb)
    nb = len(rj['skins'][0]['joints']); k, off = align_icp(ref['P'], tgt['P']); q = tgt['P'] * k + off
    ibm = np.stack([m.T for m in accessor(rj, rb, rj['skins'][0]['inverseBindMatrices']).reshape(-1, 4, 4)]); bindW = np.stack([np.linalg.inv(m) for m in ibm])
    if pose: D, Pp = pose_reference(ref, rj, ref['J'], ref['W'], q)
    else: D, Pp = np.stack([np.eye(4)] * nb), ref['P']
    rD = dense_weights(ref['J'], ref['W'], nb); Dw = transfer_weights(Pp, rD, tgt['P'], tgt['idx'], k, off, knn, smooth)
    jw = np.einsum('bij,bjk->bik', D, bindW); Dw = fix_sides(Dw, tgt['P'], [rj['nodes'][n]['name'] for n in rj['skins'][0]['joints']], jw, k, off)
    return dict(rj=rj, tgt=tgt, k=k, off=off, D=Dw, jointWorld=jw)

def fix_sides(D, P, names, jw, k, off, margin=0.03):
    """a vertex clearly on the left of the body may not be driven by a RIGHT bone (and vice versa): weights leaked across the crotch / between the legs make one leg drag the other
       when the legs spread. Side = sign of x relative to the midline of the two upper-leg joints (in the target's space)."""
    li = names.index('mixamorig:LeftUpLeg'); ri = names.index('mixamorig:RightUpLeg'); lx = (jw[li][0, 3] - off[0]) / k; rx = (jw[ri][0, 3] - off[0]) / k; mid = (lx + rx) / 2; sg = 1.0 if lx > rx else -1.0
    sx = (P[:, 0] - mid) * sg; L = np.array(['Left' in n for n in names]); R = np.array(['Right' in n for n in names]); D = D.copy()
    D[np.ix_(sx > margin, R)] = 0; D[np.ix_(sx < -margin, L)] = 0; sm = D.sum(1, keepdims=True); return D / np.maximum(sm, 1e-9)

def autorig(ref_path, tgt_path, out_path, knn=6, smooth=6, pose=True):
    f = fit(ref_path, tgt_path, knn, smooth, pose); J, W = top4(f['D'])
    write_glb(out_path, f['tgt'], J, W, f['rj'], f['k'], f['off'], f['jointWorld']); return f['D'], f['k'], f['off']

if __name__ == '__main__':
    ap = argparse.ArgumentParser(); ap.add_argument('reference'); ap.add_argument('target'); ap.add_argument('out'); ap.add_argument('--knn', type=int, default=6); ap.add_argument('--smooth', type=int, default=6); ap.add_argument('--no-pose', action='store_true', help='skip the articulated pose fit')
    a = ap.parse_args(); D, k, off = autorig(a.reference, a.target, a.out, a.knn, a.smooth, not a.no_pose); print('scale %.4f  offset %s  -> %s' % (k, np.round(off, 3), a.out))
