#!/usr/bin/env python3
"""Shared geometry / GLB / atlas library for the Puerto Madero props, vehicles and trees (numpy + Pillow only).

Conventions (same as the rest of the engine): right-handed, +Y up, metres, CCW front faces.  The model's FRONT is +Z (the engine's
existing characters face +Z, see editor/PlayerRig.cpp: "the model faces +Z (glTF)"); the right-hand side of a vehicle is therefore -X.
Origin = centre of the footprint on the ground.

Vertex data written: POSITION, NORMAL, TANGENT (vec4, glTF handedness), TEXCOORD_0.  Colours come from shared atlases
(assets/textures/madero/prop_atlas*.png), referenced from every GLB by relative URI so the engine shares one GPU texture.
"""
import json, math, os, struct
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, '..', '..', '..'))
MODELS = os.path.join(REPO, 'assets', 'models', 'madero')
TEXDIR = os.path.join(REPO, 'assets', 'textures', 'madero')
TEX_URI = '../../textures/madero/'

# ------------------------------------------------------------------------------------------------ transforms
def T(x=0., y=0., z=0.):
    m = np.eye(4); m[:3, 3] = (x, y, z); return m
def S(x=1., y=None, z=None):
    y = x if y is None else y; z = x if z is None else z; return np.diag([x, y, z, 1.0])
def RX(a):
    c, s = math.cos(math.radians(a)), math.sin(math.radians(a)); m = np.eye(4); m[1, 1] = c; m[1, 2] = -s; m[2, 1] = s; m[2, 2] = c; return m
def RY(a):
    c, s = math.cos(math.radians(a)), math.sin(math.radians(a)); m = np.eye(4); m[0, 0] = c; m[0, 2] = s; m[2, 0] = -s; m[2, 2] = c; return m
def RZ(a):
    c, s = math.cos(math.radians(a)), math.sin(math.radians(a)); m = np.eye(4); m[0, 0] = c; m[0, 1] = -s; m[1, 0] = s; m[1, 1] = c; return m
def align(d):
    """rotation taking +Y onto direction d"""
    d = np.asarray(d, float); d = d / np.linalg.norm(d); y = np.array([0, 1., 0])
    v = np.cross(y, d); c = float(np.dot(y, d)); m = np.eye(4)
    if np.linalg.norm(v) < 1e-9:
        if c < 0: m[1, 1] = -1; m[2, 2] = -1
        return m
    k = np.array([[0, -v[2], v[1]], [v[2], 0, -v[0]], [-v[1], v[0], 0]]); m[:3, :3] = np.eye(3) + k + k @ k * (1 / (1 + c)); return m

# ------------------------------------------------------------------------------------------------ primitives -> (P, N, UV, I)
def _fan_ok(P, I):
    return P, I
def box(sx, sy, sz, c=(0, 0, 0)):
    h = np.array([sx, sy, sz]) / 2; c = np.asarray(c, float)
    faces = [((0, 0, 1), (1, 0, 0), (0, 1, 0)), ((0, 0, -1), (-1, 0, 0), (0, 1, 0)), ((1, 0, 0), (0, 0, -1), (0, 1, 0)),
             ((-1, 0, 0), (0, 0, 1), (0, 1, 0)), ((0, 1, 0), (1, 0, 0), (0, 0, -1)), ((0, -1, 0), (1, 0, 0), (0, 0, 1))]
    P, N, UV, I = [], [], [], []
    for n, a, b in faces:
        n, a, b = map(np.array, (n, a, b)); ha, hb, hn = abs(a) @ h, abs(b) @ h, abs(n) @ h; b0 = len(P)
        for (sa, sb, uv) in ((-1, -1, (0, 1)), (1, -1, (1, 1)), (1, 1, (1, 0)), (-1, 1, (0, 0))):
            P.append(c + n * hn + a * ha * sa + b * hb * sb); N.append(n); UV.append(uv)
        I += [b0, b0 + 1, b0 + 2, b0, b0 + 2, b0 + 3]
    return np.array(P), np.array(N, float), np.array(UV, float), np.array(I)

