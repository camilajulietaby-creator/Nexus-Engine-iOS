#!/usr/bin/env python3
"""Skinned kagune (own design): Ken1 = 3 tentacles, Ken2 = 4. Each tentacle is a chain of 13 bones (smooth bending), all hanging from one root bone that sits on the hero's LOWER BACK.
   Origin = the plug point on the back surface, +Z = away from the body (behind the hero), +Y up. Tentacles never cross the plane z < 0, so nothing pokes through the back.
   glTF skin + clips: 'Sway' (idle, loop) and 'Flare' (wider, faster; used while attacking later). Output assets/models/fx/fx_ken1.glb, fx_ken2.glb (replaces the static meshes). numpy only."""
import json, math, os, struct
import numpy as np
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'assets', 'models', 'fx') + os.sep
NB = 13; S = 7                                                       # bones per tentacle, sides of the tube
def tentacle_path(t, n):
    a = -1.1+2.2*t/(n-1) if n > 1 else 0.0; sc = 1.0-.28*abs(a); path = []
    for i in range(NB):
        u = i/(NB-1.0); x = math.sin(a)*2.1*u**1.4; y = (.05+2.5*u**1.15)*sc+.15*math.sin(u*3.0+t); z = .12+1.35*math.sin(u*math.pi*.55)+.25*u*math.cos(a)
        path.append(np.array([x, y, z]))
    return path
def build(n):
    pos = {'k': [], 'c': []}; nrm = {'k': [], 'c': []}; jnt = {'k': [], 'c': []}; wgt = {'k': [], 'c': []}; idx = {'k': [], 'c': []}
    nodes = []; joints = []; names = []                               # joint 0 = root; then chains
    parent = [-1]; world = [np.zeros(3)]; names.append('kagune_root'); chains = []
    def add_ring_quad(m, ring_a, ring_b, ja, jb):
        for k in range(S):
            k2 = (k+1) % S; q = [(ring_a[k], ja), (ring_a[k2], ja), (ring_b[k2], jb), (ring_b[k], jb)]
            P = np.array([p for p, _ in q]); nn = np.cross(P[1]-P[0], P[3]-P[0]); nn = nn/(np.linalg.norm(nn)+1e-9); b = len(pos[m])
            for p, j in q: pos[m].append(p); nrm[m].append(nn); jnt[m].append(j); wgt[m].append(1.0)
            idx[m] += [b, b+1, b+2, b, b+2, b+3]
    for t in range(n):
        path = tentacle_path(t, n); base = len(world); chain = []
        for i in range(NB): world.append(path[i]); parent.append(0 if i == 0 else base+i-1); names.append(f'k{t}_{i}'); chain.append(base+i)
        chains.append(chain); rings = []
        for i, c in enumerate(path):
            u = i/(NB-1.0); rad = .115*(1-u)**.8+.012; d = path[min(i+1, NB-1)]-path[max(i-1, 0)]; d = d/np.linalg.norm(d); ref = np.array([0, 1.0, 0]) if abs(d[1]) < .9 else np.array([1.0, 0, 0])
            sx = np.cross(d, ref); sx /= np.linalg.norm(sx); sy = np.cross(d, sx); rings.append([c+(sx*math.cos(2*math.pi*k/S)+sy*math.sin(2*math.pi*k/S))*rad for k in range(S)])
        for i in range(NB-1):
            add_ring_quad('k', rings[i], rings[i+1], chain[i], chain[i+1])
            if i in (2, 5, 8):                                        # thin white crack bands, hugging the surface, riding on the same bones
                grow = lambda r_, c_: [c_+(p-c_)*1.1 for p in r_]; a_ = grow(rings[i], path[i]); b_ = [p+(path[i+1]-path[i])*.2 for p in grow(rings[i], path[i])]
                add_ring_quad('c', a_, b_, chain[i], chain[i+1])
    # the plug on the back: a flat dark disc with a raised rim (rigid on the root bone)
    for (r0, r1, z0, z1) in ((.17, .17, -.03, .05), (.17, .1, .05, .11)):
        ra = [np.array([r0*math.cos(2*math.pi*k/12), r0*math.sin(2*math.pi*k/12), z0]) for k in range(12)]; rb = [np.array([r1*math.cos(2*math.pi*k/12), r1*math.sin(2*math.pi*k/12), z1]) for k in range(12)]
        for k in range(12):
            k2 = (k+1) % 12; q = [ra[k], ra[k2], rb[k2], rb[k]]; nn = np.cross(q[1]-q[0], q[3]-q[0]); nn = nn/(np.linalg.norm(nn)+1e-9)
            if np.dot(nn, np.array([q[0][0], q[0][1], 0])) < 0: q = q[::-1]; nn = -nn
            b = len(pos['k'])
            for p in q: pos['k'].append(p); nrm['k'].append(nn); jnt['k'].append(0); wgt['k'].append(1.0)
            idx['k'] += [b, b+1, b+2, b, b+2, b+3]
    return dict(pos=pos, nrm=nrm, jnt=jnt, wgt=wgt, idx=idx, parent=parent, world=world, names=names, chains=chains)
