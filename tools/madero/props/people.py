"""Four stylised pedestrians for Puerto Madero.  They REUSE the existing rigged blocky character generator (tools/char/gen_blocky.py): same Mixamo skeleton
   (copied from assets/models/Ixa.glb) and the same rigid per-bone skinning, so every clip of assets/animations/Mixamo_Library.glb / NX_Pack1.glb (Idle, Walk, Run, ...)
   retargets by bone name without changes.  Variation = colours, hair, skin tone and extra rigidly-skinned clothing pieces (cap, skirt, shorts, backpack, shoulder bag, briefcase).
   Output: assets/models/madero/npc_peaton_{a,b,c,d}.glb (own embedded 32 px textures, ~90 KB each).  Facing +Z like all engine characters."""
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.abspath(os.path.join(HERE, '..', '..', 'char')))
import numpy as np
import gen_blocky as gb
from mlib import MODELS

C = gb.C
def c255(c): return tuple(int(x * 255) for x in c)

def _extra(m, key, col, seed=1):
    if key not in m.prims: m.mat(key, (1, 1, 1), key + '.png'); m.png[key + '.png'] = gb.shaded_png(c255(col), 32, 32, edge=.12, seed=seed)
def _box(m, key, col, center, size, joint, yax=(0, 1, 0)):
    _extra(m, key, col); gb.obox(m, center, yax, size, gb.JIDX[joint], {'*': key})

def person(name, var, extras):
    mode = var.get('legs', 'full'); orig = gb.limb
    def limb2(m, a, b, w, d, joint, key, overlap=.01):
        if key == 'pants' and mode != 'full':
            if joint.endswith('UpLeg'):
                if mode == 'all_skin': key = 'skin'
            elif joint.endswith('Leg'): key = 'skin'
        orig(m, a, b, w, d, joint, key, overlap)
    gb.limb = limb2
    try: m = gb.build(var)
    finally: gb.limb = orig
    extras(m); gb.write(m, os.path.join(MODELS, name + '.glb'))
    sz = os.path.getsize(os.path.join(MODELS, name + '.glb')); tris = sum(len(p['i']) // 3 for p in m.prims.values()); print('%-26s %6.1f KB %5d tris (rigged, Mixamo skeleton)' % (name, sz / 1024, tris)); return m

def build():
    P = gb.P; head = P('Head'); hc = head + np.array([0, .125, 0]); hip = P('Hips'); sp = P('Spine2')
    def cap(m):
        _box(m, 'cap', C(40, 90, 170), hc + np.array([0, .17, -.01]), (.36, .09, .37), 'Head'); _box(m, 'cap', C(40, 90, 170), hc + np.array([0, .14, .25]), (.3, .025, .2), 'Head')
    def bag(m):
        s = 1 if P('LeftUpLeg')[0] > 0 else -1
        _box(m, 'bag', C(150, 60, 70), (s * .3, hip[1] - .02, hip[2] + .02), (.1, .22, .26), 'Hips'); _box(m, 'bagstrap', C(100, 40, 50), (s * .06, sp[1] - .05, hip[2] + .14), (.04, .6, .03), 'Spine2', (s * .5, 1, 0))
    def backpack(m):
        _box(m, 'pack', C(40, 140, 80), (0, sp[1] - .03, hip[2] - .22), (.36, .46, .2), 'Spine2')
        for s in (-1, 1): _box(m, 'packstrap', C(30, 100, 60), (s * .13, sp[1] + .02, hip[2] + .14), (.05, .4, .03), 'Spine2')
    def briefcase(m):
        h = P('RightHand'); _box(m, 'case', C(92, 60, 40), h + np.array([0, -.19, 0]), (.07, .26, .36), 'RightHand')
    def skirt(m):
        _box(m, 'skirt', C(232, 130, 50), (0, hip[1] - .13, hip[2]), (.5, .34, .31), 'Hips')
    out = []
    out.append(person('npc_peaton_a', dict(skin=C(236, 190, 150), shirt=C(30, 140, 150), sleeve=C(30, 140, 150), pants=C(196, 176, 130), shoes=C(240, 240, 240), hair=C(40, 28, 22), face='civil', torso='civil', hair_style='short', forearm='skin'), cap))
    out.append(person('npc_peaton_b', dict(skin=C(206, 150, 112), shirt=C(246, 242, 232), sleeve=C(246, 242, 232), pants=C(60, 60, 80), shoes=C(130, 70, 60), hair=C(28, 18, 16), face='civil', torso='civil', hair_style='long', forearm='skin', legs='all_skin'), lambda m: (skirt(m), bag(m))))
    out.append(person('npc_peaton_c', dict(skin=C(244, 212, 182), shirt=C(214, 64, 52), sleeve=C(214, 64, 52), pants=C(60, 90, 150), shoes=C(50, 50, 56), hair=C(196, 150, 70), face='civil', torso='civil', hair_style='tuft', forearm='skin', legs='lower_skin'), backpack))
    out.append(person('npc_peaton_d', dict(skin=C(160, 112, 82), shirt=C(70, 74, 90), sleeve=C(70, 74, 90), pants=C(40, 42, 54), shoes=C(24, 24, 28), hair=C(150, 150, 154), face='civil', torso='civil', hair_style='short', forearm='skin'), briefcase))
    return out
if __name__ == '__main__': build()
