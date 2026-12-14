// Madero Royale HUD data (G06): the royale.status json (phase, timers, zone, player vitals, inventory, kill feed, minimap), the hud layout merge and the royale.hud.* actions.
// Everything here is read-only over the Match: no wall clock, no RNG, no engine calls except the item/weapon tables (nullptr tolerant). Every number written is finite
// (fin()), every string is valid UTF-8 and bounded (utf8Clean()). Strings are Spanish (rioplatense, voseo). Schema: docs/ROYALE_DESIGN.md + docs/game/UI.md.
#include "Editor.h"
#include "RoyaleTypes.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
namespace nx::editor { namespace royale {
// ---- helpers (declared again by tests/royale_hud_tests.cpp; not part of RoyaleTypes.h) -------------------------------------------------------------
std::string hudUtf8Clean(const std::string& s,size_t maxBytes);
std::string hudClock(float secs);
void hudMinimapUV(const MapMarkers& mk,float x,float z,float& u,float& v);
Json hudStatusBuild(const Match& m,const Json* meta);
const char* hudPhaseName(MatchPhase p); const char* hudStateName(CState s); const char* hudRarityName(Rarity r);
namespace {
double fin(double v){ return std::isfinite(v)?v:0.0; }
double clamp01(double v){ v=fin(v); return v<0?0:(v>1?1:v); }
Json num(double v){ return Json(fin(v)); }
Json num3(double v){ return Json(std::round(fin(v)*1000.0)/1000.0); }
Json num1(double v){ return Json(std::round(fin(v)*10.0)/10.0); }
bool validIdx(const Match& m,int i){ return i>=0&&(size_t)i<m.c.size(); }
std::string combName(const Match& m,int i){
  if(!validIdx(m,i)) return "Alguien"; if(i==m.human&&m.c[i].human) return "Vos"; char b[32]; std::snprintf(b,sizeof b,"Bot %02d",i); return b; }
Json colorFor(Rarity r){ switch(r){ case Rarity::Uncommon: return Json("#34c759"); case Rarity::Rare: return Json("#4aa3ff"); case Rarity::Epic: return Json("#bf5af2"); default: return Json("#ffffff"); } }
Rarity safeRarity(Rarity r){ return (uint8_t)r>(uint8_t)Rarity::Epic?Rarity::Common:r; }
double dist2d(Vec3 a,Vec3 b){ const double dx=fin(a.x)-fin(b.x), dz=fin(a.z)-fin(b.z); return std::sqrt(dx*dx+dz*dz); }
// plane progress 0..1: assumption (documented in CONTRACT_PROPOSALS): PlanePath::t is the distance flown in metres, length the path length in metres.
double planeProgress(const PlanePath& p){ const double len=fin(p.length); if(len<=1e-6) return 0.0; return clamp01(fin(p.t)/len); }
}
const char* hudPhaseName(MatchPhase p){ switch(p){ case MatchPhase::Lobby: return "lobby"; case MatchPhase::Plane: return "plane"; case MatchPhase::Playing: return "playing"; case MatchPhase::Ended: return "ended"; default: return "idle"; } }
const char* hudStateName(CState s){ switch(s){ case CState::Waiting: return "waiting"; case CState::InPlane: return "plane"; case CState::Falling: return "falling"; case CState::Gliding: return "gliding"; case CState::Alive: return "alive"; case CState::Downed: return "downed"; case CState::Dead: return "dead"; } return "waiting"; }
const char* hudRarityName(Rarity r){ switch(safeRarity(r)){ case Rarity::Uncommon: return "uncommon"; case Rarity::Rare: return "rare"; case Rarity::Epic: return "epic"; default: return "common"; } }
// valid UTF-8 only (invalid bytes -> U+FFFD), control characters -> space, cut at a code point boundary to at most maxBytes bytes (a cut text ends in "…").
std::string hudUtf8Clean(const std::string& s,size_t maxBytes){
  std::string out; out.reserve(std::min(s.size(),maxBytes)); size_t i=0; bool cut=false; const size_t budget=maxBytes>=4?maxBytes-3:maxBytes;   // room for the 3-byte ellipsis
  std::string tmp; size_t cutAt=std::string::npos;
  while(i<s.size()){
    const unsigned char c=(unsigned char)s[i]; size_t n=1; uint32_t cp=0xFFFD; bool ok=false;
    if(c<0x80){ cp=c; ok=true; }
    else if(c>=0xC2&&c<=0xDF&&i+1<s.size()&&((unsigned char)s[i+1]&0xC0)==0x80){ cp=((c&0x1Fu)<<6)|((unsigned char)s[i+1]&0x3Fu); n=2; ok=true; }
    else if(c>=0xE0&&c<=0xEF&&i+2<s.size()&&((unsigned char)s[i+1]&0xC0)==0x80&&((unsigned char)s[i+2]&0xC0)==0x80){ cp=((c&0x0Fu)<<12)|(((unsigned char)s[i+1]&0x3Fu)<<6)|((unsigned char)s[i+2]&0x3Fu); n=3; ok=cp>=0x800&&!(cp>=0xD800&&cp<=0xDFFF); }
    else if(c>=0xF0&&c<=0xF4&&i+3<s.size()&&((unsigned char)s[i+1]&0xC0)==0x80&&((unsigned char)s[i+2]&0xC0)==0x80&&((unsigned char)s[i+3]&0xC0)==0x80){ cp=((c&0x07u)<<18)|(((unsigned char)s[i+1]&0x3Fu)<<12)|(((unsigned char)s[i+2]&0x3Fu)<<6)|((unsigned char)s[i+3]&0x3Fu); n=4; ok=cp>=0x10000&&cp<=0x10FFFF; }
    std::string piece; if(!ok){ piece="\xEF\xBF\xBD"; n=1; } else if(cp<0x20||cp==0x7F){ piece=" "; } else piece=s.substr(i,n);
    if(cutAt==std::string::npos&&out.size()+piece.size()>budget) cutAt=out.size();
    if(out.size()+piece.size()>maxBytes){ cut=true; break; }
    out+=piece; i+=n;
  }
  if(cut||(cutAt!=std::string::npos&&i<s.size())){ if(cutAt!=std::string::npos&&maxBytes>=4){ out.resize(cutAt); out+="\xE2\x80\xA6"; } }
  return out;
}
std::string hudClock(float secs){ int s=(int)std::floor(fin(secs)); if(s<0) s=0; if(s>5999) s=5999; char b[16]; std::snprintf(b,sizeof b,"%d:%02d",s/60,s%60); return b; }
// map metres -> minimap unit square. u: 0 = west (mapMin.x) .. 1 = east; v: 0 = north (mapMax.z, top of the screen) .. 1 = south (mapMin.z). Clamped to [0,1]; degenerate bounds -> centre.
void hudMinimapUV(const MapMarkers& mk,float x,float z,float& u,float& v){
  const double w=fin(mk.mapMax.x)-fin(mk.mapMin.x), d=fin(mk.mapMax.z)-fin(mk.mapMin.z);
  u=(float)(w>1e-6?clamp01((fin(x)-fin(mk.mapMin.x))/w):0.5); v=(float)(d>1e-6?clamp01(1.0-(fin(z)-fin(mk.mapMin.z))/d):0.5); }
namespace {
MapMarkers boundsOf(const Match& m){ MapMarkers b=m.map; const double w=fin(b.mapMax.x)-fin(b.mapMin.x), d=fin(b.mapMax.z)-fin(b.mapMin.z); if(w<=1e-6||d<=1e-6){ b.mapMin={0,0,0}; b.mapMax={600,0,450}; } return b; }
Json marker(const MapMarkers& mk,float x,float z,const char* kind){
  float u,v; hudMinimapUV(mk,x,z,u,v); Json j=Json::object(); j.set("x",num1(x)); j.set("z",num1(z)); j.set("kind",kind); j.set("u",num3(u)); j.set("v",num3(v)); return j; }
Json circleJson(const MapMarkers& mk,float cx,float cz,float r){   // centre as u,v and the radius as a fraction of the map width
  float u,v; hudMinimapUV(mk,cx,cz,u,v); const double w=std::max(1.0,fin(mk.mapMax.x)-fin(mk.mapMin.x)); Json j=Json::object(); j.set("u",num3(u)); j.set("v",num3(v)); j.set("r",num3(std::max(0.0,fin(r))/w)); return j; }
std::string feedText(const Match& m,const KillFeedEntry& e){
  if(!e.text.empty()) return e.text;
  const std::string k=combName(m,e.killer), v=combName(m,e.victim); const WeaponDef* wd=e.weapon>=0?weaponDef(e.weapon):nullptr; std::string with=wd&&wd->name?std::string(" con ")+wd->name:"";
  if(e.victim==m.human&&e.killer>=0) return k+" te eliminó"+with; if(e.killer==m.human) return "Eliminaste a "+v+with+(e.head?" (cabezazo)":""); if(e.killer<0) return v+" cayó fuera de la zona";
  return k+" eliminó a "+v+with; }
const char* eventName(EventType t){ switch(t){ case EventType::Shot: return "shot"; case EventType::Hit: return "hit"; case EventType::Kill: return "kill"; case EventType::Down: return "down"; case EventType::Revive: return "revive"; case EventType::Pickup: return "pickup"; case EventType::Reload: return "reload"; case EventType::Heal: return "heal"; case EventType::Gadget: return "gadget"; case EventType::Explosion: return "explosion"; case EventType::ZoneShrink: return "zone.shrink"; case EventType::ZoneWarn: return "zone.warn"; case EventType::PlaneJump: return "plane.jump"; case EventType::Land: return "land"; case EventType::Win: return "win"; case EventType::Lose: return "lose"; case EventType::Ping: return "ping"; case EventType::Emote: return "emote"; } return "unknown"; }
}
// ---------------------------------------------------------------- the status json
Json hudStatusBuild(const Match& m,const Json* meta){
  Json j=Json::object(); j.set("ok",true); j.set("phase",hudPhaseName(m.phase)); j.set("t",num1(m.time));
  const bool hasMe=validIdx(m,m.human); const Combatant* me=hasMe?&m.c[(size_t)m.human]:nullptr;
  int alive=m.aliveCount<0?0:m.aliveCount; j.set("alive",alive); j.set("total",(int)m.c.size()); j.set("kills",me?me->kills:0);
  int placement=me&&me->placement>0?me->placement:(me&&me->state!=CState::Dead&&alive>0?alive:0); j.set("placement",placement);
  const MapMarkers mk=boundsOf(m);
  // player
  Json jm=Json::object(); const Vec3 mp=me?me->pos:Vec3{0,0,0}; const float yaw=me?(float)fin(me->yaw):0.f;
  jm.set("hp",num1(me?std::max(0.0,fin(me->hp)):0.0)); jm.set("hpMax",num1(me?std::max(1.0,fin(me->hpMax)):100.0)); jm.set("state",me?hudStateName(me->state):"waiting");
  jm.set("armor",num1(me?me->inv.armorHp:0.f)); jm.set("armorLevel",me?std::max(0,std::min(3,me->inv.armorLevel)):0); jm.set("helmet",num1(me?me->inv.helmetHp:0.f)); jm.set("helmetLevel",me?std::max(0,std::min(3,me->inv.helmetLevel)):0);
  jm.set("x",num1(mp.x)); jm.set("y",num1(mp.y)); jm.set("z",num1(mp.z)); jm.set("yaw",num3(yaw)); jm.set("fwdX",num3(-std::sin(yaw))); jm.set("fwdZ",num3(-std::cos(yaw)));
  Json ws=Json::array(); int active=0; float reloading=0.f;
  if(me){ active=std::max(0,std::min(kWeaponSlots-1,me->inv.active));
    for(int s=0;s<kWeaponSlots;s++){ const int id=me->inv.weapon[s]; if(id<0) continue; const WeaponDef* d=weaponDef(id); Json w=Json::object(); w.set("slot",s); w.set("id",id); w.set("key",d&&d->key?d->key:"arma"); w.set("name",hudUtf8Clean(d&&d->name?d->name:"Arma",48));
      w.set("rarity",hudRarityName(d?d->rarity:Rarity::Common)); w.set("color",colorFor(d?d->rarity:Rarity::Common)); const bool melee=d&&d->cls==WeaponClass::Melee;
      w.set("mag",melee?0:std::max(0,me->inv.mag[s])); w.set("magSize",melee||!d?0:std::max(0,d->mag)); int ai=d?(int)d->ammo:-1; w.set("ammoReserve",(melee||ai<0||ai>=kAmmoTypes)?0:std::max(0,me->inv.ammo[ai])); w.set("melee",melee); ws.push(w); }
    if(me->reloadLeft>0.f){ const WeaponDef* d=weaponDef(me->inv.weapon[active]); const double tot=d?fin(d->reloadSec):0.0; reloading=tot>1e-3?(float)clamp01(1.0-fin(me->reloadLeft)/tot):0.5f; } }
  jm.set("weapons",ws); jm.set("active",active); jm.set("reloading",num3(reloading));
  { Json h=Json::object(); h.set("venda",me?std::max(0,me->inv.heal[0]):0); h.set("botiquin",me?std::max(0,me->inv.heal[1]):0); h.set("mate",me?std::max(0,me->inv.heal[2]):0); jm.set("heal",h);
    Json g=Json::object(); g.set("frag",me?std::max(0,me->inv.gadget[0]):0); g.set("humo",me?std::max(0,me->inv.gadget[1]):0); g.set("flash",me?std::max(0,me->inv.gadget[2]):0); g.set("barrera",me?std::max(0,me->inv.gadget[3]):0); jm.set("gadgets",g);
    Json a=Json::object(); static const char* an[kAmmoTypes]={"pistola","smg","fusil","escopeta","francotirador"}; for(int i=0;i<kAmmoTypes;i++) a.set(an[i],me?std::max(0,me->inv.ammo[i]):0); jm.set("ammo",a); }
  { float using_=0.f; if(me&&me->useLeft>0.f){ const ItemDef* d=me->useItem>=0?itemDef(me->useItem):nullptr; const double tot=d?fin(d->useSec):0.0; using_=tot>1e-3?(float)clamp01(1.0-fin(me->useLeft)/tot):0.f; } jm.set("using",num3(using_)); }
  jm.set("crouching",me?me->crouching:false); jm.set("aiming",me?me->aiming:false);
  j.set("me",jm);
  // zone
  const Zone& z=m.zone; Json jz=Json::object(); jz.set("cx",num1(z.center.x)); jz.set("cz",num1(z.center.z)); jz.set("r",num1(std::max(0.0,fin(z.radius)))); jz.set("nextCx",num1(z.nextCenter.x)); jz.set("nextCz",num1(z.nextCenter.z)); jz.set("nextR",num1(std::max(0.0,fin(z.nextRadius))));
  double secs=0.0; { const int cnt=zonePhaseCount(); if(cnt>0&&!z.finalPhase){ const int idx=std::max(0,std::min(cnt-1,z.shrinking?z.phase-1:z.phase)); const ZonePhase& pd=zonePhaseDef(idx); secs=std::max(0.0,fin(z.shrinking?pd.shrinkSec:pd.waitSec)-fin(z.phaseT)); } }
  jz.set("secsLeft",num1(secs)); jz.set("clock",hudClock((float)secs)); jz.set("shrinking",z.shrinking); jz.set("finalPhase",z.finalPhase); jz.set("phase",std::max(0,z.phase)); jz.set("dmg",num1(std::max(0.0,fin(z.dmgPerSec))));
  const double dz=me?dist2d(mp,z.center)-fin(z.radius):0.0; jz.set("playerDist",num1(dz)); jz.set("inside",dz<=0.0);   // metres to the circle edge, <=0 inside (same meaning as zoneDistOutside, computed here so the HUD never depends on another module)
  jz.set("distToNext",num1(me?dist2d(mp,z.nextCenter)-fin(z.nextRadius):0.0)); jz.set("warn",!z.shrinking&&!z.finalPhase&&secs>0.0&&secs<=15.0);
  j.set("zone",jz);
  // plane
  Json jp=Json::object(); { const PlanePath& p=m.plane; const double pr=planeProgress(p); const double dx=fin(p.end.x)-fin(p.start.x), dzv=fin(p.end.z)-fin(p.start.z), l=std::sqrt(dx*dx+dzv*dzv); const double dxn=l>1e-6?dx/l:0.0, dzn=l>1e-6?dzv/l:1.0;
    jp.set("x",num1(fin(p.start.x)+dx*pr)); jp.set("z",num1(fin(p.start.z)+dzv*pr)); jp.set("dirX",num3(dxn)); jp.set("dirZ",num3(dzn)); jp.set("active",p.active&&m.phase==MatchPhase::Plane); jp.set("canJump",p.active&&me&&me->state==CState::InPlane&&m.phase==MatchPhase::Plane);
    jp.set("startX",num1(p.start.x)); jp.set("startZ",num1(p.start.z)); jp.set("endX",num1(p.end.x)); jp.set("endZ",num1(p.end.z)); jp.set("progress",num3(pr)); jp.set("height",num1(p.height)); }
  j.set("plane",jp);
  // loot within 3 m (sorted by distance, at most 6)
  Json near=Json::array();
  if(me&&(me->state==CState::Alive||me->state==CState::Downed)){ std::vector<std::pair<double,size_t>> hits; for(size_t i=0;i<m.items.size();i++){ const GroundItem& g=m.items[i]; if(!g.alive) continue; const double d=dist2d(g.pos,mp); if(d<=3.0&&std::fabs(fin(g.pos.y)-fin(mp.y))<=4.0) hits.push_back({d,i}); }
    std::stable_sort(hits.begin(),hits.end(),[](const std::pair<double,size_t>& a,const std::pair<double,size_t>& b){ return a.first<b.first; });
    for(size_t k=0;k<hits.size()&&k<6;k++){ const GroundItem& g=m.items[hits[k].second]; const ItemDef* d=g.item>=0?itemDef(g.item):nullptr; Json n=Json::object(); n.set("index",(int)hits[k].second); n.set("key",d&&d->key?d->key:"objeto"); n.set("name",hudUtf8Clean(d&&d->name?d->name:"Objeto",48));
      n.set("rarity",hudRarityName(d?d->rarity:Rarity::Common)); n.set("kind",d?(int)d->kind:0); n.set("amount",std::max(1,g.amount)); n.set("dist",num1(hits[k].first)); near.push(n); } }
  j.set("nearby",near);
  // kill feed: chronological (oldest first), last 5, text cut at 96 bytes
  Json feed=Json::array(); { std::vector<const KillFeedEntry*> es; for(const KillFeedEntry& e:m.feed) es.push_back(&e); std::stable_sort(es.begin(),es.end(),[](const KillFeedEntry* a,const KillFeedEntry* b){ return fin(a->t)<fin(b->t); });
    const size_t from=es.size()>5?es.size()-5:0; for(size_t i=from;i<es.size();i++){ Json f=Json::object(); f.set("t",num1(es[i]->t)); f.set("text",hudUtf8Clean(feedText(m,*es[i]),96)); f.set("mine",es[i]->killer==m.human||es[i]->victim==m.human); f.set("head",es[i]->head); feed.push(f); } }
  j.set("feed",feed);
  // events of the last 1.5 s (this builder is const: the owner of the match drains the list)
  Json evs=Json::array(); { size_t n=0; for(size_t i=m.events.size();i-->0&&n<16;){ const Event& e=m.events[i]; if(fin(e.t)<fin(m.time)-1.5) continue; Json x=Json::object(); x.set("type",eventName(e.type)); x.set("a",e.a); x.set("b",e.b); x.set("value",num3(e.value)); x.set("extra",e.extra); x.set("x",num1(e.pos.x)); x.set("z",num1(e.pos.z)); x.set("t",num3(e.t)); evs.push(x); n++; }
    std::reverse(const_cast<std::vector<Json>&>(evs.items()).begin(),const_cast<std::vector<Json>&>(evs.items()).end()); }
  j.set("events",evs);
  { Json c=Json::object(); c.set("yaw",num3(yaw)); c.set("deg",num1(std::fmod(std::fmod((double)yaw*180.0/3.14159265358979323846,360.0)+360.0,360.0))); j.set("compass",c); }
  // minimap: unit-square coordinates (u,v) next to the map metres; zone rings, plane path, me, allies, loot within 45 m (rare ones flagged); never bots (no wallhack)
  Json mm=Json::object(); mm.set("size",num1(std::max(1.0,fin(mk.mapMax.x)-fin(mk.mapMin.x)))); mm.set("sizeZ",num1(std::max(1.0,fin(mk.mapMax.z)-fin(mk.mapMin.z)))); mm.set("minX",num1(mk.mapMin.x)); mm.set("minZ",num1(mk.mapMin.z)); mm.set("maxX",num1(mk.mapMax.x)); mm.set("maxZ",num1(mk.mapMax.z));
  mm.set("zone",circleJson(mk,z.center.x,z.center.z,z.radius)); mm.set("nextZone",circleJson(mk,z.nextCenter.x,z.nextCenter.z,z.nextRadius));
  { Json pl=Json::object(); float u0,v0,u1,v1; hudMinimapUV(mk,m.plane.start.x,m.plane.start.z,u0,v0); hudMinimapUV(mk,m.plane.end.x,m.plane.end.z,u1,v1); pl.set("u0",num3(u0)); pl.set("v0",num3(v0)); pl.set("u1",num3(u1)); pl.set("v1",num3(v1)); pl.set("active",m.plane.active&&m.phase==MatchPhase::Plane); mm.set("plane",pl); }
  Json mks=Json::array(); const size_t kMaxMarkers=48;
  if(me){ Json s=marker(mk,mp.x,mp.z,"me"); s.set("yaw",num3(yaw)); mks.push(s); }
  if(jp["active"].asBool()) mks.push(marker(mk,(float)jp["x"].asNumber(),(float)jp["z"].asNumber(),"plane"));
  if(me) for(size_t i=0;i<m.c.size()&&mks.size()<kMaxMarkers;i++){ const Combatant& c=m.c[i]; if((int)i==m.human||c.team!=me->team||c.state==CState::Dead||c.state==CState::Waiting) continue; mks.push(marker(mk,c.pos.x,c.pos.z,c.state==CState::Downed?"downed":"ally")); }
  if(me&&(me->state==CState::Alive||me->state==CState::Downed)){ std::vector<std::pair<double,size_t>> L; for(size_t i=0;i<m.items.size();i++){ const GroundItem& g=m.items[i]; if(!g.alive) continue; const double d=dist2d(g.pos,mp); if(d<=45.0) L.push_back({d,i}); }
    std::stable_sort(L.begin(),L.end(),[](const std::pair<double,size_t>& a,const std::pair<double,size_t>& b){ return a.first<b.first; });
    for(size_t k=0;k<L.size()&&mks.size()<kMaxMarkers;k++){ const GroundItem& g=m.items[L[k].second]; const ItemDef* d=g.item>=0?itemDef(g.item):nullptr; const bool rare=d&&(uint8_t)d->rarity>=(uint8_t)Rarity::Rare; mks.push(marker(mk,g.pos.x,g.pos.z,rare?"rare":"loot")); } }
  mm.set("markers",mks); j.set("minimap",mm);
  // texts (rioplatense)
  Json tx=Json::object(); std::string banner, hint;
  switch(m.phase){
    case MatchPhase::Lobby: banner="Preparando la partida…"; hint="Ya salimos"; break;
    case MatchPhase::Plane: banner="Saltá cuando quieras"; hint=jp["canJump"].asBool()?"Tocá SALTAR para tirarte":"Esperá en el avión"; break;
    case MatchPhase::Playing: banner=""; hint=me&&me->state==CState::Downed?"Estás caído: esperá que te revivan":(me&&(me->state==CState::Falling||me->state==CState::Gliding)?"Planeá hacia tierra: apuntá a un galpón":(!near.items().empty()?"Tocá USAR para agarrar":"")); break;
    case MatchPhase::Ended: banner=m.humanWon?"¡CAMPEÓN DE MADERO!":"Te eliminaron"; hint=m.humanWon?"¡Ganaste la partida!":"Mejor suerte la próxima"; break;
    default: banner=""; hint=""; break; }
  std::string zt; if(m.phase==MatchPhase::Playing){ if(z.finalPhase) zt="Zona final"; else if(z.shrinking) zt="La zona se está cerrando"; else zt="La zona se cierra en "+hudClock((float)secs); if(me&&dz>0.0&&(me->state==CState::Alive||me->state==CState::Downed)){ char b[64]; std::snprintf(b,sizeof b,"¡Estás fuera de la zona! -%d por segundo",(int)std::lround(std::max(0.0,fin(z.dmgPerSec)))); zt=b; } }
  tx.set("banner",banner); tx.set("hint",hint); tx.set("zone",zt); { char b[48]; std::snprintf(b,sizeof b,"Vivos %d",alive); tx.set("alive",std::string(b)); std::snprintf(b,sizeof b,"Bajas %d",me?me->kills:0); tx.set("kills",std::string(b)); } j.set("texts",tx);
  if(m.phase==MatchPhase::Ended){ Json r=Json::object(); r.set("won",m.humanWon); r.set("placement",placement>0?placement:(m.humanWon?1:std::max(1,alive))); r.set("kills",me?me->kills:0); int xp=0, coins=0; if(meta&&meta->isObject()){ const Json& lr=(*meta)["lastResult"].isObject()?(*meta)["lastResult"]:*meta; xp=std::max(0,lr["xp"].asInt(0)); coins=std::max(0,lr["coins"].asInt(0)); }
    r.set("xp",xp); r.set("coins",coins); r.set("title",m.humanWon?"¡CAMPEÓN DE MADERO!":"Fin de la partida"); r.set("duration",hudClock(m.endT>0.f?m.endT:m.time)); j.set("result",r); }
  return j;
}
Json hudStatus(Editor& ed,const Match& m){ Json meta; const bool ended=m.phase==MatchPhase::Ended; if(ended) meta=metaStatus(ed); return hudStatusBuild(m,ended?&meta:nullptr); }
// ---------------------------------------------------------------- layout merge (hud.json screen "royale.main" for the generic widget renderer + live values)
static Json TW(const char* id,const char* text,const char* anchor,int x,int y,int w,int h,const char* color){ Json j=Json::object(); j.set("id",id); j.set("type","text"); j.set("text",text); j.set("color",color); j.set("anchor",anchor); j.set("x",x); j.set("y",y); j.set("w",w); j.set("h",h); j.set("visible",true); return j; }
static Json BW(const char* id,const char* label,const char* bind,const char* maxb,const char* color,const char* anchor,int x,int y,int w,int h){ Json j=Json::object(); j.set("id",id); j.set("type","bar"); j.set("label",label); j.set("bind",bind); j.set("max",maxb); j.set("color",color); j.set("anchor",anchor); j.set("x",x); j.set("y",y); j.set("w",w); j.set("h",h); j.set("visible",true); return j; }
void hudMerge(Editor&,const Match& m,Json& layout){
  if(!layout.isObject()) return; const Json st=hudStatusBuild(m,nullptr); Json v=layout["values"].isObject()?layout["values"]:Json::object();
  const Json& me=st["me"]; const Json& z=st["zone"]; const Json& tx=st["texts"];
  v.set("rHp",me["hp"]); v.set("rHpMax",me["hpMax"]); v.set("rArmor",me["armor"]); v.set("rAlive",st["alive"]); v.set("rKills",st["kills"]); v.set("rAliveText",tx["alive"]); v.set("rKillsText",tx["kills"]); v.set("rZoneText",tx["zone"]); v.set("rBanner",tx["banner"]); v.set("rHint",tx["hint"]);
  v.set("rPhase",st["phase"]); v.set("rZoneClock",z["clock"]); v.set("rZoneDist",z["playerDist"]); layout.set("values",v);
  Json screens=layout["screens"].isArray()?layout["screens"]:Json::array(); bool has=false; for(const Json& s:screens.items()) if(s["id"].asString()=="royale.main") has=true;
  if(!has){ Json sc=Json::object(); sc.set("id","royale.main"); sc.set("name","Royale: HUD principal"); sc.set("visible",m.phase!=MatchPhase::Idle); Json w=Json::array();
    w.push(BW("rhp","bar","hp","hpMax","#35c759","bottomLeft",12,-120,200,14)); w.push(TW("ralive","{rAliveText}  ·  {rKillsText}","topRight",-12,34,220,20,"#ffffff")); w.push(TW("rzone","{rZoneText}","top",0,34,260,20,"#64d2ff")); w.push(TW("rbanner","{rBanner}","center",0,-80,320,32,"#ffd60a")); w.push(TW("rhint","{rHint}","bottomCenter",0,-150,300,20,"#ffffff"));
    // the widget renderer binds by value name: rhp binds to hp/hpMax, so point it at the royale values
    { Json& b=const_cast<std::vector<Json>&>(w.items())[0]; b.set("bind","rHp"); b.set("max","rHpMax"); }
    sc.set("widgets",w); screens.push(sc); layout.set("screens",screens); }
}
// ---------------------------------------------------------------- actions: royale.hud.status (full status, idle object without a match), royale.hud.minimap (only the minimap part)
void registerRoyaleHudActions(Editor& ed){
  royaleReg(ed,"royale.hud.status","Royale: estado del HUD",[&ed](const Json&)->Json{ Match* m=royaleMatch(ed); if(!m){ Match idle; return hudStatusBuild(idle,nullptr); } return hudStatus(ed,*m); });
  royaleReg(ed,"royale.hud.minimap","Royale: minimapa",[&ed](const Json&)->Json{ Match idle; Match* m=royaleMatch(ed); const Json s=hudStatusBuild(m?*m:idle,nullptr); Json r=Json::object(); r.set("ok",true); r.set("minimap",s["minimap"]); r.set("compass",s["compass"]); return r; });
}
} }
