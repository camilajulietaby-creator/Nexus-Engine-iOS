"""Shared helpers for the Puerto Madero architecture generators: mesh builder (numpy only), tangent generation, GLB writer.

Conventions: Y up, metres, CCW front faces, +Z = front of buildings. UVs are glTF style (v grows downwards in the image).
Textures are referenced by relative URI ('../../textures/madero/...') so every model shares the same GPU textures.
"""
import json, os, struct, math, contextlib
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..', '..'))
MODELS = os.path.join(ROOT, 'assets', 'models', 'madero')
TEXD = os.path.join(ROOT, 'assets', 'textures', 'madero')
TEX_URI = '../../textures/madero/'


def srgb2lin(c):
    c = np.asarray(c, float)
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def tint(rgb255):
    """sRGB 0..255 colour -> linear baseColorFactor rgb"""
    return [float(x) for x in srgb2lin(np.asarray(rgb255, float) / 255.0)]


def _norm(v):
    v = np.asarray(v, float)
    n = np.linalg.norm(v, axis=-1, keepdims=True)
    return v / np.maximum(n, 1e-12)


def rot_y(deg):
    a = math.radians(deg); c, s = math.cos(a), math.sin(a)
    return np.array([[c, 0, s], [0, 1, 0], [-s, 0, c]])


