#!/usr/bin/env python3
"""Modular modern-Tokyo city blocks as .glb (45 m x 45 m, same size as a terrain zone): street tile with sidewalks, lamps, 1-4 buildings with lit windows, shopfronts,
   vertical neon signs, rooftop equipment. Output: assets/models/city/block_{a,b,c,d}.glb + block_x.lights.json (positions/colours of lamps and neon lights for the editor).
   Needs numpy only; textures come from gen_city_textures.py."""
import json, os, struct, sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__)); TEX = os.path.join(HERE, 'tex') + os.sep; OUT = os.path.join(HERE, '..', '..', 'assets', 'models', 'city') + os.sep
ATLAS = json.load(open(TEX+'signs_atlas.json'))
class Glb:
    def __init__(s): s.mats = []; s.prims = {}; s.lights = []
    def mat(s, key, **kw):
        if key not in s.prims: s.mats.append(dict(name=key, **kw)); s.prims[key] = dict(p=[], n=[], uv=[], i=[])
        return s.prims[key]
    def quad(s, key, pts, uvs):
        P = s.prims[key]; p = np.array(pts, np.float32); n = np.cross(p[1]-p[0], p[3]-p[0]); n /= max(np.linalg.norm(n), 1e-9); b = len(P['p'])
        P['p'] += [list(x) for x in p]; P['n'] += [list(n)]*4; P['uv'] += [list(u) for u in uvs]; P['i'] += [b, b+1, b+2, b, b+2, b+3]
def _tri(s, key, pts, uvs):
    P = s.prims[key]; p = np.array(pts, np.float32); n = np.cross(p[1]-p[0], p[2]-p[0]); n /= max(np.linalg.norm(n), 1e-9); b = len(P['p'])
    P['p'] += [list(x) for x in p]; P['n'] += [list(n)]*3; P['uv'] += [list(u) for u in uvs]; P['i'] += [b, b+1, b+2]
Glb.tri = _tri
def png_bytes(name): return open(TEX+name, 'rb').read()

def box(g, mk, x0, y0, z0, x1, y1, z1, uvf, top=None, bottom=None, sides=(True, True, True, True)):
    """uvf(face, a, b) -> (u, v) for the 4 side faces: a = metres along the wall, b = metres up. Faces ordered +z, +x, -z, -x. CCW seen from outside."""
    faces = [((x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1), 'z+', x0, x1), ((x1, y0, z1), (x1, y0, z0), (x1, y1, z0), (x1, y1, z1), 'x+', z1, z0),
             ((x1, y0, z0), (x0, y0, z0), (x0, y1, z0), (x1, y1, z0), 'z-', x1, x0), ((x0, y0, z0), (x0, y0, z1), (x0, y1, z1), (x0, y1, z0), 'x-', z0, z1)]
    for k, (a, b, c, d, nm, s0, s1) in enumerate(faces):
        if not sides[k]: continue
        L = abs(s1-s0); g.quad(mk, [a, b, c, d], [uvf(nm, 0, y0), uvf(nm, L, y0), uvf(nm, L, y1), uvf(nm, 0, y1)])
    if top: tk, tuv = top; g.quad(tk, [(x0, y1, z1), (x1, y1, z1), (x1, y1, z0), (x0, y1, z0)], [tuv(x0, z1), tuv(x1, z1), tuv(x1, z0), tuv(x0, z0)])
    if bottom is None: bottom = y0 > 0.6          # anything floating above the ground (ceilings, roofs, awnings, canopies, upper floors) also gets an underside, visible from inside / below
    if bottom: g.quad(mk, [(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)], [uvf('y-', 0, 0), uvf('y-', x1-x0, 0), uvf('y-', x1-x0, z1-z0), uvf('y-', 0, z1-z0)])

