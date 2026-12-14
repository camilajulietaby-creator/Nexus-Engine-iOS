"""Vehicles: colectivo (bus), three cars (sedan / hatchback / taxi), bote (rowboat).  Front = +Z, right side = -X, origin on the ground between the wheels.
   Wheels are separate nodes (wheel_fl, wheel_fr, wheel_rl, wheel_rr) sharing one mesh 'wheel' (axle along X, spins about X)."""
from kit import *

def wheel_mesh(m, r, w, seg=12):
    hw = w / 2
    m.put(lathe([(0, -hw), (r * .72, -hw), (r, -hw * .72), (r, hw * .72), (r * .72, hw), (0, hw)], seg, False), 'rubber', RZ(90), mesh='wheel')
    for s in (-1, 1): m.put(lathe([(r * .62, 0), (0, 0)], seg, False), 'steel', T(s * (hw + .004), 0, 0) @ RZ(-90 * s), mesh='wheel')
    m.put(cyl(r * .1, r * .1, w + .05, 6), 'iron_dark', T(-(w + .05) / 2, 0, 0) @ RZ(-90), mesh='wheel')

def _interp(xs, ys, z): return float(np.interp(z, xs[::-1], ys[::-1]))                      # xs descending

def car(name, kind):
    m = Mesh(name)
    if kind == 'hatch':
        zs = [1.95, 1.9, 1.5, .9, -.9, -1.75, -1.92, -1.95]; yt = [.5, .62, .76, .82, .88, .92, .9, .72]; hw = [.72, .82, .86, .88, .88, .88, .84, .74]; yb = [.42, .3, .27, .27, .27, .27, .3, .4]
        gz = [.85, .25, -1.2, -1.78]; roof = 1.46; wb = (1.2, -1.2); paint = 'car_red'
    else:
        zs = [2.25, 2.18, 1.75, 1.0, -1.0, -1.8, -2.18, -2.25]; yt = [.52, .66, .8, .86, .9, .92, .82, .64]; hw = [.7, .82, .88, .9, .9, .9, .84, .72]; yb = [.4, .3, .26, .26, .26, .26, .3, .4]
        gz = [.95, .3, -.85, -1.5]; roof = 1.42; wb = (1.4, -1.3); paint = 'car_teal' if kind == 'sedan' else 'paint_black'
    taxi = kind == 'taxi'; upper = 'taxi_yellow' if taxi else paint
    rings = []
    for z, t, w, b in zip(zs, yt, hw, yb):
        rings.append([(-.9 * w, b, z), (.9 * w, b, z), (w, b + .1, z), (w, t - .12, z), (.92 * w, t, z), (-.92 * w, t, z), (-w, t - .12, z), (-w, b + .1, z)])
    low = ['rubber', paint, paint, upper, upper, upper, paint, paint]; m.loft(rings, lambda s, k: low[k])
    for ring, sgn in ((rings[0], 1), (rings[-1], -1)): m.put(polyfan(ring, n=(0, 0, sgn)), paint)
    # greenhouse
    belt = [_interp(zs, yt, z) - .0 for z in gz]; wbm, wtm = .8 * _interp(zs, hw, gz[1]), .66 * _interp(zs, hw, gz[1]); gr = []
    tops = [belt[0] + .03, roof, roof, belt[3] + .03]
    for z, b0, t0 in zip(gz, belt, tops): gr.append([(-wbm, b0 - .05, z), (wbm, b0 - .05, z), (wtm, t0, z), (-wtm, t0, z)])
    def gcell(s, k):
        if k == 0: return paint
        if k == 2: return 'glass' if s in (0, 2) else ('taxi_yellow' if taxi else paint)
        return 'glass'
    m.loft(gr, gcell, closed=True)
    m.put(polyfan(gr[0], n=(0, 0, 1)), 'glass'); m.put(polyfan(gr[3], n=(0, 0, -1)), 'glass')
    for s in (-1, 1):
        zc = (gz[1] + gz[2]) / 2 + .35; x = s * (wbm + wtm) / 2 + s * .005; bx(m, upper, (.045, roof - belt[1] + .02, .1), (x, (belt[1] + roof) / 2, zc))       # B pillar
        bx(m, paint, (.1, .1, .06), (s * (hw[3] + .08), roof * .72, gz[0] - .15))                                                                          # mirrors
    # lights, plates, bumpers, grille
    zf, zr = zs[0], zs[-1]
    for s in (-1, 1):
        bx(m, 'head_e', (.32, .1, .06), (s * .55, yt[1] - .1, zf - .03)); bx(m, 'tail_e', (.36, .1, .06), (s * .58, yt[-2] - .12, zr + .03))
        bx(m, 'amber_e', (.1, .05, .06), (s * .78, yt[1] - .1, zf - .04))
    bx(m, 'iron_dark', (.7, .12, .05), (0, yt[1] - .14, zf - .02)); bx(m, 'paint_black', (1.5, .14, .12), (0, .42, zf - .02)); bx(m, 'paint_black', (1.5, .14, .12), (0, .42, zr + .02))
    bx(m, 'plate', (.4, .11, .02), (0, .52, zf + .04)); bx(m, 'plate', (.4, .11, .02), (0, .56, zr - .05))
    for s in (-1, 1): bx(m, 'paint_black', (.03, .02, .16), (s * (hw[3] + .01), belt[1] - .1, .25))                                                         # door handles
    if taxi:
        for s in (-1, 1): bx(m, 'checker', (.012, .1, 2.4), (s * (hw[3] + .004), .6, -.1))
        bx(m, 'paint_black', (.5, .1, .22), (0, roof + .05, -.35)); bx(m, 'head_e', (.46, .1, .005), (0, roof + .05, -.24)); bx(m, 'head_e', (.46, .1, .005), (0, roof + .05, -.46))   # blank roof light
    # wheels
    r, w = .32, .22; wheel_mesh(m, r, w)
    for nm, (x, z) in dict(wheel_fl=(.76, wb[0]), wheel_fr=(-.76, wb[0]), wheel_rl=(.76, wb[1]), wheel_rr=(-.76, wb[1])).items(): m.node(nm, 'wheel', (x, r, z))
    return m