class Mesh:
    def __init__(self, name):
        self.name = name
        self.mats = {}
        self.chunks = {}
        self.R = np.eye(3); self.t = np.zeros(3); self.s = 1.0
        self._stack = []

    # ---- materials -------------------------------------------------------------------------------------------------
    def material(self, name, base=None, color=None, alpha=1.0, metal=0.0, rough=0.8, normal=None, mr=None,
                 emissive_tex=None, emissive=None, emissive_strength=1.0, double=False, mode=None):
        self.mats[name] = dict(name=name, base=base, color=color, alpha=alpha, metal=metal, rough=rough, normal=normal,
                               mr=mr, emissive_tex=emissive_tex, emissive=emissive, estr=emissive_strength,
                               double=double, mode=mode)
        self.chunks.setdefault(name, [])

    # ---- transform stack ---------------------------------------------------------------------------------------------
    @contextlib.contextmanager
    def at(self, pos=(0, 0, 0), yaw=0.0, scale=1.0):
        saved = (self.R.copy(), self.t.copy(), self.s)
        R = rot_y(yaw)
        self.t = self.t + self.s * (self.R @ np.asarray(pos, float))
        self.R = self.R @ R
        self.s = self.s * scale
        try:
            yield self
        finally:
            self.R, self.t, self.s = saved

    def _emit(self, mat, P, N, UV, I):
        P = np.asarray(P, float).reshape(-1, 3); N = np.asarray(N, float).reshape(-1, 3)
        P = (P * self.s) @ self.R.T + self.t
        N = _norm(N @ self.R.T)
        self.chunks[mat].append((P.astype(np.float32), N.astype(np.float32), np.asarray(UV, np.float32).reshape(-1, 2),
                                 np.asarray(I, np.int64).reshape(-1, 3)))

    # ---- primitives ------------------------------------------------------------------------------------------------
    def tri(self, mat, p, uv):
        p = np.asarray(p, float)
        n = np.cross(p[1] - p[0], p[2] - p[0])
        if np.linalg.norm(n) < 1e-12: return
        self._emit(mat, p, np.tile(n, (3, 1)), uv, [[0, 1, 2]])

    def quad(self, mat, p, uv):
        """4 points CCW seen from the front side (planar or slightly twisted)"""
        p = np.asarray(p, float)
        n = np.cross(p[2] - p[0], p[3] - p[1])
        if np.linalg.norm(n) < 1e-12: return
        self._emit(mat, p, np.tile(n, (4, 1)), uv, [[0, 1, 2], [0, 2, 3]])

    def fan(self, mat, pts, uvs):
        """convex polygon, CCW from the front"""
        pts = np.asarray(pts, float)
        n = np.zeros(3)
        for i in range(1, len(pts) - 1): n += np.cross(pts[i] - pts[0], pts[i + 1] - pts[0])
        if np.linalg.norm(n) < 1e-12: return
        I = [[0, i, i + 1] for i in range(1, len(pts) - 1)]
        self._emit(mat, pts, np.tile(n, (len(pts), 1)), uvs, I)

    def grid(self, mat, P, UV, flip=False):
        """P[r,c,3]; columns go round/along, rows go along the sweep. Smooth normals from finite differences, orientation
        fixed per triangle against them. flip reverses the normal direction."""
        P = np.asarray(P, float); UV = np.asarray(UV, float)
        R, C = P.shape[:2]
        dc = np.gradient(P, axis=1); dr = np.gradient(P, axis=0)
        N = np.cross(dc, dr)
        if flip: N = -N
        bad = np.linalg.norm(N, axis=2) < 1e-9
        if bad.any():            # collapsed ring (apex): borrow a neighbouring row's normal
            for r in range(R):
                for c in range(C):
                    if bad[r, c]:
                        rr = r + 1 if r + 1 < R else r - 1
                        N[r, c] = N[rr, c] if not bad[rr, c] else np.array([0, 1, 0])
        N = _norm(N)
        idx = np.arange(R * C).reshape(R, C)
        a = idx[:-1, :-1].ravel(); b = idx[:-1, 1:].ravel(); c_ = idx[1:, 1:].ravel(); d = idx[1:, :-1].ravel()
        T = np.concatenate([np.stack([a, d, c_], 1), np.stack([a, c_, b], 1)])
        Pf = P.reshape(-1, 3); Nf = N.reshape(-1, 3)
        g = np.cross(Pf[T[:, 1]] - Pf[T[:, 0]], Pf[T[:, 2]] - Pf[T[:, 0]])
        nm = Nf[T].sum(1)
        wrong = (g * nm).sum(1) < 0
        T[wrong] = T[wrong][:, [0, 2, 1]]
        ok = np.linalg.norm(g, axis=1) > 1e-12
        self._emit(mat, Pf, Nf, UV.reshape(-1, 2), T[ok])

    def box(self, mat, x0, y0, z0, x1, y1, z1, tile=2.0, faces='+x-x+z-z+y-y', uvr=None):
        """axis aligned box with world-metric UVs (u,v = metres / tile). uvr=(u0,v0,u1,v1) maps every face to that rect instead."""
        def uvq(a0, a1, b0, b1):
            if uvr is not None:
                u0, v0, u1, v1 = uvr; return [(u0, v1), (u1, v1), (u1, v0), (u0, v0)]
            return [(a0 / tile, b1 / tile * -1 + 0), (a1 / tile, -b1 / tile), (a1 / tile, -b0 / tile), (a0 / tile, -b0 / tile)]
        F = {'+x': ([(x1, y0, z1), (x1, y0, z0), (x1, y1, z0), (x1, y1, z1)], (-z1, -z0, y0, y1)),
             '-x': ([(x0, y0, z0), (x0, y0, z1), (x0, y1, z1), (x0, y1, z0)], (z0, z1, y0, y1)),
             '+z': ([(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)], (x0, x1, y0, y1)),
             '-z': ([(x1, y0, z0), (x0, y0, z0), (x0, y1, z0), (x1, y1, z0)], (-x1, -x0, y0, y1)),
             '+y': ([(x0, y1, z1), (x1, y1, z1), (x1, y1, z0), (x0, y1, z0)], (x0, x1, -z1, -z0)),
             '-y': ([(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)], (x0, x1, z0, z1))}
        for k in ('+x', '-x', '+z', '-z', '+y', '-y'):
            if k in faces:
                pts, (a0, a1, b0, b1) = F[k]
                if uvr is not None:
                    u0, v0, u1, v1 = uvr; uv = [(u0, v1), (u1, v1), (u1, v0), (u0, v0)]
                else:
                    uv = [(a0 / tile, -b0 / tile), (a1 / tile, -b0 / tile), (a1 / tile, -b1 / tile), (a0 / tile, -b1 / tile)]
                self.quad(mat, pts, uv)

    def cyl(self, mat, p0, p1, r0, r1=None, seg=8, caps=(True, True), tile=2.0, uvr=None, rings=None):
        """frustum between two points. smooth sides. UVs in metres/tile (or uvr rect)"""
        r1 = r0 if r1 is None else r1
        p0 = np.asarray(p0, float); p1 = np.asarray(p1, float)
        ax = p1 - p0; L = np.linalg.norm(ax)
        if L < 1e-9: return
        a = ax / L
        ref = np.array([0, 1, 0]) if abs(a[1]) < 0.9 else np.array([1, 0, 0])
        u = _norm(np.cross(ref, a)); v = np.cross(a, u)      # u x v = a
        # (u x v = a holds because v = a x u)
        th = np.linspace(0, 2 * np.pi, seg + 1)
        ts = [0.0, 1.0] if not rings else rings
        P = np.zeros((len(ts), seg + 1, 3)); UV = np.zeros((len(ts), seg + 1, 2))
        for i, t in enumerate(ts):
            c = p0 + ax * t; r = r0 + (r1 - r0) * t
            P[i] = c + r * (np.cos(th)[:, None] * u + np.sin(th)[:, None] * v)
            if uvr is None:
                UV[i, :, 0] = th / (2 * np.pi) * (2 * np.pi * max(r0, r1)) / tile; UV[i, :, 1] = -t * L / tile
            else:
                u0, v0, u1, v1 = uvr; UV[i, :, 0] = u0 + (u1 - u0) * th / (2 * np.pi); UV[i, :, 1] = v1 + (v0 - v1) * t
        # normals must be outward: with u x v = a, d/dtheta x d/dt = outward
        self.grid(mat, P, UV)
        for end, (cap, pp, rr, sgn) in enumerate(((caps[0], p0, r0, -1), (caps[1], p1, r1, 1))):
            if cap and rr > 1e-6:
                pts = [pp + rr * (math.cos(t) * u + math.sin(t) * v) for t in th[:-1]]
                if sgn < 0: pts = pts[::-1]
                if uvr is None:
                    uvs = [(((q - pp) @ u) / tile, ((q - pp) @ v) / tile) for q in pts]
                else:
                    u0, v0, u1, v1 = uvr; mu, mv = (u0 + u1) / 2, (v0 + v1) / 2
                    uvs = [(mu + (u1 - u0) * 0.5 * ((q - pp) @ u) / rr * .8, mv + (v1 - v0) * .5 * ((q - pp) @ v) / rr * .8) for q in pts]
                self.fan(mat, pts, uvs)

    def line(self, mat, p0, p1, r=0.03, seg=3, tile=2.0, uvr=None):
        self.cyl(mat, p0, p1, r, r, seg=seg, caps=(False, False), tile=tile, uvr=uvr)

    # ---- output ----------------------------------------------------------------------------------------------------
    def merged(self, mat):
        ch = self.chunks.get(mat, [])
        if not ch: return None
        P = np.concatenate([c[0] for c in ch]); N = np.concatenate([c[1] for c in ch]); UV = np.concatenate([c[2] for c in ch])
        off = 0; I = []
        for c in ch:
            I.append(c[3] + off); off += len(c[0])
        return P, N, UV, np.concatenate(I)

    def tri_count(self):
        return sum(len(c[3]) for ch in self.chunks.values() for c in ch)


