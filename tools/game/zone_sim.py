#!/usr/bin/env python3
"""Zone-vs-bot-speed timeline check for MADERO ROYALE (G01). Pure python, deterministic (seeded).
Mirrors Zone/ZonePhase in editor/RoyaleTypes.h: phases = (waitSec, shrinkSec, endRadius, dmgPerSec), next centre chosen inside current circle.
For each phase and each bot speed it places N bots uniformly in the current circle (clipped to the 600x450 map), lets them start walking straight to the
next centre at a chosen moment (REACT = seconds before shrink start) and accumulates zone damage. Prints per-phase mean/p95 damage and % of bots that die (hp 100).
Usage: zone_sim.py [--start-radius 300] [--table ROYALE|PROPOSED] [--n 4000] [--seed 1]"""
import math, random, argparse
MAP_W, MAP_H = 600.0, 450.0
ROYALE = [(60,40,220,1),(45,30,140,2),(40,25,80,4),(30,20,40,7),(20,15,10,10)]       # docs/ROYALE_DESIGN.md
PROPOSED = [(60,40,220,1),(45,30,140,2),(40,25,80,4),(30,20,40,7),(20,15,10,10)]     # kept: see GDD section 5 for the verdict
def run(table, r0, speed, react, n, rng, hp=100.0, dt=0.1):
    cx, cz, r = MAP_W/2, MAP_H/2, r0
    out = []
    for ph,(wait,shrink,rend,dps) in enumerate(table):
        # next centre inside current circle (uniform in disc of radius r-rend), clipped so the new circle centre stays on the map
        a = rng.random()*2*math.pi; d = math.sqrt(rng.random())*max(r-rend,0.0)
        ncx = min(max(cx+math.cos(a)*d, rend*0.3), MAP_W-rend*0.3); ncz = min(max(cz+math.sin(a)*d, rend*0.3), MAP_H-rend*0.3)
        dead = 0; dmgs = []
        for _ in range(n):
            # bot uniformly in the current circle, clipped to map
            while True:
                aa = rng.random()*2*math.pi; dd = math.sqrt(rng.random())*r
                bx, bz = cx+math.cos(aa)*dd, cz+math.sin(aa)*dd
                if 0<=bx<=MAP_W and 0<=bz<=MAP_H: break
            t = -react; dmg = 0.0; alive = True
            # before shrink starts the zone is static: bot is inside (it was placed inside). It walks during [ -react, shrink ]
            while t < shrink and alive:
                rc = r if t < 0 else r+(rend-r)*(t/shrink)
                dx, dz = ncx-bx, ncz-bz; L = math.hypot(dx, dz)
                if t >= 0 and math.hypot(bx-(cx+(ncx-cx)*(t/shrink)), bz-(cz+(ncz-cz)*(t/shrink))) <= rc-3: pass   # inside: stand still (loot/fight)
                elif L > 1e-6 and L > rend*0.6: bx += dx/L*speed*dt; bz += dz/L*speed*dt
                if t >= 0:
                    k = t/shrink; zx = cx+(ncx-cx)*k; zz = cz+(ncz-cz)*k
                    if math.hypot(bx-zx, bz-zz) > rc: dmg += dps*dt
                if dmg >= hp: alive = False
                t += dt
            # after shrink: bot still outside the final circle keeps walking (hold phase) for wait of next phase
            dmgs.append(min(dmg, hp)); dead += (not alive)
        dmgs.sort()
        out.append((ph+1, r, rend, (r-rend)/shrink, sum(dmgs)/n, dmgs[int(n*0.95)-1], 100.0*dead/n))
        cx, cz, r = ncx, ncz, rend
    return out
def main():
    ap = argparse.ArgumentParser(); ap.add_argument('--start-radius', type=float, default=300.0); ap.add_argument('--n', type=int, default=2000); ap.add_argument('--seed', type=int, default=1)
    ap.add_argument('--table', default='ROYALE'); a = ap.parse_args()
    table = ROYALE if a.table == 'ROYALE' else PROPOSED
    tot = sum(w+s for w,s,_,_ in table)
    print(f"table={a.table} startRadius={a.start_radius} total timeline={tot}s (waits {sum(w for w,_,_,_ in table)} + shrinks {sum(s for _,s,_,_ in table)})")
    fails = 0
    # speeds: 4.0 = PlayerC.runSpeed default (World.h), 3.0 = run speed with 1.33x path detour from buildings, 5.0 = sprint/mate boost
    for speed in (3.0, 4.0, 5.0):
        for react, label in ((0, 'reacts at shrink start'), (15, 'reacts at warning (-15s)')):
            rng = random.Random(a.seed)
            res = run(table, a.start_radius, speed, react, a.n, rng)
            print(f"\n-- bot speed {speed} m/s, {label}")
            print("phase  r_start  r_end  zone_edge_speed(m/s)  meanDmg  p95Dmg  %die(hp100)")
            for ph, rs, re_, zs, md, p95, pd in res:
                print(f"{ph:5d} {rs:8.1f} {re_:6.1f} {zs:20.2f} {md:8.1f} {p95:7.1f} {pd:11.1f}")
                if react == 15 and speed >= 4.0 and pd > 5.0: fails += 1
    print(f"\nRESULT: {'FAIL' if fails else 'PASS'} ({fails} phase(s) with >5% of a competent bot dying to the zone alone)")
    return 1 if fails else 0
if __name__ == '__main__': raise SystemExit(main())