def bus():
    m = Mesh('veh_colectivo'); zs = [6.0, 5.9, 5.55, 5.0, -5.0, -5.55, -5.9, -6.0]; f = [.9, .96, .99, 1, 1, .99, .96, .9]; X = 1.25
    base = [(-1.15, .4), (1.15, .4), (X, .5), (X, 1.05), (X, 1.2), (X, 2.55), (1.15, 2.95), (.9, 3.08), (-.9, 3.08), (-1.15, 2.95), (-X, 2.55), (-X, 1.2), (-X, 1.05), (-X, .5)]
    cells = ['rubber', 'bus_blue', 'bus_blue', 'paint_yellow', 'glass', 'bus_white', 'bus_white', 'bus_white', 'bus_white', 'bus_white', 'glass', 'paint_yellow', 'bus_blue', 'bus_blue']
    cells = [cells[0], cells[1], cells[2], cells[3], cells[4], cells[5], cells[6], cells[7], cells[8], cells[9], cells[10], cells[11], cells[12], cells[13]]
    rings = [[(x * s, 1.75 + (y - 1.75) * s, z) for x, y in base] for z, s in zip(zs, f)]
    m.loft(rings, lambda st, k: cells[k]); m.put(polyfan(rings[0], n=(0, 0, 1)), 'bus_white'); m.put(polyfan(rings[-1], n=(0, 0, -1)), 'bus_white')
    zf, zr = 6.0, -6.0
    bx(m, 'glass', (2.0, 1.25, .05), (0, 2.0, zf + .0)); bx(m, 'paint_black', (2.1, .05, .06), (0, 1.38, zf + .01)); bx(m, 'amber_e', (1.5, .2, .05), (0, 2.78, zf - .0))
    bx(m, 'paint_black', (2.3, .32, .16), (0, .55, zf + .0)); bx(m, 'iron_dark', (1.0, .3, .04), (0, .95, zf + .0)); bx(m, 'plate', (.5, .12, .02), (0, .55, zf + .09))
    for s in (-1, 1): bx(m, 'head_e', (.34, .2, .05), (s * .85, .98, zf + .0)); bx(m, 'amber_e', (.16, .1, .05), (s * 1.0, 1.32, zf + .0)); bx(m, 'tail_e', (.22, .5, .05), (s * 1.0, 1.35, zr - .0))
    bx(m, 'glass', (1.6, .9, .05), (0, 2.1, zr - .0)); bx(m, 'paint_black', (2.3, .32, .16), (0, .55, zr - .0)); bx(m, 'plate', (.5, .12, .02), (0, .65, zr - .09))
    for k in range(7):                                                                                              # window pillars (both sides)
        for s in (-1, 1): bx(m, 'bus_white', (.05, 1.35, .12), (s * (X + .01), 1.88, -4.6 + k * 1.55))
    for z, h in ((4.55, 1.1), (-.4, 1.1)):                                                                          # right-hand doors (-X)
        bx(m, 'glass_light', (.04, 1.95, 1.1), (-X - .01, 1.5, z)); bx(m, 'paint_black', (.045, .06, 1.15), (-X - .01, 2.5, z)); bx(m, 'paint_black', (.045, 1.95, .04), (-X - .012, 1.5, z))
    for z in (3.9, -3.3):
        for s in (-1, 1): bx(m, 'rubber', (.03, 1.0, 1.25), (s * (X + .005), .55, z))                                   # wheel arch shadow
    bx(m, 'steel', (1.5, .2, 2.4), (0, 3.18, -2.2)); bx(m, 'steel', (1.0, .14, 1.0), (0, 3.15, 1.2))
    for s in (-1, 1): tb(m, 'iron_dark', [(s * 1.2, 2.2, 5.85), (s * 1.55, 2.2, 5.95), (s * 1.6, 2.7, 5.95)], .02, 5); bx(m, 'iron_dark', (.1, .4, .05), (s * 1.62, 2.45, 5.95))
    r, w = .52, .3; wheel_mesh(m, r, w, 14)
    for nm, (x, z) in dict(wheel_fl=(1.12, 3.9), wheel_fr=(-1.12, 3.9), wheel_rl=(1.12, -3.3), wheel_rr=(-1.12, -3.3)).items(): m.node(nm, 'wheel', (x, r, z))
    return m

