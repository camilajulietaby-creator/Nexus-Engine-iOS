"""Bicycle geometry (original design) shared by veh_bici and prop_ecobici, plus the ecobici station and the choripan cart."""
from kit import *
WR = .34                                                                                      # wheel radius

def wheel(m, mesh='main', xf=None, cell_rim='steel', tyre='rubber', light=False):
    base = xf if xf is not None else np.eye(4); ax = RZ(90)
    m.put(torus(WR - .035, .035, 12 if light else 16, 4 if light else 6), tyre, base @ ax, mesh=mesh)
    if not light: m.put(torus(WR - .07, .007, 16, 4), cell_rim, base @ ax, mesh=mesh)
    m.put(cyl(.03, .03, .1, 6 if light else 8), cell_rim, base @ T(-.05, 0, 0) @ ax, mesh=mesh)
    for a in ((0, 90) if light else (0, 60, 120)):
        m.put(box(.006, .6, .006), cell_rim, base @ RX(a + (45 if light else 0)), mesh=mesh)

def bike(m, kind='courier', pos=(0, 0, 0), ry=0.0, color='paint_orange', wheel_nodes=None, light=False):
    """facing +Z, wheels on the ground (y=0). wheel_nodes=(front_name, rear_name) creates separate rotating wheel nodes instead of merging."""
    X = T(*pos) @ RY(ry); F = lambda p: X[:3, :3] @ np.asarray(p, float) + X[:3, 3]
    BB, SC, HT, HB, RA, FA = (0, .30, -.02), (0, .80, -.2), (0, .85, .38), (0, .74, .41), (0, WR, -.5), (0, WR, .52)
    fr = lambda a, b, r=.016: m.put(tube([a, b], r, 4 if light else 6, True), color, X)
    fr(BB, SC); fr(SC, HT, .015); fr(BB, HB, .02); fr(SC, RA, .011); fr(BB, RA, .011); fr(HB, HT, .02)
    for s in (-1, 1):
        m.put(tube([(s * .035, .74, .41), (s * .035, WR, .52)], .011, 6, True), 'steel', X); m.put(tube([(s * .032, .8, -.2), (s * .032, WR, -.5)], .008, 5, True), color, X)
        m.put(tube([(s * .035, .3, -.02), (s * .032, WR, -.5)], .008, 5, True), color, X)
    m.put(tube([SC, (0, .96, -.22)], .012, 6, True), 'steel', X)
    m.put(tube([(0, .86, .38), (0, .98, .36), ], .011, 6, True), 'steel', X); m.put(tube([(-.28, .99, .35), (.28, .99, .35)], .01, 6, True), 'steel', X)
    for s in (-1, 1): m.put(cyl(.016, .016, .1, 6), 'rubber', X @ T(s * .28, .99, .35) @ RZ(90 * s) @ T(0, .0, 0))
    sp(m, 'leather', .06, (0, .985, -.24), (1.0, .42, 2.3)) if False else m.put(sphere(.07, 8, 5), 'leather', X @ T(0, .99, -.22) @ S(.9, .45, 2.1))
    for s in (-1, 1):                                                                                       # cranks + pedals
        m.put(tube([(s * .05, .3, -.02), (s * .07, .17 if s > 0 else .43, -.02)], .008, 5, True), 'steel', X); m.put(box(.1, .015, .06), 'rubber', X @ T(s * .11, .17 if s > 0 else .43, -.02))
    m.put(torus(.07, .008, 10, 4), 'steel', X @ T(0, .3, -.02) @ RZ(90))                                    # chain ring
    m.put(box(.05, .035, .04), 'head_e', X @ T(0, .93, .45))                                                # front lamp
    m.put(box(.02, .025, .02), 'tail_e', X @ T(0, .83, -.52))                                               # tail lamp
    m.put(box(.1, .015, .62), color, X @ T(0, .46, .52) @ T(0, .0, 0) @ RX(0) @ T(0, 0, .0)) if False else None
    if kind == 'courier':
        m.put(box(.16, .012, .3), 'steel', X @ T(0, .66, -.5)); bx_ = lambda s, p, c: m.put(box(*s), c, X @ T(*p))
        bx_((.34, .3, .34), (0, .83, -.52), 'bag_yellow'); bx_((.36, .02, .36), (0, .99, -.52), 'paint_orange'); bx_((.34, .03, .35), (0, .70, -.52), 'paint_black')
        for s in (-1, 1): m.put(tube([(s * .06, .66, -.5), (s * .06, .38, -.5)], .006, 4, True), 'steel', X)
        m.put(box(.26, .13, .12), 'paint_black', X @ T(0, 1.07, .38))
        for s in (-1, 1): m.put(box(.01, .06, .3), 'paint_black', X @ T(s * .09, .56, -.5))
    else:                                                                                                    # share bike: front basket, fenders, chain guard, thick seat post
        m.put(box(.3, .02, .26), 'steel', X @ T(0, .78, .5))
        for sx in (-.15, .15): m.put(box(.015, .16, .26), 'steel', X @ T(sx, .86, .5))
        m.put(box(.3, .16, .015), 'steel', X @ T(0, .86, .63)); m.put(box(.3, .16, .015), 'steel', X @ T(0, .86, .37))
        for s in (-1, 1): m.put(torus(.34, .004, 14, 3), color, X @ T(s * .045, WR, .52) @ RZ(90) @ S(1, 1, 1)) if False else None
        m.put(box(.02, .01, .3), 'steel', X @ T(0, .66, -.5)); m.put(box(.015, .2, .1), color, X @ T(0, .64, -.4) @ RX(-10))
    for nm, wp in zip(wheel_nodes or (None, None), (FA, RA)):
        pass
    if wheel_nodes:
        wheel(m, 'wheel', None); m.node(wheel_nodes[0], 'wheel', FA); m.node(wheel_nodes[1], 'wheel', RA)
    else:
        wheel(m, 'main', X @ T(*FA), light=light); wheel(m, 'main', X @ T(*RA), light=light)