def base_tile(g):
    """road tile + sidewalk platform + four lamps (shared by every block variant); returns the sidewalk height"""
    g.mat('road', base='road_albedo.jpg', mr='road_mr.jpg', nrm='road_normal.jpg', rough=.4, metal=1.0)   # wet asphalt: lower roughness factor = sharp neon reflections (SSR / probes)
    g.mat('paving', base='paving_albedo.jpg', rough=.5, metal=0.0); g.mat('concrete', base='concrete_albedo.jpg', rough=.85, metal=0.0)
    g.mat('metal', color=[.18, .19, .21], rough=.45, metal=.8)
    g.mat('lampglow', color=[.0, .0, .0], emissive=[1.0, .86, .62], estrength=6.0)
    g.mat('shop', base='shop_albedo.jpg', mr='shop_mr.jpg', em='shop_emissive.jpg', rough=1.0, metal=1.0, emissive=[1, 1, 1], estrength=2.0)
    g.mat('signs', base='signs_albedo.jpg', em='signs_emissive.jpg', rough=.5, metal=0.0, emissive=[1, 1, 1], estrength=5.0)
    FAC = {'office': 'facade_office', 'apartment': 'facade_apartment', 'tile': 'facade_tile', 'dark': 'facade_dark'}
    for k, v in FAC.items(): g.mat('fac_'+k, base=v+'_albedo.jpg', mr=v+'_mr.jpg', em=v+'_emissive.jpg', rough=1.0, metal=1.0, emissive=[1, 1, 1], estrength=3.0)
    # road: whole tile, UV 0..1 (45 m)
    RY = 0.05   # road 5 cm above y=0: a flat terrain / grid / slab at y=0 under the block does not z-fight with it
    g.quad('road', [(0, RY, 45), (45, RY, 45), (45, RY, 0), (0, RY, 0)], [(0, 0), (1, 0), (1, 1), (0, 1)])
    # sidewalk platform 6..39
    H = .15; box(g, 'concrete', 6, 0, 6, 39, H, 39, lambda f, a, b: (a/4, b/4), top=('paving', lambda x, z: (x/4, z/4)))
    # lamps at the four platform corners
    import streetlight as SL
    for (lx, lz) in ((7.2, 7.2), (37.8, 7.2), (7.2, 37.8), (37.8, 37.8)):
        hx = -1 if lx < 22 else 1                                                                           # the arm points over the street
        pos = SL.add_streetlight(g, lx, H, lz, hx)                                                          # the user's Meshy street lamp (decimated), baked into the block
        box(g, 'lampglow', pos[0]-.5, pos[1]-.03, pos[2]-.16, pos[0]+.5, pos[1]+.05, pos[2]+.16, lambda f, a, b: (0, 0), top=('lampglow', lambda x, z: (0, 0)))   # glowing lens under the head
        g.lights.append(dict(pos=[float(pos[0]), float(pos[1]-.4), float(pos[2])], color=[1.0, .82, .55], intensity=110.0, range=20.0, kind='lamp'))
    return H

MEGA_H = {'a': [280], 'b': [200, 260], 'c': [130, 190, 240, 160], 'd': [170, 310, 220]}   # tower heights (m above the ground) per lot; 0/None = old low-rise

