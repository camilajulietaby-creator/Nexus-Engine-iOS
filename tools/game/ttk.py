#!/usr/bin/env python3
"""Time-to-kill balance table for the 12 MADERO ROYALE weapons (G01). The WEAPONS table below is the proposed WeaponDef content
(field order = editor/RoyaleTypes.h WeaponDef; ids are stable and follow docs/ROYALE_DESIGN.md order). R04 should copy it (see --emit-cpp).
Damage model (proposal, rules in docs/game/GDD.md s6): falloff = linear from 100% at falloffStart to 50% at range, 0 beyond range (pellets too);
armor level L absorbs ARMOR_ABS[L] of body damage until its hp ARMOR_HP[L] is gone; helmet same for headshots (HELMET_ABS/HELMET_HP).
TTK(n shots) = (n-1)/rps (+ reload when n > mag).  Usage: ttk.py [--emit-cpp] ; exit code 1 when an UNEXPECTED outlier exists."""
import sys, math, statistics
CLS = ['Pistol','Smg','Rifle','Shotgun','Sniper','Melee']; RAR = ['Common','Uncommon','Rare','Epic']
# id,key,name,cls,ammo,damage,headMult,rps,range,falloffStart,spreadHip,spreadAim,recoil,moveSpreadMult,reloadSec,mag,pellets,automatic,rarity
W = [
 (0,'pistola_costanera','Pistola Costanera','Pistol','Pistol',22,2.0, 5.0, 60,20,2.2,0.8,1.2,1.5,1.4,12,1,False,'Common'),
 (1,'revolver_darsena','Revólver Dársena','Pistol','Pistol',48,2.0,1.8, 75,28,2.6,0.7,3.2,1.6,2.6, 6,1,False,'Uncommon'),
 (2,'metralleta_dique','Metralleta Dique','Smg','Smg',   13,1.5,12.0, 50,16,3.4,1.9,1.1,1.6,2.3,35,1,True ,'Common'),
 (3,'compacta_madero','Compacta Madero','Smg','Smg',      9,1.5,17.0, 38,12,3.8,2.4,0.8,1.3,1.5,20,1,True ,'Uncommon'),
 (4,'fusil_puente','Fusil Puente','Rifle','Rifle',       19,1.8, 8.5,120,40,2.8,0.9,1.6,1.7,2.3,30,1,True ,'Common'),
 (5,'carabina_reserva','Carabina Reserva','Rifle','Rifle',34,2.0,3.2,160,60,2.4,0.5,2.4,1.8,2.2,15,1,False,'Rare'),
 (6,'fusil_ladrillo','Fusil Ladrillo','Rifle','Rifle',   26,1.8, 6.5,130,45,3.2,1.0,2.4,1.9,2.9,20,1,True ,'Epic'),
 (7,'escopeta_galpon','Escopeta Galpón','Shotgun','Shotgun',12,1.5,1.1,32,9,5.5,4.2,6.0,1.3,3.2,6,8,False,'Common'),
 (8,'doble_cano','Doble Caño','Shotgun','Shotgun',        12,1.5,1.0,22,6,6.5,5.0,8.0,1.2,2.8,2,10,False,'Rare'),
 (9,'francotirador_faro','Francotirador Faro','Sniper','Sniper',85,2.5,0.9,320,150,4.5,0.12,5.0,3.0,3.4,5,1,False,'Rare'),
 (10,'ballesta_fragata','Ballesta Fragata','Sniper','Sniper',120,2.0,0.6,220,100,3.5,0.2,4.0,2.5,2.4,1,1,False,'Epic'),
 (11,'remo','Remo','Melee','Pistol',                       30,1.0,1.6,2.2,2.2,0,0,0,1.0,0.0,0,1,False,'Common'),
]
ARMOR_ABS=[0,.30,.50,.70]; ARMOR_HP=[0,50,75,100]; HELMET_ABS=[0,.30,.50,.70]; HELMET_HP=[0,30,50,70]
KEYS=['id','key','name','cls','ammo','damage','headMult','rps','range','falloffStart','spreadHip','spreadAim','recoil','moveSpreadMult','reloadSec','mag','pellets','automatic','rarity']
WD=[dict(zip(KEYS,w)) for w in W]
def fall(w,d):
    if d<=w['falloffStart']: return 1.0
    if d>=w['range']: return 0.0
    return 1.0-0.5*(d-w['falloffStart'])/(w['range']-w['falloffStart'])
def hits_to_kill(dmg,head,armor=0,helmet=0,hp=100.0):
    """number of hits (of `dmg` raw damage each) until hp<=0"""
    ah=ARMOR_HP[armor]; hh=HELMET_HP[helmet]; n=0
    while hp>0 and n<200:
        n+=1
        if head: a=ARMOR_ABS if False else HELMET_ABS; ab=min(dmg*HELMET_ABS[helmet],hh); hh-=ab
        else: ab=min(dmg*ARMOR_ABS[armor],ah); ah-=ab
        hp-=dmg-ab
    return n