def lathe(profile, seg=12, smooth=True, sharp=50.0):
    """revolve (r, y) profile around Y. Traversing bottom->top gives outward normals."""
    pr = np.asarray(profile, float); segs = []
    for k in range(len(pr) - 1):
        d = pr[k + 1] - pr[k]; L = float(np.hypot(*d))
        if L < 1e-9: continue
        segs.append((k, L, np.array([d[1], -d[0]]) / L))
    tot = sum(s[1] for s in segs) or 1.0; P, N, UV, I = [], [], [], []; acc = 0.0
    th = np.linspace(0, 2 * math.pi, seg + 1)
    def ring(r, y, nr, ny, v):
        base = len(P)
        for i, t in enumerate(th):
            P.append((r * math.cos(t), y, r * math.sin(t))); n = np.array([nr * math.cos(t), ny, nr * math.sin(t)]); N.append(n / (np.linalg.norm(n) + 1e-12)); UV.append((i / seg, v))
        return base
    for si, (k, L, n) in enumerate(segs):
        def nrm(other):
            if smooth and other is not None and np.degrees(np.arccos(np.clip(n @ other, -1, 1))) < sharp:
                m = n + other; return m / (np.linalg.norm(m) + 1e-12)
            return n
        n0 = nrm(segs[si - 1][2] if si > 0 and segs[si - 1][0] == k - 1 else None); n1 = nrm(segs[si + 1][2] if si + 1 < len(segs) and segs[si + 1][0] == k + 1 else None)
        a = ring(pr[k][0], pr[k][1], n0[0], n0[1], acc / tot); acc += L; b = ring(pr[k + 1][0], pr[k + 1][1], n1[0], n1[1], acc / tot)
        for i in range(seg):
            I += [a + i, b + i, b + i + 1, a + i, b + i + 1, a + i + 1]
    return np.array(P), np.array(N), np.array(UV), np.array(I)

def cyl(r0, r1, h, seg=12, caps=True, smooth=True):
    pf = []
    if caps: pf.append((0, 0))
    pf += [(r0, 0), (r1, h)]
    if caps: pf.append((0, h))
    return lathe(pf, seg, smooth)
def cone(r, h, seg=8): return lathe([(0, 0), (r, 0), (0, h)], seg, False)
def sphere(r, seg=10, rings=6):
    pf = [(r * math.sin(math.pi * k / rings), -r * math.cos(math.pi * k / rings)) for k in range(rings + 1)]; return lathe(pf, seg, True, 80)
def torus(R, r, seg=14, seg2=6):
    pf = [(R + r * math.cos(2 * math.pi * k / seg2), r * math.sin(2 * math.pi * k / seg2)) for k in range(seg2 + 1)]; return lathe(pf, seg, True, 80)

def tube(points, radii, seg=6, caps=True):
    pts = np.asarray(points, float); n = len(pts); rad = np.full(n, radii, float) if np.isscalar(radii) else np.asarray(radii, float)
    tg = np.zeros_like(pts); tg[1:-1] = pts[2:] - pts[:-2]; tg[0] = pts[1] - pts[0]; tg[-1] = pts[-1] - pts[-2]; tg /= np.linalg.norm(tg, axis=1, keepdims=True)
    ref = np.array([0, 1., 0]) if abs(tg[0] @ np.array([0, 1., 0])) < .9 else np.array([1., 0, 0]); nv = np.cross(tg[0], ref); nv /= np.linalg.norm(nv); frames = []
    for i in range(n):
        if i: nv = nv - tg[i] * (nv @ tg[i]); nv /= np.linalg.norm(nv)
        frames.append((nv.copy(), np.cross(tg[i], nv)))
    P, N, UV, I = [], [], [], []; cum = 0.0
    for i in range(n):
        if i: cum += np.linalg.norm(pts[i] - pts[i - 1])
        a, b = frames[i]
        for j in range(seg + 1):
            t = 2 * math.pi * j / seg; d = math.cos(t) * a + math.sin(t) * b; P.append(pts[i] + d * rad[i]); N.append(d); UV.append((j / seg, cum))
    for i in range(n - 1):
        for j in range(seg):
            a0 = i * (seg + 1) + j; b0 = (i + 1) * (seg + 1) + j; I += [a0, b0, b0 + 1, a0, b0 + 1, a0 + 1]
    P, N, UV, I = map(list, (P, N, UV, I))
    if caps:
        for end, sgn in ((0, -1), (n - 1, 1)):
            a, b = frames[end]; c = len(P); P.append(pts[end]); N.append(tg[end] * sgn); UV.append((.5, .5))
            for j in range(seg + 1):
                t = 2 * math.pi * j / seg; P.append(pts[end] + (math.cos(t) * a + math.sin(t) * b) * rad[end]); N.append(tg[end] * sgn); UV.append((.5 + .5 * math.cos(t), .5 + .5 * math.sin(t)))
            for j in range(seg): I += [c, c + 1 + j, c + 2 + j]
    return np.array(P), np.array(N, float), np.array(UV, float), np.array(I)