def build_block(variant, seed):
    r = np.random.default_rng(seed); g = Glb(); H = base_tile(g)
    # --- building layouts inside the lot 9..36 (27 x 27)
    lots = {'a': [(9.5, 9.5, 35.5, 35.5)],                                           # one big tower
            'b': [(9.5, 9.5, 22.0, 35.5), (23.2, 9.5, 35.5, 35.5)],                    # two slabs
            'c': [(9.5, 9.5, 20.5, 22.0), (21.7, 9.5, 35.5, 22.0), (9.5, 23.2, 22.5, 35.5), (23.7, 23.2, 35.5, 35.5)],   # four small
            'd': [(9.5, 9.5, 35.5, 20.0), (9.5, 21.2, 25.5, 35.5), (26.7, 21.2, 35.5, 35.5)]}[variant]
    styles = ['office', 'apartment', 'tile', 'dark']; sign_names = list(ATLAS['rects'].keys())
    for bi, (x0, z0, x1, z1) in enumerate(lots):
        st = styles[(seed+bi*3) % 4]; fl = int(r.integers(5, 14)) if variant != 'c' else int(r.integers(4, 9)); gh = 4.5; top = gh+fl*3.5; y0 = H
        mega = MEGA_H.get(variant); mega = mega[bi % len(mega)] if mega else None
        if mega: fl = 8; top = gh+fl*3.5
        off_u, off_v = r.random()*18, r.random()*28; fk = 'fac_'+st
        def uvf(face, a, b, base=0.0): return ((a+base+off_u)/18.0, (b-y0-gh+off_v)/28.0)
        # shop ground floor: UV along the wall / 18 m, v from the strip (0..1 over 4.5 m)
        def uvs(face, a, b): return ((a+off_u)/18.0, 1.0-(b-y0)/gh if False else (b-y0)/gh)
        # upper floors: real geometry (window openings with reveals, sills, balconies, slab bands) on relief wall textures with normal maps
        import gen_city_facades as FA
        FA.building(g, r, x0, z0, x1, z1, y0+gh, fl, {'office': 'ribbon', 'apartment': 'brick', 'tile': 'plaster', 'dark': 'curtain'}[st], tint=[(1, 1, 1), (1, .98, .94), (.96, .93, .86), (.55, .6, .66)][styles.index(st)])
        FA.awnings(g, r, x0, z0, x1, z1, y0, gh); FA.hero_shopfront(g, r, x0, z0, x1, z1, y0, gh)
        # ground floor shopfront (4.5 m) on the two street-facing sides, concrete on the other two
        box(g, 'shop', x0, y0, z0, x1, y0+gh, z1, lambda f, a, b: ((a+off_u)/18.0, (b-y0)/gh*.0+ (b-y0)/gh))
        # slab between ground and first floor + parapet on the roof
        if mega:
            import mega as MG; MG.megatower(g, r, (x0, z0, x1, z1), y0+gh+fl*3.5, mega, fk, ATLAS, ['cyan', 'mag', 'cyan', 'amber'][bi % 4])
        pt = .6; box(g, 'concrete', x0-.15, y0+gh-.25, z0-.15, x1+.15, y0+gh+.05, z1+.15, lambda f, a, b: (a/4, b/4))
        for (px0, pz0, px1, pz1) in ((x0, z0, x1, z0+.25), (x0, z1-.25, x1, z1), (x0, z0, x0+.25, z1), (x1-.25, z0, x1, z1)):
            if mega: break
            box(g, 'concrete', px0, y0+gh+fl*3.5, pz0, px1, y0+gh+fl*3.5+pt, pz1, lambda f, a, b: (a/4, b/4), top=('concrete', lambda x, z: (x/4, z/4)))
        if not mega:
            # rooftop equipment
            for k in range(int(r.integers(2, 5))):
                ex, ez = r.uniform(x0+1.5, x1-3.5), r.uniform(z0+1.5, z1-3.5); w, d, h = r.uniform(1.2, 2.6), r.uniform(1.0, 2.0), r.uniform(.8, 2.0)
                box(g, 'metal', ex, y0+gh+fl*3.5, ez, ex+w, y0+gh+fl*3.5+h, ez+d, lambda f, a, b: (a, b), top=('metal', lambda x, z: (x, z)))
            if r.random() < .6:
                ax, az = (x0+x1)/2, (z0+z1)/2; box(g, 'metal', ax-.06, y0+gh+fl*3.5, az-.06, ax+.06, y0+gh+fl*3.5+9, az+.06, lambda f, a, b: (a, b))
                g.lights.append(dict(pos=[ax, y0+gh+fl*3.5+9.2, az], color=[1.0, .1, .1], intensity=12.0, range=7.0, kind='beacon'))
        # vertical neon signs on the facades that face the street (+z and -z sides, and +x / -x)
        for side in range(int(r.integers(2, 5))):
            nm = sign_names[int(r.integers(len(sign_names)))]; u0, v0, u1, v1 = ATLAS['rects'][nm]; sw_, sh_ = 1.3, 5.2; sy = y0+gh+float(r.uniform(.4, max(.5, fl*3.5-sh_-.5))); face = int(r.integers(4))
            if face == 0: sx, sz, dx, dz = r.uniform(x0+1, x1-1-sw_), z1, 1, 0
            elif face == 1: sx, sz, dx, dz = x1, r.uniform(z0+1, z1-1-sw_), 0, -1
            elif face == 2: sx, sz, dx, dz = r.uniform(x0+1+sw_, x1-1), z0, -1, 0
            else: sx, sz, dx, dz = x0, r.uniform(z0+1+sw_, z1-1), 0, 1
            # sign panel: a thin box projecting 0.35 m from the wall, textured on its outer face only (quad), metal sides
            nx_, nz_ = (0, 1) if face == 0 else (1, 0) if face == 1 else (0, -1) if face == 2 else (-1, 0)
            a = np.array([sx, sy, sz]); e = np.array([dx*sw_, 0, dz*sw_]); up = np.array([0, sh_, 0]); o = np.array([nx_, 0, nz_])*.35
            p0, p1, p2, p3 = a+o, a+e+o, a+e+up+o, a+up+o
            g.quad('signs', [p0, p1, p2, p3], [(u0, 1-v1), (u1, 1-v1), (u1, 1-v0), (u0, 1-v0)])
            g.quad('metal', [a, a+up, a+up+o, a+o][::-1], [(0, 0)]*4) if False else None
            c = np.array([int(ATLAS and 0)]) if False else None
            g.lights.append(dict(pos=[float(a[0]+e[0]/2+o[0]*2.2), float(sy+sh_/2), float(a[2]+e[2]/2+o[2]*2.2)], color=[1.0, .3, .55] if side % 2 else [.3, .8, 1.0], intensity=14.0, range=8.0, kind='neon'))
    return g