def veh_bici():
    m = Mesh('veh_bici'); bike(m, 'courier', color='paint_orange', wheel_nodes=('wheel_f', 'wheel_r')); return m

def ecobici():
    m = Mesh('prop_ecobici'); n = 6; pitch = 1.1; L = n * pitch + 1.2; xs = [-L / 2 + .6 + pitch / 2 + i * pitch for i in range(n)]
    bx(m, 'concrete', (L, .05, 2.6), (0, .025, 0)); bx(m, 'paint_grey', (L - .2, .012, .1), (0, .056, .3))
    for i, x in enumerate(xs):                                                                               # docking posts
        bx(m, 'paint_teal', (.14, .8, .16), (x - pitch / 2 + .1 if False else x, .45, 1.05)); bx(m, 'paint_cream', (.1, .08, .17), (x, .78, 1.05)); bx(m, 'iron_dark', (.06, .1, .14), (x, .56, 1.1)); bx(m, 'cyan_e', (.04, .03, .03), (x, .7, 1.14))
    for i, x in enumerate(xs[:5]): bike(m, 'share', (x, .05, .1), ry=0, color='paint_teal', light=True)
    bx(m, 'paint_navy', (.8, 1.9, .3), (-L / 2 + .15, 1.0, 1.0)); bx(m, 'glass', (.62, .7, .02), (-L / 2 + .15, 1.55, 1.16)); bx(m, 'cyan_e', (.5, .05, .02), (-L / 2 + .15, 1.12, 1.16))   # info totem, blank screen
    bx(m, 'paint_teal', (.9, .12, .4), (-L / 2 + .15, 2.0, 1.0)); bx(m, 'solar' if False else 'paint_navy', (.86, .03, .6), (-L / 2 + .15, 2.1, 1.0), RX(-15))
    return m

def carrito():
    m = Mesh('prop_carrito_choripan'); W, D = 1.8, .85
    bx(m, 'paint_red', (W, .75, D), (0, .72, 0)); bx(m, 'steel', (W + .06, .05, D + .06), (0, 1.12, 0)); bx(m, 'paint_cream', (W - .1, .12, .02), (0, .85, D / 2 + .005))
    bx(m, 'steel', (.6, .22, D - .1), (-.5, 1.26, 0), None)                                                    # cooler box
    bx(m, 'paint_cream', (.62, .04, D - .08), (-.5, 1.39, 0))
    # grill: coal bed + bars + sausages
    bx(m, 'iron_dark', (.9, .22, D - .15), (.35, 1.25, 0)); bx(m, 'coal_e', (.82, .02, D - .27), (.35, 1.355, 0))
    for k in range(9): m.put(tube([(.35 - .4 + k * .1, 1.385, -D / 2 + .16), (.35 - .4 + k * .1, 1.385, D / 2 - .16)], .006, 4, True), 'steel')
    for k in range(5): cy(m, 'sausage', .028, .028, .3, (.12 + k * .13, 1.42, -.15 + .08 * (k % 2)), 8, rot=RX(90) @ RZ(0))
    cy(m, 'paint_blue', .09, .09, .3, (.65, 1.14, -.1), 10)                                                    # gas tank at counter
    for k, c in enumerate(('paint_red', 'paint_yellow', 'paint_green')): cy(m, c, .03, .02, .17, (-.15 + k * .08, 1.4, .25), 8); cy(m, 'paint_white', .01, .01, .03, (-.15 + k * .08, 1.57, .25), 6)
    # wheels + legs + handle
    for s in (-1, 1): m.put(torus(.24, .06, 14, 6), 'rubber', T(s * (W / 2 + .03), .3, 0) @ RZ(90)); m.put(cyl(.11, .11, .06, 10), 'steel', T(s * (W / 2 + .06) - .03, .3, 0) @ RZ(90))
    tb(m, 'steel', [(-W / 2 - .06, .3, 0), (W / 2 + .06, .3, 0)], .02, 6)
    for s in (-1, 1): bx(m, 'steel', (.05, .35, .05), (s * (W / 2 - .1), .2, D / 2 - .1)); bx(m, 'steel', (.05, .35, .05), (s * (W / 2 - .1), .2, -D / 2 + .1))
    tb(m, 'steel', [(-W / 2 - .02, .9, .0), (-W / 2 - .42, 1.0, 0), (-W / 2 - .5, 1.05, 0)], .018, 6)
    # canopy: 4 poles + striped awning (sloped) with valance
    for sx in (-1, 1):
        for sz in (-1, 1): cy(m, 'steel', .022, .022, 1.15, (sx * (W / 2 - .08), 1.14, sz * (D / 2 - .08)), 8)
    xf = T(0, 2.38, 0) @ RX(-8); m.put(box(W + .5, .04, D + .5), 'awning', xf)
    xf2 = T(0, 2.3, D / 2 + .22) @ RX(-8); m.put(box(W + .5, .12, .03), 'awning', xf2)
    bx(m, 'paint_cream', (W - .1, .07, .02), (0, 2.12, -D / 2 + .08))                                          # blank menu board
    m.put(box(.7, .3, .02), 'paint_black', T(.35, 1.9, -D / 2 + .09))
    return m

def build(): return [veh_bici(), ecobici(), carrito()]
if __name__ == '__main__':
    for mm in build(): save(mm, mm.name)