def compute_tangents(P, N, UV, I):
    """glTF tangents (xyz + w). w is chosen so that cross(N,T)*w points to texture 'up' (-dP/dv), the convention of docs/ASSETS.md"""
    P = P.astype(np.float64); UV = UV.astype(np.float64)
    p0, p1, p2 = P[I[:, 0]], P[I[:, 1]], P[I[:, 2]]
    e1, e2 = p1 - p0, p2 - p0
    d1 = UV[I[:, 1]] - UV[I[:, 0]]; d2 = UV[I[:, 2]] - UV[I[:, 0]]
    det = d1[:, 0] * d2[:, 1] - d2[:, 0] * d1[:, 1]
    ok = np.abs(det) > 1e-14
    inv = np.where(ok, 1.0 / np.where(ok, det, 1), 0.0)[:, None]
    T = (e1 * d2[:, 1:2] - e2 * d1[:, 1:2]) * inv
    dPdv = (e2 * d1[:, 0:1] - e1 * d2[:, 0:1]) * inv
    # area weighting is implicit (unnormalised)
    acc_t = np.zeros_like(P); acc_b = np.zeros_like(P)
    for k in range(3):
        np.add.at(acc_t, I[:, k], T); np.add.at(acc_b, I[:, k], -dPdv)
    N = N.astype(np.float64)
    t = acc_t - N * (acc_t * N).sum(1, keepdims=True)
    bad = np.linalg.norm(t, axis=1) < 1e-9
    alt = np.cross(N, np.array([0, 1, 0.0])); alt2 = np.cross(N, np.array([1, 0, 0.0]))
    alt = np.where((np.linalg.norm(alt, axis=1) > 1e-6)[:, None], alt, alt2)
    t = np.where(bad[:, None], alt, t)
    t = _norm(t)
    w = np.where((np.cross(N, t) * acc_b).sum(1) < 0, -1.0, 1.0)
    return np.concatenate([t, w[:, None]], axis=1).astype(np.float32)