# ---------- glb writer ----------
def orient_and_dedupe(p, n, idx):
    """decimated (vertex-cluster) Meshy meshes come out with ~25 % of their triangles wound against their own normals -> back-face culled = holes seen from outside; flip those.
       Also drops exact duplicate triangles (same vertices in the same winding: they only z-fight / cost fill rate). Box-built geometry is already consistent and is left untouched."""
    tri = idx.reshape(-1, 3).astype(np.int64); T = p[tri].astype(np.float64); gn = np.cross(T[:, 1]-T[:, 0], T[:, 2]-T[:, 0]); vn = n[tri].astype(np.float64).sum(1)
    d = (gn*vn).sum(1); mag = np.linalg.norm(gn, axis=1)*np.linalg.norm(vn, axis=1); flip = (mag > 1e-12) & (d < -.3*mag)
    tri[flip] = tri[flip][:, [0, 2, 1]]
    P = np.round(p.astype(np.float64)[tri], 3); rot = np.argmin(P[:, :, 0]*1e6+P[:, :, 1]*1e3+P[:, :, 2], axis=1)                  # canonical cyclic rotation keeps the winding
    cyc = np.stack([(rot+k) % 3 for k in range(3)], 1); Q = np.take_along_axis(P, cyc[:, :, None], 1).reshape(len(P), 9)
    _, first = np.unique(Q, axis=0, return_index=True); keep = np.sort(first)
    return tri[keep].astype(np.uint32).reshape(-1)

