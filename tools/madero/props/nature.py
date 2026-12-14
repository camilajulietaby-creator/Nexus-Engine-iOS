"""Trees: sauce llorón (weeping willow), ceibo, palo borracho.  Low poly trunks + alpha-tested foliage cards (prop_foliage.png)."""
from kit import *

def _fol(m, cell, p0, p1, p2, p3, n):
    m.put(quad(p0, p1, p2, p3, n=n), cell, None, mat='foliage')
def card(m, cell, c, right, up, w, h, tree_c, centered=True):
    """one foliage card centred at c spanning `right` x `up` (unit vectors); soft normal = outward from the tree centre + up"""
    c = np.asarray(c, float); r = np.asarray(right, float) * w / 2; u = np.asarray(up, float) * (h / 2 if centered else 1)
    lo = -u if centered else 0 * u; hi = u if centered else np.asarray(up, float) * h
    o = c - np.asarray(tree_c, float); o[1] = 0; nn = o / (np.linalg.norm(o) + 1e-9) * .55 + np.array([0, .65, 0]); nn /= np.linalg.norm(nn)
    _fol(m, cell, c - r + lo, c + r + lo, c + r + hi, c - r + hi, nn)
def cluster(m, cell, c, size, rg, tree_c, flat=True):
    c = np.asarray(c, float); yaw = rg.uniform(0, math.pi); t = rg.uniform(-.25, .25)
    for k in range(2):
        a = yaw + k * math.pi / 2; right = np.array([math.cos(a), 0, math.sin(a)]); up = np.array([0, 1, 0]); up = up * math.cos(t) + np.array([-math.sin(a), 0, math.cos(a)]) * math.sin(t) * 0
        card(m, cell, c, right, up, size, size * .9, tree_c)
    if flat: card(m, cell, c + np.array([0, .05, 0]), np.array([math.cos(yaw), 0, math.sin(yaw)]), np.array([-math.sin(yaw), 0, math.cos(yaw)]) * 0 + np.array([0, 0, 1]) * 1, size, size, tree_c, centered=True) if False else None
    # horizontal leaf mat
    a = yaw; r = np.array([math.cos(a), 0, math.sin(a)]) * size / 2; f = np.array([-math.sin(a), 0, math.cos(a)]) * size / 2
    nn = c - np.asarray(tree_c, float); nn[1] = 0; nn = nn / (np.linalg.norm(nn) + 1e-9) * .4 + np.array([0, .8, 0]); nn /= np.linalg.norm(nn)
    _fol(m, cell, c - r - f, c + r - f, c + r + f, c - r + f, nn)

def sauce():
    m = Mesh('prop_arbol_sauce'); rg = rng(11); H = 8.0
    trunk = bezier((0, 0, 0), (.25, 1.0, .1), (-.15, 2.0, -.1), (0, 2.8, 0), 12)
    tb(m, 'bark', trunk, np.linspace(.42, .24, 12), 8, True)
    for r0 in (.45, .5): m.put(lathe([(0, 0), (.5, 0), (.4, .35), (.3, .7)], 8, True), 'bark', T(0, 0, 0))
    tc = (0, 4.5, 0); nb = 9
    for k in range(nb):
        a = k * 2 * math.pi / nb + rg.uniform(-.2, .2); d = np.array([math.cos(a), 0, math.sin(a)]); L = rg.uniform(2.0, 2.8); top = rg.uniform(4.6, 5.8)
        p0 = np.array([0, 2.6, 0]); p3 = d * L + np.array([0, top, 0]); pts = bezier(p0, p0 + np.array([0, 1.0, 0]) + d * .4, p3 - np.array([0, .8, 0]) - d * .6, p3, 9)
        tb(m, 'bark', pts, np.linspace(.17, .035, 9), 5, False)
        for t in (.45, .6, .75, .9, 1.0):
            p = pts[min(int(t * 8), 8)]; r = d * 1.0; side = np.array([-d[2], 0, d[0]]); h = min(3.4, p[1] - .35) * rg.uniform(.85, 1.0)
            for off in (-.35, .35): card(m, 'willow', p + side * off + d * rg.uniform(-.2, .3), side, np.array([0, 1, 0]), 1.15, h, tc, False if False else True) if False else None
            hang = p + side * rg.uniform(-.4, .4); n = d * .55 + np.array([0, .6, 0])
            for a2 in (0, 90):
                rr = np.array([math.cos(a + math.radians(a2)), 0, math.sin(a + math.radians(a2))]) * 1.2 / 2; top_ = hang; bot = hang - np.array([0, h, 0])
                _fol(m, 'willow', bot - rr, bot + rr, top_ + rr, top_ - rr, n / np.linalg.norm(n))
        for q in range(2):                                                                                          # leafy crown at the branch tips
            cluster(m, 'leaf', p3 + np.array([rg.uniform(-.4, .4), .45, rg.uniform(-.4, .4)]), 1.7, rg, tc)
    cluster(m, 'leaf', (0, 5.9, 0), 2.4, rg, tc)
    return m

