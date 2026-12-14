"""Collectibles and small props: mate pickup, figurita, postal stand marker, delivery backpack."""
from kit import *

def mate_pickup():
    m = Mesh('prop_mate_pickup'); m.emissive = 2.5                                              # floating collectible, 0.4 m
    sp(m, 'mate_green', .095, (0, .2, 0), (1, 1.12, 1), 12, 7)                                  # calabash gourd (slightly glowing green)
    tr(m, 'steel', .085, .014, (0, .295, 0), 14, 5)                                             # silver rim
    m.put(lathe([(0, .30), (.085, .30)], 14, False), 'grass_dark', T(0, 0, 0))                  # yerba
    tb(m, 'steel', [(.015, .26, 0), (.04, .34, 0), (.07, .385, 0)], .006, 5, True)              # bombilla straw
    tb(m, 'steel', [(.07, .385, 0), (.095, .385, 0)], .009, 6, True)
    tr(m, 'cyan_e', .19, .01, (0, .015, 0), 24, 4)                                              # glowing outline: floor ring + vertical halo
    tr(m, 'cyan_e', .19, .008, (0, .2, 0), 24, 4, RX(90))
    return m

def figurita():
    m = Mesh('prop_figurita'); m.emissive = 2.0; W, H, D = .21, .3, .012                        # collectible sticker card, 0.3 m
    bx(m, 'gold_e', (W, H, D), (0, H / 2, 0))
    m.put(quad((-W / 2 + .008, .008, D / 2 + .0008), (W / 2 - .008, .008, D / 2 + .0008), (W / 2 - .008, H - .008, D / 2 + .0008), (-W / 2 + .008, H - .008, D / 2 + .0008), n=(0, 0, 1)), 'figurita')
    q = quad((W / 2 - .008, .008, -D / 2 - .0008), (-W / 2 + .008, .008, -D / 2 - .0008), (-W / 2 + .008, H - .008, -D / 2 - .0008), (W / 2 - .008, H - .008, -D / 2 - .0008), n=(0, 0, -1)); m.put(q, 'figurita_back')
    return m

def postal():
    m = Mesh('prop_postal'); m.emissive = 2.5                                                   # postcard spinner rack + floating marker
    lt(m, 'concrete', [(0, 0), (.36, 0), (.36, .08), (.3, .1), (0, .1)], seg=12, smooth=False)
    cy(m, 'steel', .035, .035, 1.2, (0, .1, 0), 8); cy(m, 'paint_teal', .2, .2, .62, (0, .98, 0), 8)
    n = 8
    for row in range(2):
        for k in range(n):
            a = k * 360 / n; cell = ('postcard_a', 'postcard_b', 'postcard_c')[(k + row) % 3]; rr = .2 * math.cos(math.radians(22.5)) + .004
            m.put(quad((-.075, 0, 0), (.075, 0, 0), (.075, .22, 0), (-.075, .22, 0), n=(0, .15, 1)), cell, RY(a) @ T(0, 1.02 + row * .29, rr) @ RX(-8))
    lt(m, 'paint_red', [(.0, 1.6), (.3, 1.6), (.22, 1.7), (.0, 1.82)], seg=8, smooth=False)
    lt(m, 'gold_e', [(0, 1.98), (.15, 2.16), (0, 2.34)], seg=4, smooth=False); lt(m, 'gold_e', [(.15, 2.16), (0, 1.98)], seg=4, smooth=False)
    tr(m, 'cyan_e', .24, .012, (0, 2.16, 0), 20, 4)
    return m

def pedido_bolsa():
    m = Mesh('prop_pedido_bolsa'); W, H, D = .46, .5, .36                                       # insulated delivery backpack, blank (no logo)
    bx(m, 'bag_yellow', (W, H, D), (0, H / 2 + .0, 0)); bx(m, 'paint_black', (W + .02, .03, D + .02), (0, .015, 0))
    cy(m, 'bag_yellow', .12, .12, W, (W / 2, H + .13, 0), 10, RZ(90)); bx(m, 'paint_orange', (W + .01, .05, D + .01), (0, .3, 0))   # roll-top + band
    bx(m, 'paint_white', (W + .015, .012, D + .015), (0, .34, 0)); bx(m, 'paint_black', (.3, .2, .05), (0, .26, D / 2 + .02))      # reflective strip, front pocket
    for s in (-1, 1):
        bx(m, 'paint_black', (.05, .5, .02), (s * .12, .3, -D / 2 - .01)); tb(m, 'paint_black', bezier((s * .12, .5, -D / 2 - .02), (s * .12, .75, -D / 2 - .15), (s * .14, .6, -D / 2 - .16), (s * .12, .12, -D / 2 - .03), 8), .014, 4, True)
    tb(m, 'paint_black', bezier((-.1, H + .08, 0), (-.1, H + .2, 0), (.1, H + .2, 0), (.1, H + .08, 0), 6), .012, 4, True)
    return m
def build(): return [mate_pickup(), figurita(), postal(), pedido_bolsa()]
if __name__ == '__main__':
    for mm in build(): save(mm, mm.name)