def bezier(p0, p1, p2, p3=None, n=10):
    t = np.linspace(0, 1, n)[:, None]; p0, p1, p2 = map(lambda v: np.asarray(v, float), (p0, p1, p2))
    if p3 is None: return (1 - t) ** 2 * p0 + 2 * (1 - t) * t * p1 + t ** 2 * p2
    p3 = np.asarray(p3, float); return (1 - t) ** 3 * p0 + 3 * (1 - t) ** 2 * t * p1 + 3 * (1 - t) * t ** 2 * p2 + t ** 3 * p3

def quad(p0, p1, p2, p3, uv=((0, 1), (1, 1), (1, 0), (0, 0)), n=None):
    P = np.array([p0, p1, p2, p3], float)
    if n is None: n = np.cross(P[1] - P[0], P[3] - P[0]); n = n / (np.linalg.norm(n) + 1e-12)
    return P, np.tile(np.asarray(n, float), (4, 1)), np.array(uv, float), np.array([0, 1, 2, 0, 2, 3])

def polyfan(pts, n=None):
    """flat convex polygon cap"""
    pts = np.asarray(pts, float); c = pts.mean(0)
    if n is None:
        n = np.cross(pts[1] - pts[0], pts[2] - pts[0]); n = n / (np.linalg.norm(n) + 1e-12)
    P = np.vstack([c, pts]); k = len(pts); I = []
    for i in range(k): I += [0, 1 + i, 1 + (i + 1) % k]
    lo, hi = pts.min(0), pts.max(0); ext = np.maximum(hi - lo, 1e-6); ax = np.argsort(-ext)[:2]
    UV = (P[:, ax] - lo[ax]) / ext[ax]; return P, np.tile(n, (len(P), 1)), UV, np.array(I)

def loft(rings, closed=True, outward=True, caps=False):
    """flat-shaded loft between equal-sized point rings (list of (k,3)); returns list of (k_station, k_seg, P,N,UV,I) quads grouped later by caller"""
    out = []; R = [np.asarray(r, float) for r in rings]; m = len(R[0])
    for s in range(len(R) - 1):
        cen = (R[s].mean(0) + R[s + 1].mean(0)) / 2
        for k in range(m if closed else m - 1):
            k2 = (k + 1) % m; p = [R[s][k], R[s][k2], R[s + 1][k2], R[s + 1][k]]; n = np.cross(p[1] - p[0], p[3] - p[0]); n2 = np.cross(p[2] - p[1], p[0] - p[1]) if np.linalg.norm(n) < 1e-9 else n
            n = n2 / (np.linalg.norm(n2) + 1e-12); mid = np.mean(p, 0)
            if (np.dot(n, mid - cen) < 0) == outward: n = -n; p = p[::-1]; uv = ((0, 0), (1, 0), (1, 1), (0, 1))
            else: uv = ((0, 1), (1, 1), (1, 0), (0, 0))
            out.append((s, k, np.array(p), np.tile(n, (4, 1)), np.array(uv, float), np.array([0, 1, 2, 0, 2, 3])))
    return out

# ------------------------------------------------------------------------------------------------ atlas cells
def load_cells():
    import atlas
    return atlas.CELLS, atlas.FOLIAGE
CELLS = FOLIAGE = None

def cell_rect(mat, name):
    global CELLS, FOLIAGE
    if CELLS is None:
        import atlas; CELLS, FOLIAGE = atlas.CELLS, atlas.FOLIAGE
    import atlas
    if mat == 'atlas':
        i = atlas.CELL_INDEX[name]; n = atlas.GRID; px = atlas.CELL_PX; m = 2; cx, cy = i % n, i // n; W = n * px
        return ((cx * px + m) / W, (cy * px + m) / W, ((cx + 1) * px - m) / W, ((cy + 1) * px - m) / W)
    i = atlas.FOLIAGE_INDEX[name]; n = atlas.FGRID; px = atlas.FCELL_PX; cx, cy = i % n, i // n; W = n * px
    return (cx * px / W, cy * px / W, (cx + 1) * px / W, (cy + 1) * px / W)