def bote():
    m = Mesh('veh_bote'); zs = [-1.8, -1.5, -.8, 0, .8, 1.4, 1.8]; b = [.55, .62, .72, .74, .62, .36, .0]; yg = [.62, .6, .55, .52, .55, .66, .84]; yk = [.2, .1, 0, 0, .04, .14, .3]
    def ring(i, off):
        bb = b[i] - off; k = yk[i] + off; g = yg[i]; q = lambda t: k + t * (g - k)
        return [(-bb, g, zs[i]), (-.93 * bb, q(.45), zs[i]), (-.65 * bb, q(.12), zs[i]), (0, k, zs[i]), (.65 * bb, q(.12), zs[i]), (.93 * bb, q(.45), zs[i]), (bb, g, zs[i])]
    outer = [ring(i, 0) for i in range(len(zs))]; inner = [ring(i, .045) for i in range(len(zs))]; oc = ['hull_blue', 'hull_white', 'hull_red', 'hull_red', 'hull_white', 'hull_blue']
    m.loft(outer, lambda s, k: oc[k], closed=False, outward=True); m.loft(inner, lambda s, k: 'plank', closed=False, outward=False)
    for i in range(len(zs) - 1):
        for e in (0, 6):
            p = [outer[i][e], outer[i + 1][e], inner[i + 1][e], inner[i][e]]; m.put(quad(*p, n=(0, 1, 0)), 'wood_dark')
    m.put(polyfan(outer[0], n=(0, 0, -1)), 'hull_blue'); m.put(polyfan(inner[0], n=(0, 0, 1)), 'plank')
    for z in (-.9, 0, .85): bx(m, 'wood', (2 * (b[min(range(len(zs)), key=lambda i: abs(zs[i] - z))]) - .12, .035, .26), (0, .34, z))                    # thwarts
    bx(m, 'plank', (.7, .02, 2.0), (0, .07, -.1))
    for s in (-1, 1):                                                                                                # stowed oars
        tb(m, 'wood', [(s * .26, .4, -1.2), (s * .26, .4, .7)], .018, 6, True); bx(m, 'wood', (.14, .02, .5), (s * .26, .4, .95))
    cy(m, 'steel', .02, .02, .22, (0, .74, 1.55), 6); sp(m, 'amber_e', .05, (0, .99, 1.55), seg=8, rings=4)           # bow lamp
    bx(m, 'paint_grey', (.26, .4, .2), (0, .72, -1.9)); tb(m, 'paint_grey', [(0, .55, -1.92), (0, .12, -1.95)], .03, 6, True); bx(m, 'paint_black', (.3, .08, .24), (0, .94, -1.9))
    return m

def build(): return [bus(), car('veh_auto_a', 'sedan'), car('veh_auto_b', 'hatch'), car('veh_auto_c', 'taxi'), bote()]
if __name__ == '__main__':
    for mm in build(): save(mm, mm.name)
