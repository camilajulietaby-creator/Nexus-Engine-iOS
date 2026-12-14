"""Street furniture: farol, banco, bolardo, cesto, cartel_calle, kiosco."""
from kit import *

def farol():
    m = Mesh('prop_farol'); m.emissive = 3.0
    lt(m, 'iron_green', [(0, 0), (.24, 0), (.24, .06), (.19, .1), (.17, .16), (.13, .3), (.1, .5), (.075, .62)], seg=10, smooth=False)
    tr(m, 'brass', .085, .018, (0, .52, 0)); tr(m, 'brass', .07, .016, (0, 1.4, 0))
    lt(m, 'iron_green', [(.075, .6), (.058, 1.0), (.052, 2.6), (.046, 3.9)], seg=10)
    lt(m, 'iron_green', [(.046, 3.85), (.11, 3.93), (.11, 4.02), (.15, 4.07), (.0, 4.07)], seg=10, smooth=False)
    # glass lantern (warm emissive) with frame and cap
    lt(m, 'lamp_e', [(.13, 4.07), (.18, 4.2), (.19, 4.5), (.13, 4.66)], seg=8, smooth=False)
    for k in range(8):
        a = k * 45 + 22.5; r = .2; bx(m, 'iron_green', (.016, .6, .016), (r * math.cos(math.radians(a)) * .93, 4.37, r * math.sin(math.radians(a)) * .93), rot_xyz(0, -a, 0) @ RX(0))
    lt(m, 'iron_green', [(.0, 4.62), (.26, 4.62), (.2, 4.7), (.05, 4.9), (0, 4.95)], seg=8, smooth=False)
    sp(m, 'brass', .035, (0, 5.0, 0)); cy(m, 'brass', .012, .012, .08, (0, 4.93, 0), 6)
    # two scrolled side arms with small globes
    for s in (-1, 1):
        pts = bezier((s * .03, 3.2, 0), (s * .3, 3.15, 0), (s * .42, 3.38, 0), (s * .42, 3.6, 0), 10); tb(m, 'iron_green', pts, .014, 6)
        sp(m, 'lamp_e', .085, (s * .42, 3.74, 0), seg=8, rings=5); cy(m, 'iron_green', .06, .04, .05, (s * .42, 3.6, 0), 8)
        cy(m, 'iron_green', .05, .09, .03, (s * .42, 3.82, 0), 8)
    return m

def banco():
    m = Mesh('prop_banco'); L = 1.8
    for s in (-1, 1):
        x = s * (L / 2 - .1)
        tb(m, 'iron_dark', bezier((x, 0, .22), (x, .3, .24), (x, .42, .2), (x, .46, .17), 8), .022, 6)                      # front leg
        tb(m, 'iron_dark', bezier((x, 0, -.3), (x, .3, -.26), (x, .6, -.24), (x, .86, -.2), 10), .022, 6)                   # rear leg rises into the back
        tb(m, 'iron_dark', [(x, .46, .2), (x, .46, -.25)], .02, 6)                                                            # seat rail
        tb(m, 'iron_dark', bezier((x, .66, -.22), (x, .66, 0), (x, .7, .15), (x, .62, .26), 8), .016, 6)                      # arm rest
        tb(m, 'iron_dark', [(x, .62, .26), (x, .46, .22)], .014, 5)
        bx(m, 'iron_dark', (.06, .02, .12), (x, .01, .22)); bx(m, 'iron_dark', (.06, .02, .12), (x, .01, -.3))
        tr(m, 'iron_dark', .05, .012, (x, .6, -.21), 10, 4, RY(90))
    for k in range(4): bx(m, 'wood', (L - .12, .035, .095), (0, .475, .19 - k * .12))                                         # seat slats
    for k in range(3): bx(m, 'wood', (L - .12, .12, .03), (0, .62 + k * .15, -.235 - k * .02), RX(-8))                      # back slats
    return m

def bolardo():
    m = Mesh('prop_bolardo')
    lt(m, 'paint_black', [(0, 0), (.27, 0), (.27, .05), (.2, .09), (.17, .16), (.16, .5)], seg=14, smooth=False)
    lt(m, 'iron_dark', [(.16, .5), (.2, .54), (.245, .6), (.25, .68), (.22, .74), (.12, .78), (0, .79)], seg=14, smooth=True)
    tr(m, 'paint_yellow', .205, .022, (0, .64, 0), 14, 5); tr(m, 'paint_yellow', .165, .02, (0, .27, 0), 14, 5)
    tr(m, 'steel', .09, .02, (0, .795, 0), 10, 4)
    return m

def cesto():
    m = Mesh('prop_cesto')
    cy(m, 'iron_green', .035, .035, .78, (0, 0, 0), 8); cy(m, 'iron_green', .15, .15, .025, (0, 0, 0), 12)
    bx(m, 'iron_green', (.05, .05, .2), (0, .72, -.1)); bx(m, 'iron_green', (.05, .05, .16), (0, .85, -.04), RX(0))
    m.put(lathe([(0, .78), (.17, .78), (.2, .84), (.215, 1.2), (.2, 1.22)], 14, False), 'paint_green', T(0, 0, 0))                    # outer shell, rim
    m.put(lathe([(.2, 1.22), (.185, 1.2), (.185, .86), (0, .86)], 14, False), 'paint_black', T(0, 0, 0))                                # dark inside
    m.put(lathe([(.2, 1.22), (.215, 1.2)], 14, False), 'paint_green', T(0, 0, 0))
    tr(m, 'steel', .205, .014, (0, 1.2, 0), 14, 4); tr(m, 'steel', .2, .012, (0, .95, 0), 14, 4)
    for k in range(10): bx(m, 'paint_black', (.025, .13, .01), (.21 * math.cos(k * .628), 1.06, .21 * math.sin(k * .628)), RY(-k * 36))   # vent slots
    return m