def ttk(w,dist,head=False,armor=0,helmet=0,acc=1.0,pellet_frac=1.0):
    """seconds to kill a 100 hp target. acc = fraction of trigger pulls that hit. Shotgun: per pull `pellets*pellet_frac` pellets hit (each does damage)."""
    f=fall(w,dist)
    if f==0: return math.inf
    dmg=w['damage']*f*(w['headMult'] if head else 1.0)
    pul=w['pellets'] if w['pellets']>1 else 1
    per_pull=max(1,round(pul*pellet_frac))
    # simulate pulls; each pull applies per_pull pellets (sequentially, same dmg)
    hp=100.0; ah=ARMOR_HP[armor]; hh=HELMET_HP[helmet]; pulls=0
    while hp>0 and pulls<400:
        pulls+=1
        for _ in range(per_pull):
            if head: ab=min(dmg*HELMET_ABS[helmet],hh); hh-=ab
            else: ab=min(dmg*ARMOR_ABS[armor],ah); ah-=ab
            hp-=dmg-ab
    pulls_needed=pulls/max(acc,1e-6)
    t=(pulls_needed-1)/w['rps'] if pulls_needed>1 else 0.0
    if w['mag']>0 and pulls_needed>w['mag']: t+=w['reloadSec']*int((pulls_needed-1)//w['mag'])
    return t
def main():
    emit='--emit-cpp' in sys.argv
    if emit:
        F=lambda x:('%g'%x if ('.' in '%g'%x or 'e' in '%g'%x) else '%g.0'%x)+'f'
        for w in WD: print('{%d,"%s","%s",WeaponClass::%s,AmmoType::%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%d,%d,%s,Rarity::%s,"",""},'%(w['id'],w['key'],w['name'],w['cls'],w['ammo'],*[F(w[k]) for k in ('damage','headMult','rps','range','falloffStart','spreadHip','spreadAim','recoil','moveSpreadMult','reloadSec')],w['mag'],w['pellets'],str(w['automatic']).lower(),w['rarity'])); return 0
    print("%-19s %-7s %-4s %6s %5s | TTK body(s): ideal@8m  @mid  @edge  acc55%%@mid | head@8m | armor3@8m | sust.DPS | dmg/mag"%('weapon','class','rar','dmg','rps'))
    rows=[]
    for w in WD:
        mid=(w['falloffStart']+w['range'])/2; pf=0.7 if w['pellets']>1 else 1.0
        t8=ttk(w,min(8,w['range']),pellet_frac=pf); tm=ttk(w,mid,pellet_frac=pf*0.5 if w['pellets']>1 else 1.0)
        te=ttk(w,w['range']*0.95,pellet_frac=pf*0.3 if w['pellets']>1 else 1.0); ta=ttk(w,mid,acc=0.55,pellet_frac=pf*0.5 if w['pellets']>1 else 1.0)
        th=ttk(w,min(8,w['range']),head=True,pellet_frac=pf); t3=ttk(w,min(8,w['range']),armor=3,pellet_frac=pf)
        dpsr=w['damage']*max(1,w['pellets'])*w['rps']; mag=max(w['mag'],1)
        sd=dpsr*(mag/w['rps'])/(mag/w['rps']+w['reloadSec']) if w['mag'] else dpsr
        rows.append((w,t8,tm,te,ta,th,t3,sd))
        f=lambda x:'  inf' if x==math.inf else '%5.2f'%x
        print("%-19s %-7s %-4s %6.1f %5.1f |       %s   %s  %s     %s     |   %s   |   %s   | %6.1f | %6.0f"%(w['name'],w['cls'],w['rarity'][:4],w['damage']*max(1,w['pellets']) if w['pellets']>1 else w['damage'],w['rps'],f(t8),f(tm),f(te),f(ta),f(th),f(t3),sd,w['damage']*max(1,w['pellets'])*w['mag']))
    # outliers: ideal TTK @8 m of primary firearms vs median of firearms (excluding melee); expected by design are annotated
    firearm=[r for r in rows if r[0]['cls']!='Melee']; med=statistics.median(r[1] for r in firearm if r[1]>0)
    print("\nmedian ideal TTK @8m (firearms, nonzero) = %.2f s"%med)
    DESIGNED={'Ballesta Fragata':'one-shot body, Epic, 0.6 rps, mag 1: designed burst-skill outlier','Doble Caño':'close-range burst, range 22 m, mag 2: designed','Fusil Ladrillo':'Epic, only in rare loot: designed fastest sustained rifle','Revólver Dársena':'slow ideal TTK but 2-shot headkill (0.56 s) and 48 dmg/hit: skill pistol, high hit-rate dependence','Francotirador Faro':'2-shot body / 1-shot head, 0.9 rps, 320 m: long-range role, useless below 10 m','Remo':'melee fallback, excluded'}
    bad=0
    for w,t8,tm,te,ta,th,t3,sd in rows:
        if w['cls']=='Melee': continue
        flag=[]
        if t8==0: flag.append('ONE-SHOT body @8m')
        elif abs(t8/med-1)>0.45: flag.append('TTK %+.0f%% vs median'%((t8/med-1)*100))
        if th==0 and w['cls'] not in ('Sniper','Shotgun'): flag.append('one-shot headshot')   # shotgun: a full-pellet headshot is not physically realistic, snipers one-shot head by design
        if tm==math.inf: flag.append('cannot kill at mid range')
        if flag:
            why=DESIGNED.get(w['name'])
            print("OUTLIER %-19s %s -> %s"%(w['name'],', '.join(flag),('OK ('+why+')') if why else 'UNEXPECTED')); bad+= (why is None)
    mel=[r for r in rows if r[0]['cls']=='Melee'][0]; print("Remo TTK @2m = %.2f s (fallback only; must be slowest: %s)"%(mel[1],'yes' if all(mel[1]>r[1] for r in firearm) else 'NO'))
    print("RESULT:", 'PASS (no unexpected outliers)' if not bad else 'FAIL (%d unexpected)'%bad); return 1 if bad else 0
if __name__=='__main__': raise SystemExit(main())