def write_glb(g, path, jpeg_max=None):
    bin_ = bytearray(); views = []; accs = []; images = []; textures = []; materials = []; meshprims = []; img_idx = {}
    def add(data, target=None):
        while len(bin_) % 4: bin_.append(0)
        v = {'buffer': 0, 'byteOffset': len(bin_), 'byteLength': len(data)}
        if target: v['target'] = target
        bin_.extend(data); views.append(v); return len(views)-1
    def tex(name):
        if name not in img_idx:
            images.append({'bufferView': add(png_bytes(name)), 'mimeType': 'image/png' if name.endswith('.png') else 'image/jpeg', 'name': name}); textures.append({'source': len(images)-1}); img_idx[name] = len(textures)-1
        return img_idx[name]
    used = [m for m in g.mats if g.prims[m['name']]['i']]
    for m in used:
        mt = {'name': m['name'], 'doubleSided': False}; pbr = {'metallicFactor': m.get('metal', 0.0), 'roughnessFactor': m.get('rough', .8)}
        if 'base' in m: pbr['baseColorTexture'] = {'index': tex(m['base'])}
        if 'color' in m: pbr['baseColorFactor'] = list(m['color'])+[m.get('alpha', 1.0)]
        if 'alpha' in m: mt['alphaMode'] = 'BLEND'; mt['doubleSided'] = True                                       # window glass
        if 'mr' in m: pbr['metallicRoughnessTexture'] = {'index': tex(m['mr'])}
        if 'nrm' in m: mt['normalTexture'] = {'index': tex(m['nrm'])}
        if m.get('mask'): mt['alphaMode'] = 'MASK'; mt['alphaCutoff'] = .5; mt['doubleSided'] = True                 # neon strokes: the base texture's alpha cuts the shape out of the quad
        mt['pbrMetallicRoughness'] = pbr
        if 'em' in m: mt['emissiveTexture'] = {'index': tex(m['em'])}
        if 'emissive' in m: mt['emissiveFactor'] = list(m['emissive'])
        if m.get('estrength', 1.0) != 1.0 and 'emissive' in m: mt['extensions'] = {'KHR_materials_emissive_strength': {'emissiveStrength': m['estrength']}}
        materials.append(mt)
    for mi, m in enumerate(used):
        P = g.prims[m['name']]
        p = np.array(P['p'], np.float32); n = np.array(P['n'], np.float32); uv = np.array(P['uv'], np.float32); idx = np.array(P['i'], np.uint32)
        idx = orient_and_dedupe(p, n, idx)
        def acc(arr, ct, typ, tgt, mm=False):
            d = {'bufferView': add(arr.tobytes(), tgt), 'componentType': ct, 'count': len(arr), 'type': typ}
            if mm: d['min'] = [float(x) for x in arr.min(0)]; d['max'] = [float(x) for x in arr.max(0)]
            accs.append(d); return len(accs)-1
        meshprims.append({'attributes': {'POSITION': acc(p, 5126, 'VEC3', 34962, True), 'NORMAL': acc(n, 5126, 'VEC3', 34962), 'TEXCOORD_0': acc(uv, 5126, 'VEC2', 34962)}, 'indices': acc(idx.reshape(-1, 1), 5125, 'SCALAR', 34963), 'material': mi, 'mode': 4})
    js = {'asset': {'version': '2.0', 'generator': 'nexus gen_city_blocks'}, 'extensionsUsed': ['KHR_materials_emissive_strength'], 'scene': 0, 'scenes': [{'nodes': [0]}], 'nodes': [{'mesh': 0, 'name': os.path.basename(path)}],
          'meshes': [{'name': 'block', 'primitives': meshprims}], 'materials': materials, 'textures': textures, 'images': images, 'samplers': [{'magFilter': 9729, 'minFilter': 9987, 'wrapS': 10497, 'wrapT': 10497}],
          'accessors': accs, 'bufferViews': views, 'buffers': [{'byteLength': len(bin_)}]}
    for t in js['textures']: t['sampler'] = 0
    j = json.dumps(js, separators=(',', ':')).encode(); j += b' '*(-len(j) % 4); b = bytes(bin_)+b'\0'*(-len(bin_) % 4)
    open(path, 'wb').write(struct.pack('<III', 0x46546C67, 2, 28+len(j)+len(b))+struct.pack('<II', len(j), 0x4E4F534A)+j+struct.pack('<II', len(b), 0x004E4942)+b)
if __name__ == '__main__':
    os.makedirs(OUT, exist_ok=True)
    for k, (v, seed) in enumerate((('a', 101), ('b', 202), ('c', 303), ('d', 404))):
        g = build_block(v, seed); write_glb(g, OUT+f'block_{v}.glb'); json.dump(g.lights, open(OUT+f'block_{v}.lights.json', 'w'), indent=1); json.dump(getattr(g, 'signs', []), open(OUT+f'block_{v}.signs.json', 'w'))
        tris = sum(len(P['i'])//3 for P in g.prims.values()); print(v, tris, 'tris', len(g.lights), 'lights', os.path.getsize(OUT+f'block_{v}.glb')//1024, 'KB')