def _plate(m, w, h, pos, ry):
    xf = T(*pos) @ RY(ry); m.put(box(w, h, .02), 'steel', xf)
    for sgn in (1, -1):
        q = quad((-w / 2 + .012, -h / 2 + .012, sgn * .0105), (w / 2 - .012, -h / 2 + .012, sgn * .0105), (w / 2 - .012, h / 2 - .012, sgn * .0105), (-w / 2 + .012, h / 2 - .012, sgn * .0105), n=(0, 0, sgn))
        if sgn < 0: q = (q[0][[1, 0, 3, 2]], q[1], q[2], q[3])
        m.put(q, 'sign_blue', xf)
def cartel_calle():
    m = Mesh('prop_cartel_calle')
    cy(m, 'steel', .038, .034, 3.0, (0, 0, 0), 10); cy(m, 'steel', .06, .06, .04, (0, 0, 0), 10); sp(m, 'steel', .042, (0, 3.02, 0), seg=8, rings=4)
    _plate(m, .72, .2, (0, 2.78, .04), 0); _plate(m, .72, .2, (0, 2.5, -.04), 90)
    for y in (2.78, 2.5): tr(m, 'steel', .045, .008, (0, y, 0), 10, 4)
    return m

def kiosco():
    m = Mesh('prop_kiosco'); W, D, H = 2.2, 1.6, 2.4
    bx(m, 'concrete', (W + .1, .12, D + .1), (0, .06, 0))
    bx(m, 'paint_green', (.25, H - .12, D), (-W / 2 + .125, .12 + (H - .12) / 2, 0)); bx(m, 'paint_green', (.25, H - .12, D), (W / 2 - .125, .12 + (H - .12) / 2, 0))
    bx(m, 'paint_green', (W - .5, 1.0 - .12, .1), (0, .12 + .44, D / 2 - .05)); bx(m, 'paint_green', (W - .5, .4, .1), (0, H - .2, D / 2 - .05))
    bx(m, 'paint_green', (W, H - .12, .06), (0, .12 + (H - .12) / 2, -D / 2 + .03))                                                    # back wall
    bx(m, 'paint_cream', (W + .3, .09, D + .35), (0, H + .045, .05)); bx(m, 'paint_green', (W + .3, .1, .05), (0, H - .02, D / 2 + .21))   # roof + fascia
    bx(m, 'paint_cream', (W - .5, .22, .04), (0, H - .45, D / 2 - .02))                                                                  # blank sign band
    bx(m, 'wood_dark', (W - .45, .05, .4), (0, 1.0, D / 2 + .1)); bx(m, 'paint_green', (.06, .12, .4), (-(W - .45) / 2, .94, D / 2 + .1)); bx(m, 'paint_green', (.06, .12, .4), ((W - .45) / 2, .94, D / 2 + .1))
    bx(m, 'paint_black', (W - .5, 1.0, .04), (0, 1.52, -D / 2 + .08))                                                                    # dark interior wall
    for r in range(3):
        bx(m, 'wood', (W - .5, .03, .22), (0, 1.12 + r * .33, -D / 2 + .2))
        for c in range(7):
            cell = ('mag_a', 'mag_b', 'mag_c', 'mag_d')[(c + r) % 4]; m.put(quad((-.14, 0, 0), (.14, 0, 0), (.14, .3, 0), (-.14, .3, 0), n=(0, .3, 1)), cell, T(-(W - .9) / 2 + c * (W - .9) / 6, 1.15 + r * .33, -D / 2 + .32) @ RX(-12))
    for c in range(4): bx(m, ('paper', 'mag_a', 'mag_c', 'mag_b')[c], (.3, .05 + .02 * (c % 2), .4), (-.55 + c * .36, 1.05 + .03 * c % 2, D / 2 + .1), RY(c * 7 - 10))   # stacks on the ledge
    # striped awning flap propped open
    xf = T(0, H - .55, D / 2 + .1) @ RX(28); m.put(box(W - .3, .03, .9), 'awning', T(0, 0, 0) @ xf @ T(0, 0, .45))
    for s in (-1, 1): tb(m, 'steel', [(s * (W / 2 - .3), H - .55, D / 2 + .1), (s * (W / 2 - .3), 1.45, D / 2 + .62)], .014, 5)
    bx(m, 'paint_cream', (.5, .9, .05), (W / 2 + .025, 1.05, .1))                                                                        # side shutter
    bx(m, 'iron_dark', (.3, .3, .06), (-W / 2 - .03, 1.7, 0)); 
    for k in range(5): bx(m, 'iron_dark', (.26, .015, .01), (-W / 2 - .062, 1.62 + k * .05, 0))
    return m

def build():
    return [farol(), banco(), bolardo(), cesto(), cartel_calle(), kiosco()]
if __name__ == '__main__':
    for mm in build(): save(mm, mm.name)