# ------------------------------------------------------------------------------------------------ builder
class Mesh:
    def __init__(self, name):
        self.name = name; self.groups = {}; self.nodes = []; self.emissive = 1.0; self.root_extra = {}
    def put(self, prim, cell, xf=None, mesh='main', mat='atlas', uvr=None):
        P, N, UV, I = prim; P = np.asarray(P, float); N = np.asarray(N, float); UV = np.asarray(UV, float).copy(); I = np.asarray(I, int)
        if xf is not None:
            xf = np.asarray(xf, float); P = P @ xf[:3, :3].T + xf[:3, 3]
            try: nm = np.linalg.inv(xf[:3, :3]).T
            except np.linalg.LinAlgError: nm = xf[:3, :3]
            N = N @ nm.T; N = N / np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-12)
        u0, v0, u1, v1 = cell_rect(mat, cell)
        if uvr is not None:
            a, b, c, d = uvr; u0, v0, u1, v1 = u0 + (u1 - u0) * a, v0 + (v1 - v0) * b, u0 + (u1 - u0) * c, v0 + (v1 - v0) * d
        UV[:, 0] = u0 + (u1 - u0) * np.clip(UV[:, 0], 0, 1); UV[:, 1] = v0 + (v1 - v0) * np.clip(UV[:, 1], 0, 1)
        tri = I.reshape(-1, 3); a, b, c = P[tri[:, 0]], P[tri[:, 1]], P[tri[:, 2]]; cr = np.cross(b - a, c - a); area = np.linalg.norm(cr, axis=1)
        keep = area > 1e-10; tri = tri[keep]; cr = cr[keep]
        nn = N[tri[:, 0]] + N[tri[:, 1]] + N[tri[:, 2]]; flip = (cr * nn).sum(1) < 0; tri[flip] = tri[flip][:, [0, 2, 1]]
        g = self.groups.setdefault((mesh, mat), dict(P=[], N=[], UV=[], I=[], n=0))
        g['P'].append(P); g['N'].append(N); g['UV'].append(UV); g['I'].append(tri.reshape(-1) + g['n']); g['n'] += len(P)
    def loft(self, rings, cellfn, xf=None, closed=True, outward=True, **kw):
        for s, k, p, n, uv, i in loft(rings, closed, outward):
            self.put((p, n, uv, i), cellfn(s, k), xf, **kw)
    def node(self, name, mesh, t=(0, 0, 0), ry=0.0):
        self.nodes.append(dict(name=name, mesh=mesh, t=t, ry=ry))
    def tris(self):
        return sum(sum(len(a) for a in g['I']) // 3 for g in self.groups.values())

def compute_tangents(P, N, UV, I):
    t = I.reshape(-1, 3); p0, p1, p2 = P[t[:, 0]], P[t[:, 1]], P[t[:, 2]]; e1, e2 = p1 - p0, p2 - p0
    d1, d2 = UV[t[:, 1]] - UV[t[:, 0]], UV[t[:, 2]] - UV[t[:, 0]]; det = d1[:, 0] * d2[:, 1] - d2[:, 0] * d1[:, 1]; ok = np.abs(det) > 1e-12; r = np.where(ok, 1 / np.where(ok, det, 1), 0)[:, None]
    tu = (e1 * d2[:, 1:2] - e2 * d1[:, 1:2]) * r; tv = (e2 * d1[:, 0:1] - e1 * d2[:, 0:1]) * r   # dP/du, dP/dv
    TA = np.zeros_like(P); BA = np.zeros_like(P)
    for k in range(3): np.add.at(TA, t[:, k], tu); np.add.at(BA, t[:, k], tv)
    TA = TA - N * (TA * N).sum(1, keepdims=True); ln = np.linalg.norm(TA, axis=1)
    bad = ln < 1e-9; alt = np.cross(N, np.where(np.abs(N[:, 1:2]) < .9, [[0, 1., 0]], [[1., 0, 0]])); TA[bad] = alt[bad]; TA /= np.maximum(np.linalg.norm(TA, axis=1, keepdims=True), 1e-12)
    w = np.where((np.cross(N, TA) * (-BA)).sum(1) >= 0, 1.0, -1.0); return np.hstack([TA, w[:, None]]).astype(np.float32)

def write_glb(m, path):
    bin_ = bytearray(); views = []; accs = []
    def add(data, target=None):
        while len(bin_) % 4: bin_.append(0)
        v = {'buffer': 0, 'byteOffset': len(bin_), 'byteLength': len(data)}
        if target: v['target'] = target
        bin_.extend(data); views.append(v); return len(views) - 1
    def acc(arr, ct, typ, tgt, mm=False):
        d = {'bufferView': add(arr.tobytes(), tgt), 'componentType': ct, 'count': len(arr), 'type': typ}
        if mm: d['min'] = [float(x) for x in arr.min(0)]; d['max'] = [float(x) for x in arr.max(0)]
        accs.append(d); return len(accs) - 1
    mats = []; images = []; textures = []; matidx = {}
    def need_mat(mat):
        if mat in matidx: return matidx[mat]
        def img(fn):
            images.append({'uri': TEX_URI + fn}); textures.append({'source': len(images) - 1, 'sampler': 0}); return len(textures) - 1
        if mat == 'atlas':
            d = {'name': 'madero_props', 'pbrMetallicRoughness': {'baseColorTexture': {'index': img('prop_atlas.png')}, 'metallicRoughnessTexture': {'index': img('prop_atlas_mr.png')}, 'metallicFactor': 1.0, 'roughnessFactor': 1.0},
                 'emissiveTexture': {'index': img('prop_atlas_e.png')}, 'emissiveFactor': [1, 1, 1]}
            if m.emissive != 1.0: d['extensions'] = {'KHR_materials_emissive_strength': {'emissiveStrength': float(m.emissive)}}
        else:
            d = {'name': 'madero_foliage', 'pbrMetallicRoughness': {'baseColorTexture': {'index': img('prop_foliage.png')}, 'metallicFactor': 0.0, 'roughnessFactor': 0.9}, 'alphaMode': 'MASK', 'alphaCutoff': 0.5, 'doubleSided': True}
        mats.append(d); matidx[mat] = len(mats) - 1; return matidx[mat]
    meshes = []; meshidx = {}
    for name in sorted({k[0] for k in m.groups}, key=lambda n: (n != 'main', n)):
        prims = []
        for (mn, mat), g in sorted(m.groups.items()):
            if mn != name: continue
            P = np.vstack(g['P']).astype(np.float32); N = np.vstack(g['N']).astype(np.float32); UV = np.vstack(g['UV']).astype(np.float32); I = np.concatenate(g['I'])
            tan = compute_tangents(P.astype(float), N.astype(float), UV.astype(float), I)
            idx = I.astype(np.uint16 if len(P) < 65535 else np.uint32); ict = 5123 if idx.dtype == np.uint16 else 5125
            at = {'POSITION': acc(P, 5126, 'VEC3', 34962, True), 'NORMAL': acc(N, 5126, 'VEC3', 34962), 'TANGENT': acc(tan, 5126, 'VEC4', 34962), 'TEXCOORD_0': acc(UV, 5126, 'VEC2', 34962)}
            prims.append({'attributes': at, 'indices': acc(idx, ict, 'SCALAR', 34963), 'material': need_mat(mat)})
        meshidx[name] = len(meshes); meshes.append({'name': name, 'primitives': prims})
    nodes = [{'name': m.name, 'mesh': 0, 'children': list(range(1, 1 + len(m.nodes)))}]
    for nd in m.nodes:
        n = {'name': nd['name'], 'mesh': meshidx[nd['mesh']], 'translation': [float(x) for x in nd['t']]}
        if nd['ry']: a = math.radians(nd['ry']) / 2; n['rotation'] = [0.0, math.sin(a), 0.0, math.cos(a)]
        nodes.append(n)
    ext = sorted({e for mm in mats for e in mm.get('extensions', {})})
    j = {'asset': {'version': '2.0', 'generator': 'nexus tools/madero/props'}, 'scene': 0, 'scenes': [{'name': 'Scene', 'nodes': [0]}], 'nodes': nodes, 'meshes': meshes, 'materials': mats,
         'accessors': accs, 'bufferViews': views, 'buffers': [{'byteLength': len(bin_)}], 'images': images, 'textures': textures,
         'samplers': [{'magFilter': 9729, 'minFilter': 9987, 'wrapS': 33071, 'wrapT': 33071}]}
    if ext: j['extensionsUsed'] = ext
    js = json.dumps(j, separators=(',', ':')).encode(); js += b' ' * ((4 - len(js) % 4) % 4)
    while len(bin_) % 4: bin_.append(0)
    out = struct.pack('<III', 0x46546C67, 2, 12 + 8 + len(js) + 8 + len(bin_)) + struct.pack('<II', len(js), 0x4E4F534A) + js + struct.pack('<II', len(bin_), 0x004E4942) + bytes(bin_)
    os.makedirs(os.path.dirname(path), exist_ok=True); open(path, 'wb').write(out); return len(out)

def save(m, name):
    p = os.path.join(MODELS, name + '.glb'); sz = write_glb(m, p); print('%-26s %6.1f KB %5d tris' % (name, sz / 1024, m.tris())); return p

def rng(seed): return np.random.default_rng(seed)