def write_glb(mesh, path, node_name=None):
    bin_ = bytearray(); views = []; accs = []
    def add(data, target=None):
        while len(bin_) % 4: bin_.append(0)
        v = {'buffer': 0, 'byteOffset': len(bin_), 'byteLength': len(data)}
        if target: v['target'] = target
        bin_.extend(data); views.append(v); return len(views) - 1
    def acc(arr, ct, typ, tgt, mm=False):
        d = {'bufferView': add(arr.tobytes(), tgt), 'componentType': ct, 'count': int(len(arr)), 'type': typ}
        if mm: d['min'] = [float(x) for x in arr.min(0)]; d['max'] = [float(x) for x in arr.max(0)]
        accs.append(d); return len(accs) - 1
    images = []; textures = []; tex_idx = {}
    def tex(name):
        if name not in tex_idx:
            images.append({'uri': TEX_URI + name, 'name': name}); textures.append({'source': len(images) - 1, 'sampler': 0}); tex_idx[name] = len(textures) - 1
        return tex_idx[name]
    materials = []; prims = []; used_ext = False
    for name, m in mesh.mats.items():
        g = mesh.merged(name)
        if g is None: continue
        P, N, UV, I = g
        T4 = compute_tangents(P, N, UV, I)
        mt = {'name': name}
        pbr = {'metallicFactor': float(m['metal']), 'roughnessFactor': float(m['rough'])}
        col = list(m['color'] if m['color'] is not None else [1, 1, 1]) + [float(m['alpha'])]
        pbr['baseColorFactor'] = col
        if m['base']: pbr['baseColorTexture'] = {'index': tex(m['base'])}
        if m['mr']: pbr['metallicRoughnessTexture'] = {'index': tex(m['mr'])}
        mt['pbrMetallicRoughness'] = pbr
        if m['normal']: mt['normalTexture'] = {'index': tex(m['normal'])}
        if m['emissive_tex']:
            mt['emissiveTexture'] = {'index': tex(m['emissive_tex'])}; mt['emissiveFactor'] = [1.0, 1.0, 1.0]
        elif m['emissive']:
            mt['emissiveFactor'] = list(m['emissive'])
        if (m['emissive_tex'] or m['emissive']) and m['estr'] != 1.0:
            mt['extensions'] = {'KHR_materials_emissive_strength': {'emissiveStrength': float(m['estr'])}}; used_ext = True
        if m['mode']: mt['alphaMode'] = m['mode']
        mt['doubleSided'] = bool(m['double'])
        materials.append(mt)
        idt = np.uint16 if len(P) < 65535 else np.uint32
        prims.append({'attributes': {'POSITION': acc(P, 5126, 'VEC3', 34962, True), 'NORMAL': acc(N, 5126, 'VEC3', 34962),
                                     'TANGENT': acc(T4, 5126, 'VEC4', 34962), 'TEXCOORD_0': acc(UV, 5126, 'VEC2', 34962)},
                      'indices': acc(I.astype(idt).reshape(-1, 1), 5123 if idt == np.uint16 else 5125, 'SCALAR', 34963),
                      'material': len(materials) - 1, 'mode': 4})
    js = {'asset': {'version': '2.0', 'generator': 'nexus tools/madero/arch'}, 'scene': 0, 'scenes': [{'nodes': [0]}],
          'nodes': [{'mesh': 0, 'name': node_name or mesh.name}], 'meshes': [{'name': mesh.name, 'primitives': prims}],
          'materials': materials, 'accessors': accs, 'bufferViews': views, 'buffers': [{'byteLength': 0}]}
    if textures:
        js['textures'] = textures; js['images'] = images
        js['samplers'] = [{'magFilter': 9729, 'minFilter': 9987, 'wrapS': 10497, 'wrapT': 10497}]
    if used_ext: js['extensionsUsed'] = ['KHR_materials_emissive_strength']
    while len(bin_) % 4: bin_.append(0)
    js['buffers'][0]['byteLength'] = len(bin_)
    j = json.dumps(js, separators=(',', ':')).encode(); j += b' ' * (-len(j) % 4)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    data = struct.pack('<III', 0x46546C67, 2, 28 + len(j) + len(bin_)) + struct.pack('<II', len(j), 0x4E4F534A) + j + struct.pack('<II', len(bin_), 0x004E4942) + bytes(bin_)
    open(path, 'wb').write(data)
    return len(data)


# ---- shared materials ----------------------------------------------------------------------------------------------------
def std_materials(m, which):
    """register shared-atlas materials by short key"""
    D = {
        'brick': dict(base='arch_brick_albedo.jpg', normal='arch_brick_normal.png', metal=0.0, rough=0.9),
        'glass': dict(base='arch_glass_albedo.jpg', mr='arch_glass_mr.png', emissive_tex='arch_glass_emissive.png', emissive_strength=1.6, metal=1.0, rough=1.0),
        'white': dict(base='arch_white_albedo.jpg', metal=0.0, rough=0.55),
        'steel': dict(base='arch_steel_albedo.jpg', normal='arch_steel_normal.png', metal=0.7, rough=0.55),
        'wood': dict(base='arch_wood_albedo.jpg', normal='arch_wood_normal.png', metal=0.0, rough=0.75),
        'hull_frigate': dict(base='arch_hull_frigate.jpg', metal=0.0, rough=0.8),
        'hull_corvette': dict(base='arch_hull_corvette.jpg', metal=0.2, rough=0.6),
    }
    for k in which:
        if isinstance(k, tuple):
            key, name, kw = k
        else:
            key, name, kw = k, k, {}
        d = dict(D[key]); d.update(kw)
        m.material(name, **d)
