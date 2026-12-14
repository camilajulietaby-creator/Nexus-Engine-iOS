// Madero Royale weapons and ballistics (R04, implemented by G02): the 12-weapon table, fire rate, spread/recoil, reload, magazine/reserve ammo,
// hitscan (pistols, SMG, rifles, shotguns with pellets, sniper) and a gravity-dropped bolt (Ballesta Fragata). Deterministic: only frand(Match&).
#include "Editor.h"
#include "RoyaleTypes.h"
#include <algorithm>
#include <cmath>
#include <cstring>
namespace nx::editor { namespace royale {
// barrier cover (EditorRoyaleGadgets.cpp, same owner): nearest blocking t along the ray or -1; damages the barrier that was hit
float gadgetRayBlock(const Match& m,Vec3 o,Vec3 d,float maxT,int* idx); void gadgetBarrierDamage(Match& m,int idx,float dmg);
static const WeaponDef kW[]={
  // id key name cls ammo damage head rps range falloff hip aim recoil moveMult reload mag pellets auto rarity model sound
  {0,"pistola_costanera","Pistola Costanera",WeaponClass::Pistol,AmmoType::Pistol,18.f,2.0f,4.f,60.f,25.f,3.0f,1.2f,1.0f,1.5f,1.4f,12,1,false,Rarity::Common,"weapons/pistola_costanera","shot_pistol"},
  {1,"revolver_darsena","Revólver Dársena",WeaponClass::Pistol,AmmoType::Pistol,45.f,2.2f,1.6f,70.f,30.f,2.5f,0.8f,3.0f,1.5f,2.4f,6,1,false,Rarity::Rare,"weapons/revolver_darsena","shot_revolver"},
  {2,"metralleta_dique","Metralleta Dique",WeaponClass::Smg,AmmoType::Smg,14.f,1.8f,14.f,45.f,18.f,4.0f,2.2f,0.6f,1.6f,1.8f,30,1,true,Rarity::Uncommon,"weapons/metralleta_dique","shot_smg"},
  {3,"compacta_madero","Compacta Madero",WeaponClass::Smg,AmmoType::Smg,11.f,1.7f,18.f,40.f,15.f,5.0f,3.0f,0.5f,1.8f,1.6f,25,1,true,Rarity::Common,"weapons/compacta_madero","shot_smg"},
  {4,"fusil_puente","Fusil Puente",WeaponClass::Rifle,AmmoType::Rifle,24.f,2.0f,8.5f,120.f,50.f,2.6f,0.9f,1.2f,1.4f,2.2f,30,1,true,Rarity::Rare,"weapons/fusil_puente","shot_rifle"},
  {5,"carabina_reserva","Carabina Reserva",WeaponClass::Rifle,AmmoType::Rifle,30.f,2.0f,5.f,130.f,55.f,2.2f,0.7f,1.4f,1.3f,2.4f,25,1,false,Rarity::Uncommon,"weapons/carabina_reserva","shot_rifle"},
  {6,"fusil_ladrillo","Fusil Ladrillo",WeaponClass::Rifle,AmmoType::Rifle,36.f,2.0f,5.5f,140.f,60.f,3.0f,1.0f,2.0f,1.4f,2.8f,20,1,true,Rarity::Epic,"weapons/fusil_ladrillo","shot_rifle_heavy"},
  {7,"escopeta_galpon","Escopeta Galpón",WeaponClass::Shotgun,AmmoType::Shotgun,9.f,1.5f,1.1f,25.f,8.f,6.0f,4.5f,4.0f,1.3f,3.0f,6,8,false,Rarity::Uncommon,"weapons/escopeta_galpon","shot_shotgun"},
  {8,"doble_cano","Doble Caño",WeaponClass::Shotgun,AmmoType::Shotgun,12.f,1.5f,2.f,22.f,7.f,7.0f,5.5f,5.0f,1.2f,2.6f,2,10,false,Rarity::Rare,"weapons/doble_cano","shot_shotgun"},
  {9,"francotirador_faro","Francotirador Faro",WeaponClass::Sniper,AmmoType::Sniper,85.f,2.5f,0.9f,400.f,150.f,8.0f,0.08f,4.0f,3.0f,3.0f,5,1,false,Rarity::Epic,"weapons/francotirador_faro","shot_sniper"},
  {10,"ballesta_fragata","Ballesta Fragata",WeaponClass::Sniper,AmmoType::Sniper,110.f,2.5f,0.6f,300.f,120.f,6.0f,0.05f,5.0f,3.0f,3.5f,1,1,false,Rarity::Rare,"weapons/ballesta_fragata","shot_bolt"},
  {11,"remo","Remo",WeaponClass::Melee,AmmoType::Pistol,30.f,1.0f,1.6f,2.2f,2.2f,0.f,0.f,0.f,1.f,0.f,0,1,false,Rarity::Common,"weapons/remo","swing_oar"}};
static const int kN=(int)(sizeof(kW)/sizeof(kW[0])), kMelee=11, kBolt=10;
static const float kBoltSpeed=160.f, kGravity=9.8f, kSeg=5.f, kBodyR=.4f, kHeadR=.22f;
const WeaponDef* weaponDef(int id){ return id>=0&&id<kN?&kW[id]:nullptr; }
int weaponCount(){ return kN; }
int weaponByKey(const char* key){ if(!key) return -1; for(int i=0;i<kN;i++) if(std::strcmp(kW[i].key,key)==0) return i; return -1; }

static int activeWeapon(const Combatant& c){ const int a=c.inv.active; if(a<0||a>=kWeaponSlots) return kMelee; const int w=c.inv.weapon[a]; return (w>=0&&w<kN)?w:kMelee; }
static bool shooterOk(const Match& m,int i){ return i>=0&&i<(int)m.c.size()&&m.phase==MatchPhase::Playing&&m.c[i].state==CState::Alive; }
static float bodyHeight(const Combatant& c){ return c.state==CState::Downed?.6f:(c.crouching?1.2f:1.8f); }
static float eyeHeight(const Combatant& c){ return c.crouching?1.1f:1.6f; }
static float speedXZ(const Combatant& c){ return std::sqrt(c.vel.x*c.vel.x+c.vel.z*c.vel.z); }
static float spreadFor(const WeaponDef& d,const Combatant& c){ float s=c.aiming?d.spreadAim:d.spreadHip; if(speedXZ(c)>.5f) s*=d.moveSpreadMult; if(c.crouching) s*=.75f; return s; }
static float falloff(const WeaponDef& d,float dist){ if(dist<=d.falloffStart||d.range<=d.falloffStart) return 1.f; return std::max(.5f,1.f-.5f*(dist-d.falloffStart)/(d.range-d.falloffStart)); }
// segment [o,o+d*L] vs vertical cylinder (feet y0..y1) -> entry t
static bool hitCyl(Vec3 o,Vec3 d,float L,Vec3 c,float y0,float y1,float r,float& t){
  float lo=0.f,hi=L; const float a=d.x*d.x+d.z*d.z, ox=o.x-c.x, oz=o.z-c.z;
  if(a>1e-9f){ const float b=ox*d.x+oz*d.z, cc=ox*ox+oz*oz-r*r, disc=b*b-a*cc; if(disc<0.f) return false; const float s=std::sqrt(disc); lo=std::max(lo,(-b-s)/a); hi=std::min(hi,(-b+s)/a); }
  else if(ox*ox+oz*oz>r*r) return false;
  if(std::fabs(d.y)>1e-9f){ float t0=(y0-o.y)/d.y, t1=(y1-o.y)/d.y; if(t0>t1) std::swap(t0,t1); lo=std::max(lo,t0); hi=std::min(hi,t1); } else if(o.y<y0||o.y>y1) return false;
  if(lo>hi) return false; t=lo; return true; }
static bool hitSphere(Vec3 o,Vec3 d,float L,Vec3 c,float r,float& t){ const Vec3 oc=o-c; const float b=dot(oc,d), cc=dot(oc,oc)-r*r; const float disc=b*b-cc; if(disc<0.f) return false; const float s=std::sqrt(disc); float t0=-b-s; if(t0<0.f) t0=-b+s; if(t0<0.f||t0>L) return false; t=t0; return true; }
struct Trace { int victim=-1; float dist=0.f; bool head=false; Vec3 pos{}; bool barrier=false; };
static bool canTarget(const Match& m,int shooter,int i){ if(i==shooter) return false; const Combatant& v=m.c[i]; if(v.state!=CState::Alive&&v.state!=CState::Downed) return false; return v.team!=m.c[shooter].team; }
// one ray segment against all targets; `base` = distance already travelled
static void traceSeg(Editor& ed,Match& m,int shooter,Vec3 o,Vec3 d,float L,float base,Trace& best,float& bestT){
  for(int i=0;i<(int)m.c.size();i++){ if(!canTarget(m,shooter,i)) continue; const Combatant& v=m.c[i]; const float h=bodyHeight(v); float t=0.f;
    if(!hitCyl(o,d,L,v.pos,v.pos.y,v.pos.y+h,kBodyR,t)) continue; bool head=false; float ht=0.f;
    if(hitSphere(o,d,L,{v.pos.x,v.pos.y+h-kHeadR,v.pos.z},kHeadR,ht)){ head=true; t=ht; }
    if(t<bestT){ bestT=t; best.victim=i; best.head=head; best.dist=base+t; best.pos=o+d*t; } }
  (void)ed; }
static Trace traceRay(Editor& ed,Match& m,int shooter,Vec3 o,Vec3 d,float range,bool bolt){
  Trace best; const float seg=bolt?kSeg:range; Vec3 p=o, vel=d*(bolt?kBoltSpeed:1.f); float travelled=0.f; phys::ScenePhysics* sim=ed.simulation(); const ObjectId ign=m.c[shooter].obj;
  while(travelled<range){
    const float L=std::min(seg,range-travelled); Vec3 dir=bolt?normalize(vel):d; float bestT=1e30f; Trace cand; traceSeg(ed,m,shooter,p,dir,L,travelled,cand,bestT);
    float wall=1e30f; bool isBarrier=false; int bi=-1;
    const float bt=gadgetRayBlock(m,p,dir,L,&bi); if(bt>=0.f){ wall=bt; isBarrier=true; }
    if(sim){ phys::SceneRayHit h; if(sim->raycast(Ray{p,dir},L,h,0xFFFFFFFFu,ign,false)){ bool isC=false; for(const Combatant& c:m.c) if(c.obj&&c.obj==h.object) isC=true; if(!isC&&h.distance<wall){ wall=h.distance; isBarrier=false; } } }
    if(cand.victim>=0&&bestT<wall){ cand.dist=travelled+bestT; return cand; }
    if(wall<1e30f){ Trace w; w.dist=travelled+wall; w.pos=p+dir*wall; w.barrier=isBarrier; if(isBarrier) w.victim=-2-bi; return w; }
    if(!bolt) break;
    p=p+dir*L; const float dt=L/kBoltSpeed; vel.y-=kGravity*dt; travelled+=L; }
  best.dist=travelled; best.pos=p; return best; }
static Vec3 perturb(Match& m,Vec3 dir,float deg){
  const float u=frand(m), v=frand(m); const float a=std::sqrt(u)*deg*(3.14159265f/180.f), phi=v*6.2831853f;
  Vec3 up=std::fabs(dir.y)>.99f?Vec3{1,0,0}:Vec3{0,1,0}; const Vec3 r=normalize(cross(dir,up)), u2=cross(r,dir);
  return normalize(dir*std::cos(a)+(r*std::cos(phi)+u2*std::sin(phi))*std::sin(a)); }

bool weaponFire(Editor& ed,Match& m,int shooter){
  if(!shooterOk(m,shooter)) return false; Combatant& c=m.c[shooter]; if(c.fireCd>0.f||c.reloadLeft>0.f||c.useLeft>0.f) return false;
  const int wid=activeWeapon(c); const WeaponDef& d=kW[wid]; Vec3 aim=normalize(c.aimDir); if(!(length(aim)>.5f)||!std::isfinite(aim.x+aim.y+aim.z)) return false;
  const Vec3 eye{c.pos.x,c.pos.y+eyeHeight(c),c.pos.z}; const float cd=1.f/d.rps;
  if(d.cls==WeaponClass::Melee){
    c.fireCd=cd; pushEvent(m,EventType::Shot,shooter,-1,(float)wid,0,eye); sfx(ed,d.sound,eye);
    int best=-1; float bd=1e30f; for(int i=0;i<(int)m.c.size();i++){ if(!canTarget(m,shooter,i)) continue; Vec3 to=m.c[i].pos-c.pos; to.y=0.f; const float dist=length(to); if(dist>d.range+kBodyR) continue; if(dist>.05f&&dot(normalize(to),normalize({aim.x,0.f,aim.z}))<.766f) continue; if(dist<bd){ bd=dist; best=i; } }
    if(best>=0) damage(ed,m,best,d.damage,false,shooter,wid); return true; }
  if(c.inv.active<0||c.inv.active>=kWeaponSlots) return false; int& mag=c.inv.mag[c.inv.active];
  if(mag<=0){ weaponReload(ed,m,shooter); return false; }
  mag--; c.fireCd=cd; const float spread=spreadFor(d,c)+.25f*c.recoilNow; c.spreadNow=spread; c.recoilNow=std::min(c.recoilNow+d.recoil,10.f);
  pushEvent(m,EventType::Shot,shooter,-1,(float)wid,0,eye); sfx(ed,d.sound,eye);
  float body[kMaxCombatants]={}, head[kMaxCombatants]={}; bool bolt=wid==kBolt;
  for(int p=0;p<d.pellets;p++){
    const Vec3 dir=perturb(m,aim,spread); const Trace t=traceRay(ed,m,shooter,eye,dir,d.range,bolt); const bool hit=t.victim>=0;
    fxShot(ed,m,shooter,eye,dir,t.pos,hit);
    if(hit&&t.victim<(int)m.c.size()&&t.victim<kMaxCombatants){ const float dmg=d.damage*falloff(d,t.dist); (t.head?head:body)[t.victim]+=dmg; fxImpact(ed,t.pos,dir*-1.f,t.head?1:0); }
    else if(t.barrier){ gadgetBarrierDamage(m,-2-t.victim,d.damage*falloff(d,t.dist)); fxImpact(ed,t.pos,dir*-1.f,2); } else if(t.dist<d.range) fxImpact(ed,t.pos,dir*-1.f,0); }
  for(int i=0;i<(int)m.c.size()&&i<kMaxCombatants;i++){ if(body[i]>0.f) damage(ed,m,i,body[i],false,shooter,wid); if(head[i]>0.f) damage(ed,m,i,head[i],true,shooter,wid); }
  return true; }

bool weaponReload(Editor& ed,Match& m,int who){
  if(!shooterOk(m,who)) return false; Combatant& c=m.c[who]; const int wid=activeWeapon(c); const WeaponDef& d=kW[wid]; if(d.cls==WeaponClass::Melee) return false;
  if(c.reloadLeft>0.f||c.useLeft>0.f) return false; const int a=c.inv.active; if(a<0||a>=kWeaponSlots) return false;
  if(c.inv.mag[a]>=d.mag||c.inv.ammo[(int)d.ammo]<=0) return false;
  c.reloadLeft=d.reloadSec; pushEvent(m,EventType::Reload,who,-1,d.reloadSec,0,c.pos); sfx(ed,"reload",c.pos,.8f); return true; }

void weaponTick(Editor& ed,Match& m,float dt){
  if(!(dt>0.f)||!std::isfinite(dt)) return;
  for(int i=0;i<(int)m.c.size();i++){ Combatant& c=m.c[i]; c.fireCd=std::max(0.f,c.fireCd-dt); c.recoilNow=std::max(0.f,c.recoilNow-6.f*dt);
    if(c.state!=CState::Alive){ c.reloadLeft=0.f; c.firing=false; continue; }
    const int wid=activeWeapon(c); const WeaponDef& d=kW[wid]; if(c.recoilNow<=0.f||!c.firing) c.spreadNow=spreadFor(d,c)+.25f*c.recoilNow;
    if(c.reloadLeft>0.f){ c.reloadLeft-=dt; if(c.reloadLeft<=0.f){ c.reloadLeft=0.f; const int a=c.inv.active;
        if(a>=0&&a<kWeaponSlots&&d.cls!=WeaponClass::Melee){ const int take=std::min(d.mag-c.inv.mag[a],c.inv.ammo[(int)d.ammo]); if(take>0){ c.inv.mag[a]+=take; c.inv.ammo[(int)d.ammo]-=take; } pushEvent(m,EventType::Reload,i,-1,0.f,1,c.pos); } } continue; }
    if(c.firing&&c.fireCd<=0.f){ if(d.cls!=WeaponClass::Melee&&c.inv.active>=0&&c.inv.active<kWeaponSlots&&c.inv.mag[c.inv.active]<=0) weaponReload(ed,m,i); else weaponFire(ed,m,i); } }
}
} }