def qmul(a, b): return np.array([a[3]*b[0]+a[0]*b[3]+a[1]*b[2]-a[2]*b[1], a[3]*b[1]-a[0]*b[2]+a[1]*b[3]+a[2]*b[0], a[3]*b[2]+a[0]*b[1]-a[1]*b[0]+a[2]*b[3], a[3]*b[3]-a[0]*b[0]-a[1]*b[1]-a[2]*b[2]])
def qaxis(ax, ang): s = math.sin(ang/2); return np.array([ax[0]*s, ax[1]*s, ax[2]*s, math.cos(ang/2)])
def clip(M, name, period, amp, speed, steps=32):
    times = np.linspace(0, period, steps+1).astype(np.float32); chans = []
    for t, chain in enumerate(M['chains']):
        for i, j in enumerate(chain):
            if i == 0: continue
            u = i/(NB-1.0); A = amp*(.25+.9*u); rots = []
            for s in times:
                ph = 2*math.pi*s/period*speed-i*.55+t*1.3; q = qmul(qaxis((1, 0, 0), A*math.sin(ph)), qaxis((0, 0, 1), A*.8*math.sin(ph*1.0+1.7+t)))
                rots.append(q/np.linalg.norm(q))
            rots[-1] = rots[0]; chans.append((j, np.array(rots, np.float32)))
    return dict(name=name, times=times, chans=chans)