def ceibo():
    m = Mesh('prop_arbol_ceibo'); rg = rng(23); tc = (0, 5.0, 0)
    base = bezier((0, 0, 0), (.3, 1.0, .2), (-.3, 1.8, -.1), (.1, 2.6, 0), 12); rad = np.linspace(.3, .17, 12) * (1 + .12 * np.sin(np.arange(12) * 2.1))
    tb(m, 'bark', base, rad, 7, True); m.put(lathe([(0, 0), (.5, 0), (.36, .3), (.28, .6)], 7, True), 'bark', T(0, 0, 0))
    ends = []
    for k in range(5):
        a = k * 2 * math.pi / 5 + rg.uniform(-.3, .3); d = np.array([math.cos(a), 0, math.sin(a)]); L = rg.uniform(1.3, 2.0); p0 = np.array([.1, 2.5, 0])
        p3 = d * L + np.array([.1, rg.uniform(4.3, 5.4), 0]); pts = bezier(p0, p0 + np.array([0, 1.0, 0]), p3 - np.array([0, .6, 0]) - d * .5, p3, 8)
        tb(m, 'bark', pts, np.linspace(.15, .05, 8), 5, False); ends.append(p3)
        mid = pts[5]; side = np.array([-d[2], 0, d[0]]); q = mid + side * .4 + d * .4 + np.array([0, .6, 0]); tb(m, 'bark', bezier(mid, (mid + q) / 2 + np.array([0, .3, 0]), q, n=5), np.linspace(.06, .03, 5), 4, False); ends.append(q)
    for i, e in enumerate(ends):
        for j in range(4):
            c = e + np.array([rg.uniform(-1.1, 1.1), rg.uniform(-.1, .9), rg.uniform(-1.1, 1.1)]); cluster(m, 'ceibo' if (i + j) % 3 else 'leaf', c, rg.uniform(1.5, 2.0), rg, tc)
    return m

def palo_borracho():
    m = Mesh('prop_palo_borracho'); rg = rng(37); tc = (0, 7.5, 0)
    prof = [(0, 0), (.46, 0), (.50, .5), (.66, 1.2), (.76, 1.9), (.72, 2.6), (.58, 3.3), (.42, 4.0), (.33, 4.7), (.3, 5.3), (0, 5.4)]
    lt(m, 'bark_green', prof, (0, 0, 0), 12, smooth=True)
    for k in range(190):                                                                                            # conical thorns
        y = rg.uniform(.5, 4.6); a = rg.uniform(0, 2 * math.pi); r = np.interp(y, [p[1] for p in prof], [p[0] for p in prof]) - .02
        d = np.array([math.cos(a), .35, math.sin(a)]); d /= np.linalg.norm(d); m.put(lathe([(.045, 0), (0, .17)], 4, False), 'bark_light', T(r * math.cos(a), y, r * math.sin(a)) @ align(d))
    ends = []
    for k in range(5):
        a = k * 2 * math.pi / 5 + rg.uniform(-.2, .2); d = np.array([math.cos(a), 0, math.sin(a)]); L = rg.uniform(1.6, 2.6); p0 = np.array([0, 5.1, 0]); p3 = d * L + np.array([0, rg.uniform(7.2, 8.4), 0])
        pts = bezier(p0, p0 + np.array([0, 1.0, 0]), p3 - np.array([0, .7, 0]) - d * .6, p3, 8); tb(m, 'bark_green', pts, np.linspace(.2, .06, 8), 6, False); ends.append(p3)
        mid = pts[5]; q = mid + np.array([-d[2], 0, d[0]]) * .6 + np.array([0, .8, 0]); tb(m, 'bark_green', bezier(mid, mid + (q - mid) * .5 + np.array([0, .3, 0]), q, n=5), np.linspace(.08, .04, 5), 5, False); ends.append(q)
    for i, e in enumerate(ends):
        for j in range(4):
            c = e + np.array([rg.uniform(-1.3, 1.3), rg.uniform(-.3, .8), rg.uniform(-1.3, 1.3)]); cluster(m, 'pink' if (i + j) % 2 == 0 else 'palo_leaf', c, rg.uniform(1.4, 2.0), rg, tc)
    return m

def build(): return [sauce(), ceibo(), palo_borracho()]
if __name__ == '__main__':
    for mm in build(): save(mm, mm.name)