def write(n, path):
    M = build(n); bin_ = bytearray(); views = []; accs = []
    def add(arr, target=None, mm=False):
        while len(bin_) % 4: bin_.append(0)
        data = arr.tobytes(); views.append({'buffer': 0, 'byteOffset': len(bin_), 'byteLength': len(data), **({'target': target} if target else {})}); bin_.extend(data)
        typ = {1: 'SCALAR', 2: 'VEC2', 3: 'VEC3', 4: 'VEC4', 16: 'MAT4'}[arr.shape[1] if arr.ndim > 1 else 1]; ct = {np.dtype('float32'): 5126, np.dtype('uint16'): 5123, np.dtype('uint32'): 5125}[arr.dtype]
        a = {'bufferView': len(views)-1, 'componentType': ct, 'count': len(arr), 'type': typ}
        if mm: a['min'] = [float(x) for x in arr.min(0)]; a['max'] = [float(x) for x in arr.max(0)]
        accs.append(a); return len(accs)-1
    nj = len(M['world']); ibm = np.zeros((nj, 16), np.float32)
    for j in range(nj): m = np.eye(4, dtype=np.float32); m[:3, 3] = -M['world'][j]; ibm[j] = m.T.reshape(-1)           # inverse bind = translate(-p) (column-major)
    prims = []; mats = [{'name': 'kagune', 'pbrMetallicRoughness': {'baseColorFactor': [.015, .015, .02, 1], 'metallicFactor': 0.0, 'roughnessFactor': .5}, 'emissiveFactor': [.03, .03, .05], 'extensions': {'KHR_materials_emissive_strength': {'emissiveStrength': 1.0}}},
                        {'name': 'crack', 'pbrMetallicRoughness': {'baseColorFactor': [0, 0, 0, 1], 'metallicFactor': 0.0, 'roughnessFactor': .5}, 'emissiveFactor': [1, 1, 1], 'extensions': {'KHR_materials_emissive_strength': {'emissiveStrength': 2.0}}}]
    for mi, key in enumerate(('k', 'c')):
        P = np.array(M['pos'][key], np.float32); N = np.array(M['nrm'][key], np.float32); J = np.zeros((len(P), 4), np.uint16); J[:, 0] = np.array(M['jnt'][key], np.uint16)
        W = np.zeros((len(P), 4), np.float32); W[:, 0] = 1.0; I = np.array(M['idx'][key], np.uint32).reshape(-1, 1); uv = np.zeros((len(P), 2), np.float32)
        prims.append({'attributes': {'POSITION': add(P, 34962, True), 'NORMAL': add(N, 34962), 'TEXCOORD_0': add(uv, 34962), 'JOINTS_0': add(J, 34962), 'WEIGHTS_0': add(W, 34962)}, 'indices': add(I, 34963), 'material': mi})
    a_ibm = add(ibm.reshape(nj, 16)); nodes = []
    for j in range(nj):
        tr = M['world'][j]-(M['world'][M['parent'][j]] if M['parent'][j] >= 0 else np.zeros(3)); nd = {'name': M['names'][j], 'translation': [float(x) for x in tr]}
        ch = [c for c in range(nj) if M['parent'][c] == j]
        if ch: nd['children'] = [2+c for c in ch]
        nodes.append(nd)
    nodes = [{'name': 'KaguneMesh', 'mesh': 0, 'skin': 0}, {'name': 'KaguneRig', 'children': [2]}]+nodes             # node 0 mesh, 1 rig holder, 2.. joints (joint j = node 2+j)
    nodes[1]['children'] = [2]; nodes[0].pop('children', None)
    anims = []
    for c in (clip(M, 'Sway', 3.2, .075, 1.0), clip(M, 'Flare', 1.4, .16, 1.0)):
        samplers = []; channels = []; tin = add(c['times'])
        for j, rots in c['chans']: samplers.append({'input': tin, 'output': add(rots), 'interpolation': 'LINEAR'}); channels.append({'sampler': len(samplers)-1, 'target': {'node': 2+j, 'path': 'rotation'}})
        anims.append({'name': c['name'], 'samplers': samplers, 'channels': channels})
    g = {'asset': {'version': '2.0', 'generator': 'nexus gen_kagune_skinned.py'}, 'extensionsUsed': ['KHR_materials_emissive_strength'], 'scene': 0, 'scenes': [{'nodes': [0, 1]}], 'nodes': nodes, 'meshes': [{'name': 'Kagune', 'primitives': prims}],
         'skins': [{'inverseBindMatrices': a_ibm, 'joints': [2+j for j in range(nj)], 'skeleton': 2, 'name': 'KaguneSkin'}], 'materials': mats, 'animations': anims, 'accessors': accs, 'bufferViews': views, 'buffers': [{'byteLength': len(bin_)}]}
    js = json.dumps(g, separators=(',', ':')).encode(); js += b' '*((4-len(js) % 4) % 4)
    while len(bin_) % 4: bin_.append(0)
    with open(path, 'wb') as f: f.write(struct.pack('<III', 0x46546C67, 2, 12+8+len(js)+8+len(bin_))); f.write(struct.pack('<II', len(js), 0x4E4F534A)); f.write(js); f.write(struct.pack('<II', len(bin_), 0x004E4942)); f.write(bytes(bin_))
    print('wrote', path, os.path.getsize(path)//1024, 'KB', nj, 'joints')
write(3, OUT+'fx_ken1.glb'); write(4, OUT+'fx_ken2.glb')
