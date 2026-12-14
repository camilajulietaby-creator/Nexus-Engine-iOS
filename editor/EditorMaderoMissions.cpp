// Madero Express: ALL game rules (shift clock, orders, tips, economy, stamina/mate, collectibles, reputation, HUD data, save). Rules live in C++ (see docs/MADERO_GAMEPLAY.md).
// Self-contained: Editor::MaderoGame owns the state; the Editor only forwards the Play frame (maderoFrame), the HUD merge and the madero.* actions. Deterministic (own RNG, no clocks).
#include "Editor.h"
#include "../engine/core/Json.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
namespace nx::editor {
namespace fs=std::filesystem;
namespace {
Json okJ(){ Json j=Json::object(); j.set("ok",true); return j; }
Json errJ(const std::string& e){ Json j=Json::object(); j.set("ok",false); j.set("error",e); return j; }
struct Rng{ uint64_t s=1; void seed(uint64_t v){ s=v*0x9E3779B97F4A7C15ull+0x1234567ull; next(); next(); }
  uint32_t next(){ s+=0x9E3779B97F4A7C15ull; uint64_t z=s; z=(z^(z>>30))*0xBF58476D1CE4E5B9ull; z=(z^(z>>27))*0x94D049BB133111EBull; z^=z>>31; return (uint32_t)(z>>16); }
  float f(){ return (float)(next()&0xFFFFFF)/16777216.f; } int range(int n){ return n<=1?0:(int)(next()%(uint32_t)n); } };
struct UpDef{ const char* id; const char* name; const char* desc; int levels; int price[2]; };
const UpDef kUps[]={
  {"zapatillas","Zapatillas de running","Corrés un 10% más rápido por nivel.",2,{6000,16000}},
  {"termo","Termo y mate","El mate te recupera el aguante más rápido y llevás termo (mate a pedido).",2,{5000,14000}},
  {"mochila","Mochila de reparto","Un pedido más a la vez por nivel y la comida no se moja con la lluvia.",2,{9000,22000}},
  {"bici","Bicicleta","Mucho más rápida y no gasta aguante. No entra a los galpones.",1,{28000,0}} };
const UpDef* upDef(const std::string& id){ for(const UpDef& u:kUps) if(id==u.id) return &u; return nullptr; }
const double kGoals[]={8000,10000,12000,14500,17500};
const float kRangeLo[]={40,80,140,200}, kRangeHi[]={170,260,380,700}, kTierMul[]={1.f,1.15f,1.35f,1.6f}, kFragileP[]={0.f,.25f,.3f,.35f}, kHotP[]={.35f,.4f,.45f,.5f};
double goalFor(int day){ if(day<=5) return kGoals[std::max(1,day)-1]; return std::round(kGoals[4]*(1.0+.2*(day-5))/100.0)*100.0; }
std::string pesosTxt(long long v){ std::string d=std::to_string(v<0?-v:v), o; int c=0; for(int i=(int)d.size()-1;i>=0;i--){ o.insert(o.begin(),d[i]); if(++c%3==0&&i>0) o.insert(o.begin(),'.'); } return std::string(v<0?"-":"")+"$ "+o; }
std::string clockTxt(float h){ int m=(int)std::floor(h*60.f+.5f); char b[16]; std::snprintf(b,sizeof b,"%02d:%02d",(m/60)%24,m%60); return b; }
std::string timeTxt(float s){ int t=std::max(0,(int)std::ceil(s)); char b[16]; std::snprintf(b,sizeof b,"%d:%02d",t/60,t%60); return b; }
std::string starsTxt(int n){ std::string s; for(int i=0;i<5;i++) s+=i<n?"★":"☆"; return s; }
float xzDist(const Vec3& a,const Vec3& b){ const float dx=a.x-b.x, dz=a.z-b.z; return std::sqrt(dx*dx+dz*dz); }
bool fin(float v){ return std::isfinite(v); }
}
struct Editor::MaderoGame {
  struct Marker{ std::string name,label; Vec3 p{}; };
  struct Cfg{ float shiftMinutes=14.f; float offerEvery=7.f, offerLife=75.f, pickupR=4.f, dropR=4.f, shopR=10.f, mateR=2.5f, cardR=3.f, stickR=2.5f; bool autoStart=true, shopNeedsNear=true;
    float refSpeed=4.f, sprintDrain=16.f, regen=12.f, mateGain=45.f, mateCd=120.f; uint64_t seed=20240; } cfg;
  enum class Ph{Idle,Shift,Summary}; enum class St{Offered,Accepted,Carried,Done,Expired,Stolen,Lost,Cancelled};
  struct Order{ int id=0, pick=0, drop=0, tier=1, diff=1; float dist=0, limit=60, tLeft=0, age=0, pickT=0, heat=1, shake=0, stolenT=0; bool fragile=false, hot=false, intact=true; int bumps=0; double base=0, paid=0, tip=0; St st=St::Offered; };
  struct Profile{ long long pesos=0; int day=1, rep=100, shifts=0, deliveries=0; long long lifetime=0; std::map<std::string,int> up; std::set<std::string> cards, stickers; bool campaign=false; } pf;
  struct Shift{ float clockMin=0, offerT=0; long long earned=0, tips=0, spent=0, bonus=0; int delivered=0, expired=0, stolen=0, intactN=0, cardsN=0, stickersN=0; double goal=0; std::string outcome, grade; bool reached=false; int charges=0; } sh;
  Editor& ed; Rng rng; Ph ph=Ph::Idle; std::vector<Marker> picks, drops, shops, mates, cards, stickers; std::vector<float> mateCd; std::vector<Order> orders; int nextId=1;
  Vec3 pos{}, prev{}; bool havePrev=false, devSprint=false, wasRun=false, rain=false, bridgeOpen=false, bike=false, interior=false, lock=false, sprinting=false; float speed=0, still=0, stamina=100, bridgeWarn=0, msgT=0, speedMult=1.f; std::string msg; std::vector<Json> events; std::string lastSaveErr;
  explicit MaderoGame(Editor& e):ed(e){ rng.seed(cfg.seed); }
  // ---------------------------------------------------------------------------------------------------------------------------- derived values
  int lvl(const char* id)const{ auto it=pf.up.find(id); return it==pf.up.end()?0:it->second; }
  int stars()const{ return std::max(0,std::min(5,pf.rep/100)); } int tier()const{ const int s=stars(); return 1+(s>=2)+(s>=3)+(s>=4); }
  int capacity()const{ return 2+lvl("mochila"); } bool owns(const char* id)const{ return lvl(id)>0; } bool onBike()const{ return bike&&owns("bici")&&!interior; }
  float staminaMax()const{ return 100.f; } float secPerGameMin()const{ return std::max(.05f,cfg.shiftMinutes*60.f/840.f); } float hours()const{ return 8.f+sh.clockMin/60.f; }
  float regenRate()const{ return cfg.regen*(1.f+.35f*lvl("termo")); } int thermosMax()const{ return lvl("termo")==0?0:(lvl("termo")==1?3:5); }
  float computeSpeedMult()const{ float m=1.f+.1f*lvl("zapatillas"); if(onBike()) m*=1.6f; if(rain&&lvl("mochila")==0) m*=.95f; return m; }
  bool rush()const{ const float h=hours(); return (h>=12.f&&h<14.5f)||h>=20.f; }
  int active()const{ int n=0; for(const Order& o:orders) if(o.st==St::Accepted||o.st==St::Carried||o.st==St::Stolen) n++; return n; }
  bool haveMarkers()const{ return !picks.empty()&&!drops.empty(); }
  void say(const std::string& m,float t=4.f){ msg=m; msgT=t; }
  void event(const char* kind,const std::string& what="",double v=0){ Json e=Json::object(); e.set("kind",kind); e.set("what",what); e.set("value",v); e.set("clock",clockTxt(hours())); events.push_back(e); if(events.size()>64) events.erase(events.begin()); }
  // ---------------------------------------------------------------------------------------------------------------------------- markers
  static bool nameParts(const std::string& n,const char* word,std::string* label){
    const size_t L=std::char_traits<char>::length(word); if(n.compare(0,L,word)!=0) return false; if(n.size()>L&&n[L]!=' ') return false;
    std::string r=n.substr(L); const size_t d=r.find(" - "); if(d!=std::string::npos) r=r.substr(d+3); while(!r.empty()&&r.front()==' ') r.erase(r.begin()); if(label) *label=r; return true; }
  void scan(){
    picks.clear(); drops.clear(); shops.clear(); mates.clear(); cards.clear(); stickers.clear();
    for(ObjectId id:ed.w_.allIds()){ const Object* o=ed.w_.find(id); if(!o||o->name.empty()) continue; Marker m; m.name=o->name; m.p=ed.w_.worldTransform(id).position; std::string l;
      if(nameParts(o->name,"Pedido",&l)){ m.label=l; picks.push_back(m); } else if(nameParts(o->name,"Entrega",&l)){ m.label=l; drops.push_back(m); }
      else if(o->name.compare(0,6,"Taller")==0){ m.label="Taller"; shops.push_back(m); } else if(nameParts(o->name,"Mate",&l)&&!l.empty()&&std::isdigit((unsigned char)l[0])){ m.label=l; mates.push_back(m); }
      else if(nameParts(o->name,"Postal",&l)){ m.label=l; cards.push_back(m); } else if(nameParts(o->name,"Figurita",&l)){ m.label=l; stickers.push_back(m); } }
    mateCd.assign(mates.size(),0.f);
    for(ObjectId id:ed.w_.allIds()){ const Object* o=ed.w_.find(id); if(o&&o->player){ cfg.refSpeed=std::max(1.f,o->player->runSpeed); break; } } }
  // ---------------------------------------------------------------------------------------------------------------------------- position / player
  Vec3 playerPos()const{ return ed.rig_&&ed.rig_->active()?ed.rig_->feet():pos; }
  const Marker* nearestShop(float* d=nullptr)const{ const Marker* b=nullptr; float bd=1e9f; for(const Marker& m:shops){ const float x=xzDist(m.p,pos); if(x<bd){ bd=x; b=&m; } } if(d) *d=bd; return b; }
  // ---------------------------------------------------------------------------------------------------------------------------- orders
  Order* find(int id){ for(Order& o:orders) if(o.id==id) return &o; return nullptr; }
  int count(St s)const{ int n=0; for(const Order& o:orders) if(o.st==s) n++; return n; }
  int occupied()const{ int n=0; for(const Order& o:orders) if(o.st==St::Accepted||o.st==St::Carried||o.st==St::Stolen) n++; return n; }
  bool generate(){
    if(!haveMarkers()) return false; const int t=tier(); Order o; o.id=nextId; o.tier=t; const int pi=rng.range((int)picks.size());
    std::vector<int> c; int bestK=0; float bestGap=1e9f;
    for(int k=0;k<(int)drops.size();k++){ const float d=xzDist(picks[pi].p,drops[k].p); bool dup=false; for(const Order& q:orders) if((q.st==St::Offered||q.st==St::Accepted||q.st==St::Carried)&&q.pick==pi&&q.drop==k) dup=true; if(dup) continue;
      if(d>=kRangeLo[t-1]&&d<=kRangeHi[t-1]) c.push_back(k); const float gap=d<kRangeLo[t-1]?kRangeLo[t-1]-d:(d>kRangeHi[t-1]?d-kRangeHi[t-1]:0.f); if(gap<bestGap){ bestGap=gap; bestK=k; } }
    o.pick=pi; o.drop=c.empty()?bestK:c[rng.range((int)c.size())]; o.dist=xzDist(picks[pi].p,drops[o.drop].p); if(o.dist<1.f) o.dist=1.f;
    o.fragile=rng.f()<kFragileP[t-1]; o.hot=rng.f()<kHotP[t-1];
    o.limit=20.f+1.45f*o.dist/(.85f*cfg.refSpeed); o.tLeft=o.limit; o.age=0;
    double b=(350.0+3.4*o.dist)*kTierMul[t-1]*(o.fragile?1.2:1.0)*(o.hot?1.1:1.0)*(rush()?1.2:1.0); o.base=std::round(b/10.0)*10.0;
    o.diff=std::max(1,std::min(5,(int)(1.f+o.dist/110.f+(o.fragile?1.f:0.f)+(o.hot?.5f:0.f)))); o.st=St::Offered; nextId++; orders.push_back(o); event("offer",picks[pi].label+" -> "+drops[o.drop].label,o.base); return true; }
  int boardSize()const{ return std::min(6,2+tier()+1); }
  void fillBoard(){ while(count(St::Offered)<boardSize()&&generate()){} }
  Json acceptOrder(int id){
    if(ph!=Ph::Shift) return errJ("No hay jornada en curso."); Order* o=find(id); if(!o||o->st!=St::Offered) return errJ("Ese pedido ya no está disponible.");
    if(occupied()>=capacity()) return errJ("Tenés la mochila llena ("+std::to_string(capacity())+" pedidos)."); o->st=St::Accepted; const float d=xzDist(pos,picks[o->pick].p); o->pickT=45.f+1.6f*d/(.85f*cfg.refSpeed*std::max(.5f,speedMult));
    event("accept",picks[o->pick].label,o->id); say("Aceptaste: "+picks[o->pick].label+". Andá a buscarlo."); Json j=okJ(); j.set("id",o->id); j.set("order",orderJson(*o)); return j; }
  void finish(Order& o,St s){ o.st=s; }
  void tipAndPay(Order& o){
    const float f=std::max(0.f,std::min(1.f,(o.tLeft/o.limit-.2f)/.7f)); double tip=(.6*o.base*f)+(o.intact?.25*o.base:0.0);
    if(o.hot) tip*=.4+.6*o.heat; if(rain&&lvl("mochila")==0) tip*=.85; o.tip=std::round(tip/10.0)*10.0; o.paid=o.base+o.tip;
    pf.pesos+=(long long)o.paid; sh.earned+=(long long)o.paid; sh.tips+=(long long)o.tip; sh.delivered++; pf.deliveries++; if(o.intact) sh.intactN++;
    pf.rep=std::min(500,pf.rep+10+(o.intact?5:0)+(int)(5.f*f)); o.st=St::Done; event("delivered",drops[o.drop].label,o.paid); say("¡Entregado! "+pesosTxt((long long)o.paid)+(o.tip>0?" (propina "+pesosTxt((long long)o.tip)+")":"")); }
  void fail(Order& o,St s,int repLoss,const char* why){ o.st=s; pf.rep=std::max(0,pf.rep-repLoss); if(s==St::Expired||s==St::Stolen||s==St::Lost) sh.expired+=(s==St::Expired?1:0); if(s==St::Lost) sh.stolen++; event(why,drops[o.drop].label); }
  Json dropOrder(int id){ Order* o=find(id); if(!o||(o->st!=St::Accepted&&o->st!=St::Carried)) return errJ("No tenés ese pedido."); o->st=St::Cancelled; pf.rep=std::max(0,pf.rep-5); event("cancel",picks[o->pick].label); say("Cancelaste el pedido."); return okJ(); }
  // ---------------------------------------------------------------------------------------------------------------------------- events from the world (ambient agent / collisions)
  void bump(){ for(Order& o:orders) if(o.st==St::Carried){ o.bumps++; if(o.fragile||o.bumps>2) o.intact=false; } event("bump"); if(count(St::Carried)) say("¡Cuidado! El pedido se golpeó."); }
  bool gullTheft(){ Order* v=nullptr; for(Order& o:orders) if(o.st==St::Carried&&(!v||o.hot||v->id<o.id)&&!(v&&v->hot&&!o.hot)) v=&o; if(!v||ph!=Ph::Shift) return false; v->st=St::Stolen; v->stolenT=20.f; v->intact=false; event("gull.theft",picks[v->pick].label,v->id); say("¡Una gaviota te robó el pedido! Correla."); return true; }
  bool gullReturned(){ bool any=false; for(Order& o:orders) if(o.st==St::Stolen){ o.st=St::Carried; any=true; event("gull.recovered",picks[o.pick].label,o.id); say("¡Recuperaste el pedido!"); } return any; }
  // ---------------------------------------------------------------------------------------------------------------------------- shift
  Json startShift(const Json& a){
    if(ph==Ph::Shift) return errJ("Ya hay una jornada en curso."); if(!haveMarkers()) return errJ("No hay marcadores de pedido/entrega en la escena.");
    if(a["minutes"].isNumber()) cfg.shiftMinutes=std::max(.2f,std::min(60.f,a["minutes"].asFloat())); if(a["seed"].isNumber()) cfg.seed=(uint64_t)std::max(0.0,a["seed"].asNumber()); if(a["day"].isNumber()) pf.day=std::max(1,std::min(99,a["day"].asInt()));
    sh=Shift(); sh.goal=goalFor(pf.day); sh.charges=thermosMax(); orders.clear(); nextId=1; stamina=staminaMax(); lock=false; bike=false; msg.clear(); msgT=0; still=0; std::fill(mateCd.begin(),mateCd.end(),0.f);
    rng.seed(cfg.seed^((uint64_t)pf.day*7919ull)^((uint64_t)pf.shifts*104729ull)); ph=Ph::Shift; fillBoard(); sh.offerT=cfg.offerEvery; pf.shifts++; hideScreens(); showScreen("madero.main",true);
    event("shift.start","",pf.day); say("Arranca la jornada "+std::to_string(pf.day)+". Meta: "+pesosTxt((long long)sh.goal)); Json j=okJ(); j.set("day",pf.day); j.set("goal",sh.goal); j.set("offers",count(St::Offered)); return j; }
  Json endShift(bool timeUp){
    if(ph!=Ph::Shift) return errJ("No hay jornada en curso.");
    for(Order& o:orders){ if(o.st==St::Carried||o.st==St::Stolen){ fail(o,St::Expired,10,"expired"); } else if(o.st==St::Accepted||o.st==St::Offered) o.st=St::Cancelled; }
    sh.reached=(double)sh.earned>=sh.goal; if(sh.reached){ sh.bonus=(long long)(std::round(sh.goal*.1/10.0)*10.0); pf.pesos+=sh.bonus; pf.rep=std::min(500,pf.rep+15); sh.outcome="goal"; } else { pf.rep=std::max(0,pf.rep-10); sh.outcome="failed"; }
    const double r=sh.goal>0?(double)sh.earned/sh.goal:0.0; sh.grade=r>=1.6?"S":r>=1.25?"A":r>=1.0?"B":r>=.6?"C":"D"; pf.lifetime+=sh.earned;
    if(sh.reached){ if(pf.day>=5) pf.campaign=true; pf.day=std::min(99,pf.day+1); } ph=Ph::Summary; event("shift.end",sh.outcome,(double)sh.earned); (void)timeUp; save(nullptr); showSummary(); Json j=summaryJson(); j.set("ok",true); return j; }
  void abandon(){ if(ph!=Ph::Shift) return; for(Order& o:orders) if(o.st==St::Offered||o.st==St::Accepted||o.st==St::Carried||o.st==St::Stolen) o.st=St::Cancelled; ph=Ph::Idle; save(nullptr); }
  // ---------------------------------------------------------------------------------------------------------------------------- tick
  void tick(float dt){
    if(!fin(dt)||dt<=0.f) return; dt=std::min(dt,.25f); const Vec3 p=playerPos(); if(!fin(p.x)||!fin(p.y)||!fin(p.z)) return;
    if(havePrev){ speed=xzDist(p,prev)/dt; if(speed>40.f) speed=0.f; const float vy=(p.y-prev.y)/dt; if(ph==Ph::Shift&&vy<-9.f&&vy>-60.f&&count(St::Carried)) bump(); } else speed=0.f; prev=p; havePrev=true; pos=p;
    still=speed<.4f?still+dt:0.f; if(msgT>0.f){ msgT-=dt; if(msgT<=0.f) msg.clear(); } if(bridgeWarn>0.f) bridgeWarn=std::max(0.f,bridgeWarn-dt);
    // stamina: sprint drains, everything else regenerates; at 0 the player walks until 25 is back. The bike has no stamina.
    const bool moving=speed>.6f; bool want=false; if(ed.rig_&&ed.rig_->active()) want=ed.rig_->speedNow()>ed.rig_->sprintThreshold(); else want=devSprint&&moving;
    sprinting=false; if(onBike()){ lock=false; stamina=std::min(staminaMax(),stamina+regenRate()*dt); }
    else { if(want&&!lock&&stamina>0.f){ sprinting=true; stamina=std::max(0.f,stamina-cfg.sprintDrain*dt); } else stamina=std::min(staminaMax(),stamina+regenRate()*dt); if(stamina<=.5f){ if(!lock) event("stamina.empty"); lock=true; } else if(stamina>=25.f) lock=false; }
    speedMult=computeSpeedMult(); if(ed.rig_&&ed.rig_->active()){ ed.rig_->setSpeedScale(speedMult); ed.rig_->setSprintLock(lock&&!onBike()); }
    for(size_t i=0;i<mates.size();i++){ if(mateCd[i]>0.f) mateCd[i]=std::max(0.f,mateCd[i]-dt); else if(stamina<=90.f&&xzDist(pos,mates[i].p)<=cfg.mateR&&std::fabs(pos.y-mates[i].p.y)<6.f){ stamina=std::min(staminaMax(),stamina+cfg.mateGain); mateCd[i]=cfg.mateCd; lock=stamina<25.f&&lock; event("mate",mates[i].name); say("¡Un matecito! Aguante recuperado."); } }
    collect(); if(ph!=Ph::Shift) return;
    sh.clockMin+=dt/secPerGameMin(); const bool sprintHeld=sprinting;
    for(Order& o:orders){
      if(o.st==St::Offered){ o.age+=dt; if(o.age>=cfg.offerLife) o.st=St::Cancelled; }
      else if(o.st==St::Accepted){ o.pickT-=dt; if(o.pickT<=0.f){ o.st=St::Cancelled; pf.rep=std::max(0,pf.rep-5); event("pickup.late",picks[o.pick].label); say("Perdiste el pedido de "+picks[o.pick].label+"."); } else if(xzDist(pos,picks[o.pick].p)<=cfg.pickupR&&std::fabs(pos.y-picks[o.pick].p.y)<6.f){ o.st=St::Carried; o.tLeft=o.limit; o.heat=1.f; event("pickup",picks[o.pick].label,o.id); say("Retiraste el pedido. Llevalo a "+drops[o.drop].label+"."); } }
      else if(o.st==St::Carried){ o.tLeft-=dt; if(o.hot){ const float cool=o.limit*1.3f*(lvl("mochila")>0?1.4f:1.f)/(rain&&lvl("mochila")==0?1.4f:1.f); o.heat=std::max(0.f,o.heat-dt/cool); }
        if(o.fragile&&sprintHeld){ o.shake+=dt; if(o.shake>8.f&&o.intact){ o.intact=false; say("El pedido frágil se zarandeó de tanto correr."); } }
        if(o.tLeft<=0.f){ fail(o,St::Expired,20,"expired"); say("Se te acabó el tiempo: pedido perdido."); } else if(xzDist(pos,drops[o.drop].p)<=cfg.dropR&&std::fabs(pos.y-drops[o.drop].p.y)<6.f) tipAndPay(o); }
      else if(o.st==St::Stolen){ o.stolenT-=dt; if(o.stolenT<=0.f){ fail(o,St::Lost,10,"gull.lost"); say("La gaviota se llevó el pedido."); } } }
    orders.erase(std::remove_if(orders.begin(),orders.end(),[](const Order& o){ return o.st==St::Cancelled; }),orders.end());
    sh.offerT-=dt*(rush()?1.4f:1.f); if(sh.offerT<=0.f){ sh.offerT=cfg.offerEvery; if(count(St::Offered)<boardSize()) generate(); }
    // keep the history short: finished orders are only needed for the summary counters
    { int fin_=0; for(const Order& o:orders) if(o.st==St::Done||o.st==St::Expired||o.st==St::Lost) fin_++; if(fin_>24){ int rm=fin_-24; orders.erase(std::remove_if(orders.begin(),orders.end(),[&](const Order& o){ if(rm>0&&(o.st==St::Done||o.st==St::Expired||o.st==St::Lost)){ rm--; return true; } return false; }),orders.end()); } }
    if(sh.clockMin>=840.f){ sh.clockMin=840.f; endShift(true); } }
  void collect(){
    bool dirty=false;
    for(const Marker& m:cards){ if(pf.cards.count(m.name)||xzDist(pos,m.p)>cfg.cardR||std::fabs(pos.y-m.p.y)>6.f) continue; pf.cards.insert(m.name); pf.pesos+=600; sh.cardsN++; dirty=true; event("postcard",m.label,600); say("¡Postal encontrada! "+m.label+" (+$ 600)");
      if((int)pf.cards.size()==cardTotal()){ pf.pesos+=4000; say("¡Completaste las postales! (+$ 4.000)"); event("postcards.complete","",4000); } }
    for(const Marker& m:stickers){ if(pf.stickers.count(m.name)||xzDist(pos,m.p)>cfg.stickR||std::fabs(pos.y-m.p.y)>6.f) continue; pf.stickers.insert(m.name); pf.pesos+=150; sh.stickersN++; dirty=true; event("sticker",m.name,150); say("¡Figurita nueva! "+m.name+" (+$ 150)");
      if((int)pf.stickers.size()==stickerTotal()){ pf.pesos+=6000; say("¡Álbum completo! (+$ 6.000)"); event("stickers.complete","",6000); } }
    if(dirty&&ph==Ph::Shift) (void)0; }
  int cardTotal()const{ return cards.empty()?12:std::max((int)cards.size(),(int)pf.cards.size()); } int stickerTotal()const{ return stickers.empty()?30:std::max((int)stickers.size(),(int)pf.stickers.size()); }
  // ---------------------------------------------------------------------------------------------------------------------------- shop
  Json buy(const std::string& id){
    const UpDef* u=upDef(id); if(!u) return errJ("No existe ese artículo."); const int cur=lvl(u->id); if(cur>=u->levels) return errJ("Ya lo tenés al máximo.");
    if(cfg.shopNeedsNear&&ph==Ph::Shift&&!shops.empty()){ float d=0; nearestShop(&d); if(d>cfg.shopR) return errJ("Acercate al taller para comprar."); }
    const int price=u->price[cur]; if(pf.pesos<price) return errJ("No te alcanza la plata: te faltan "+pesosTxt(price-pf.pesos)+".");
    pf.pesos-=price; sh.spent+=price; pf.up[u->id]=cur+1; if(std::string(u->id)=="termo") sh.charges=thermosMax(); if(std::string(u->id)=="bici") bike=true; event("purchase",u->id,price); say("Compraste: "+std::string(u->name)); save(nullptr);
    Json j=okJ(); j.set("id",u->id); j.set("level",cur+1); j.set("price",price); j.set("pesos",(double)pf.pesos); return j; }
  Json useMate(){ if(sh.charges<=0) return errJ(thermosMax()==0?"No tenés termo.":"El termo está vacío."); if(stamina>=95.f) return errJ("Todavía tenés aguante."); sh.charges--; stamina=std::min(staminaMax(),stamina+60.f); if(stamina>=25.f) lock=false; event("mate.thermos"); Json j=okJ(); j.set("charges",sh.charges); j.set("stamina",stamina); return j; }
  Json toggleBike(){ if(!owns("bici")) return errJ("Todavía no tenés bici."); if(!bike&&interior) return errJ("No podés entrar con la bici."); bike=!bike; Json j=okJ(); j.set("bike",bike); return j; }
  // ---------------------------------------------------------------------------------------------------------------------------- JSON
  std::string lab(const std::string& n,bool pick)const{ (void)pick; return n; }
  Vec3 targetOf(const Order& o)const{ return o.st==St::Accepted?picks[o.pick].p:drops[o.drop].p; }
  static const char* stName(St s){ switch(s){ case St::Offered: return "offered"; case St::Accepted: return "accepted"; case St::Carried: return "carried"; case St::Done: return "done"; case St::Expired: return "expired"; case St::Stolen: return "stolen"; case St::Lost: return "lost"; default: return "cancelled"; } }
  Json orderJson(const Order& o)const{
    Json j=Json::object(); j.set("id",o.id); j.set("state",stName(o.st)); j.set("pickup",picks[o.pick].name); j.set("pickupLabel",picks[o.pick].label); j.set("drop",drops[o.drop].name); j.set("dropLabel",drops[o.drop].label);
    j.set("routeDistance",o.dist); j.set("tier",o.tier); j.set("difficulty",o.diff); j.set("fragile",o.fragile); j.set("hot",o.hot); j.set("basePay",o.base); j.set("timeLimit",o.limit); j.set("intact",o.intact); j.set("heat",o.heat);
    j.set("timeLeft",o.st==St::Offered?cfg.offerLife-o.age:(o.st==St::Accepted?o.pickT:(o.st==St::Stolen?o.stolenT:o.tLeft))); j.set("paid",o.paid); j.set("tip",o.tip);
    if(o.st==St::Accepted||o.st==St::Carried||o.st==St::Stolen){ const Vec3 t=targetOf(o); j.set("distance",xzDist(pos,t)); Json a=Json::array(); a.push(t.x); a.push(t.y); a.push(t.z); j.set("target",a); j.set("bearingDeg",std::atan2(t.x-pos.x,-(t.z-pos.z))*57.29578f); }
    return j; }
  Json ordersJson()const{ Json a=Json::array(); for(const Order& o:orders) if(o.st==St::Offered||o.st==St::Accepted||o.st==St::Carried||o.st==St::Stolen) a.push(orderJson(o)); return a; }
  Json shopJson()const{ Json a=Json::array(); for(const UpDef& u:kUps){ const int l=lvl(u.id); Json x=Json::object(); x.set("id",u.id); x.set("name",u.name); x.set("desc",u.desc); x.set("level",l); x.set("maxLevel",u.levels); x.set("price",l>=u.levels?0:u.price[l]); x.set("affordable",l<u.levels&&pf.pesos>=u.price[l]); x.set("maxed",l>=u.levels); a.push(x); } return a; }
  Json summaryJson()const{ Json j=Json::object(); j.set("day",sh.goal>0?(int)(pf.day-(sh.reached?1:0)):pf.day); j.set("goal",sh.goal); j.set("earned",(double)sh.earned); j.set("tips",(double)sh.tips); j.set("bonus",(double)sh.bonus); j.set("deliveries",sh.delivered); j.set("expired",sh.expired); j.set("stolen",sh.stolen); j.set("intact",sh.intactN);
    j.set("postcards",sh.cardsN); j.set("stickers",sh.stickersN); j.set("spent",(double)sh.spent); j.set("outcome",sh.outcome); j.set("reached",sh.reached); j.set("grade",sh.grade); j.set("stars",stars()); j.set("pesos",(double)pf.pesos); j.set("nextDay",pf.day); j.set("nextGoal",goalFor(pf.day)); j.set("campaignDone",pf.campaign); return j; }
  Json collectionJson()const{ Json j=Json::object(); Json pc=Json::array(); for(const Marker& m:cards){ Json x=Json::object(); x.set("name",m.name); x.set("label",m.label); x.set("got",pf.cards.count(m.name)>0); pc.push(x); } j.set("postcards",pc); j.set("postcardsGot",(int)pf.cards.size()); j.set("postcardsTotal",cardTotal());
    j.set("stickersGot",(int)pf.stickers.size()); j.set("stickersTotal",stickerTotal()); return j; }
  Json statusJson()const{
    Json j=Json::object(); j.set("ok",true); j.set("phase",ph==Ph::Idle?"idle":ph==Ph::Shift?"shift":"summary"); j.set("day",pf.day); j.set("goal",ph==Ph::Idle||ph==Ph::Summary?goalFor(pf.day):sh.goal); j.set("earned",(double)sh.earned); j.set("pesos",(double)pf.pesos); j.set("clockHours",hours()); j.set("clock",clockTxt(hours())); j.set("shiftMinutes",cfg.shiftMinutes);
    j.set("stars",stars()); j.set("reputation",pf.rep); j.set("tier",tier()); j.set("capacity",capacity()); j.set("stamina",stamina); j.set("staminaMax",staminaMax()); j.set("staminaLocked",lock); j.set("sprinting",sprinting); j.set("speedMult",speedMult); j.set("bike",onBike()); j.set("ownsBike",owns("bici"));
    j.set("thermos",sh.charges); j.set("rush",ph==Ph::Shift&&rush()); j.set("rain",rain); j.set("bridgeOpen",bridgeOpen); j.set("bridgeWarning",bridgeWarn); j.set("stillSeconds",still); j.set("carryingFood",count(St::Carried)>0); j.set("seed",(double)cfg.seed); { Json pp=Json::array(); pp.push(pos.x); pp.push(pos.y); pp.push(pos.z); j.set("player",pp); }
    Json up=Json::object(); for(const UpDef& u:kUps) up.set(u.id,lvl(u.id)); j.set("upgrades",up); j.set("orders",ordersJson()); j.set("shop",shopJson()); j.set("collection",collectionJson());
    Json m=Json::object(); m.set("pickups",(int)picks.size()); m.set("drops",(int)drops.size()); m.set("shops",(int)shops.size()); m.set("mates",(int)mates.size()); m.set("postcards",(int)cards.size()); m.set("stickers",(int)stickers.size()); j.set("markers",m);
    j.set("deliveries",sh.delivered); j.set("expired",sh.expired); j.set("tips",(double)sh.tips); j.set("message",msg); j.set("lifetimeDeliveries",pf.deliveries); j.set("campaignDone",pf.campaign); return j; }
  // ---------------------------------------------------------------------------------------------------------------------------- save / load (Madero/save.json, versioned)
  std::string savePath()const{ return ed.project_.abs("Madero/save.json"); }
  Json saveJson()const{ Json j=Json::object(); j.set("version",1); j.set("pesos",(double)pf.pesos); j.set("day",pf.day); j.set("rep",pf.rep); j.set("shifts",pf.shifts); j.set("deliveries",pf.deliveries); j.set("lifetime",(double)pf.lifetime); j.set("campaign",pf.campaign);
    Json up=Json::object(); for(auto& kv:pf.up) up.set(kv.first,kv.second); j.set("upgrades",up); Json c=Json::array(); for(auto& s:pf.cards) c.push(s); j.set("postcards",c); Json s=Json::array(); for(auto& x:pf.stickers) s.push(x); j.set("stickers",s); return j; }
  bool save(std::string* err){ if(!ed.project_.isOpen()){ if(err) *err="open a project first"; return false; } std::error_code ec; fs::create_directories(ed.project_.abs("Madero"),ec); std::ofstream out(savePath()); if(!out){ if(err) *err="could not write Madero/save.json"; return false; } out<<saveJson().dump(1); return true; }
  bool applySave(const Json& j,std::string* err){
    if(!j.isObject()||!j["version"].isNumber()){ if(err) *err="save file is not valid"; return false; } if(j["version"].asInt()!=1){ if(err) *err="unsupported save version "+std::to_string(j["version"].asInt()); return false; }
    Profile n; n.pesos=(long long)std::max(0.0,std::min(1e9,j["pesos"].asNumber(0))); n.day=std::max(1,std::min(99,j["day"].asInt(1))); n.rep=std::max(0,std::min(500,j["rep"].asInt(100))); n.shifts=std::max(0,j["shifts"].asInt(0)); n.deliveries=std::max(0,j["deliveries"].asInt(0));
    n.lifetime=(long long)std::max(0.0,std::min(1e12,j["lifetime"].asNumber(0))); n.campaign=j["campaign"].asBool(false);
    for(auto& m:j["upgrades"].members()){ const UpDef* u=upDef(m.first); if(u) n.up[u->id]=std::max(0,std::min(u->levels,m.second.asInt())); }
    for(auto& x:j["postcards"].items()) if(x.isString()) n.cards.insert(x.asString()); for(auto& x:j["stickers"].items()) if(x.isString()) n.stickers.insert(x.asString()); pf=n; return true; }
  bool load(std::string* err){
    if(!ed.project_.isOpen()){ if(err) *err="open a project first"; return false; } std::ifstream in(savePath()); if(!in){ if(err) *err="no save file"; return false; } std::stringstream ss; ss<<in.rdbuf(); Json j; std::string pe;
    if(!Json::parse(ss.str(),j,&pe)){ if(err) *err="save file is corrupt: "+pe; return false; } return applySave(j,err); }
  // ---------------------------------------------------------------------------------------------------------------------------- HUD layout (screens in Hud/hud.json) and values
  static Json mkText(const char* id,const char* text,const char* anchor,int x,int y,int w,int h,const char* color="#ffffff"){ Json j=Json::object(); j.set("id",id); j.set("type","text"); j.set("text",text); j.set("color",color); j.set("anchor",anchor); j.set("x",x); j.set("y",y); j.set("w",w); j.set("h",h); j.set("visible",true); return j; }
  static Json mkBar(const char* id,const char* label,const char* bind,const char* mx,const char* color,const char* anchor,int x,int y,int w,int h){ Json j=Json::object(); j.set("id",id); j.set("type","bar"); j.set("label",label); j.set("bind",bind); j.set("max",mx); j.set("color",color); j.set("anchor",anchor); j.set("x",x); j.set("y",y); j.set("w",w); j.set("h",h); j.set("visible",true); return j; }
  static Json mkBtn(const char* id,const char* text,const char* action,Json args,const char* anchor,int x,int y,int w,int h){ Json j=Json::object(); j.set("id",id); j.set("type","button"); j.set("text",text); j.set("action",action); j.set("args",args); j.set("anchor",anchor); j.set("x",x); j.set("y",y); j.set("w",w); j.set("h",h); j.set("visible",true); return j; }
  static Json screenArgs(const char* id,bool v){ Json a=Json::object(); a.set("id",id); a.set("value",v); return a; }
  static Json idArgs(const char* k,int v){ Json a=Json::object(); a.set(k,v); return a; }
  static Json strArgs(const char* k,const char* v){ Json a=Json::object(); a.set(k,v); return a; }
  static Json layout(){
    Json scs=Json::array(); auto screen=[&](const char* id,const char* name,bool vis,Json w){ Json s=Json::object(); s.set("id",id); s.set("name",name); s.set("visible",vis); s.set("widgets",w); scs.push(s); };
    { Json w=Json::array(); w.push(mkText("pesos","{pesosText}","topLeft",12,34,200,22,"#ffd60a")); w.push(mkText("stars","{starsText}  {rushText}","topLeft",12,58,220,18,"#ffb340"));
      w.push(mkBar("stamina","Aguante","stamina","staminaMax","#34c759","topLeft",12,80,200,14)); w.push(mkText("mateTxt","{mateText}","topLeft",12,98,200,16,"#bef264"));
      w.push(mkText("clock","{clockText}","topRight",-12,34,150,22,"#ffffff")); w.push(mkText("goal","{goalText}","topRight",-12,58,240,34,"#64d2ff")); w.push(mkText("bridge","{bridgeText}","topRight",-12,96,240,34,"#ff9f0a"));
      for(int i=1;i<=4;i++){ const std::string id="ord"+std::to_string(i), t="{ord"+std::to_string(i)+"}"; w.push(mkText(id.c_str(),t.c_str(),"topLeft",12,122+(i-1)*36,320,34,"#e9f5ff")); }
      w.push(mkText("toast","{msg}","bottomCenter",0,-70,420,34,"#ffffff"));
      w.push(mkBtn("btnBoard","Pedidos","hud.screen",screenArgs("madero.board",true),"bottomLeft",12,-12,80,36)); w.push(mkBtn("btnShop","Taller","hud.screen",screenArgs("madero.shop",true),"bottomLeft",98,-12,80,36));
      w.push(mkBtn("btnCol","Colección","hud.screen",screenArgs("madero.collection",true),"bottomLeft",184,-12,90,36)); w.push(mkBtn("btnMate","Mate","madero.mate.use",Json::object(),"bottomRight",-12,-12,70,36)); w.push(mkBtn("btnBike","Bici","madero.bike.toggle",Json::object(),"bottomRight",-88,-12,70,36));
      screen("madero.main","Madero: HUD principal",true,w); }
    { Json w=Json::array(); w.push(mkText("t","Pedidos disponibles  ·  mochila {bagText}","center",0,-150,380,24,"#ffd60a"));
      for(int i=1;i<=6;i++){ const std::string a="offer"+std::to_string(i), t="{offer"+std::to_string(i)+"}", b="acc"+std::to_string(i); w.push(mkText(a.c_str(),t.c_str(),"center",-40,-118+(i-1)*40,300,34,"#e9f5ff")); w.push(mkBtn(b.c_str(),"Aceptar","madero.accept",idArgs("slot",i),"center",150,-118+(i-1)*40,80,32)); }
      w.push(mkBtn("close","Cerrar","hud.screen",screenArgs("madero.board",false),"center",0,130,120,34)); screen("madero.board","Madero: pedidos",false,w); }
    { Json w=Json::array(); w.push(mkText("t","Taller · {pesosText}","center",0,-150,380,24,"#ffd60a")); w.push(mkText("note","{shopNote}","center",0,-124,380,20,"#ff9f0a"));
      const char* ids[]={"zapatillas","termo","mochila","bici"};
      for(int i=0;i<4;i++){ const std::string a="shop"+std::to_string(i+1), t="{shop"+std::to_string(i+1)+"}", b="buy"+std::to_string(i+1); w.push(mkText(a.c_str(),t.c_str(),"center",-40,-96+i*50,300,44,"#e9f5ff")); w.push(mkBtn(b.c_str(),"Comprar","madero.shop.buy",strArgs("id",ids[i]),"center",150,-96+i*50,80,34)); }
      w.push(mkBtn("close","Cerrar","hud.screen",screenArgs("madero.shop",false),"center",0,130,120,34)); screen("madero.shop","Madero: taller",false,w); }
    { Json w=Json::array(); w.push(mkText("t","Fin de la jornada {sumDay}","center",0,-160,380,26,"#ffd60a")); w.push(mkText("res","{sumOutcome}","center",0,-130,380,24,"#64d2ff"));
      const char* k[]={"{sumEarned}","{sumTips}","{sumDeliveries}","{sumLost}","{sumCollect}","{sumRep}"}; for(int i=0;i<6;i++){ const std::string id="s"+std::to_string(i+1); w.push(mkText(id.c_str(),k[i],"center",0,-96+i*24,380,22)); }
      w.push(mkText("next","{sumNext}","center",0,60,380,36,"#bef264")); w.push(mkBtn("again","Siguiente jornada","madero.shift.start",Json::object(),"center",-70,120,140,36)); w.push(mkBtn("shop","Taller","hud.screen",screenArgs("madero.shop",true),"center",70,120,100,36)); screen("madero.summary","Madero: fin de jornada",false,w); }
    { Json w=Json::array(); w.push(mkText("t","Colección","center",0,-160,380,26,"#ffd60a")); w.push(mkText("p","Postales: {cardsGot}/{cardsTotal}","center",0,-130,380,22,"#e9f5ff")); w.push(mkText("pl","{cardsList}","center",0,-104,380,120,"#cfe8ff"));
      w.push(mkText("f","Figuritas: {stickersGot}/{stickersTotal}","center",0,30,380,22,"#e9f5ff")); w.push(mkText("fn","{stickersBar}","center",0,54,380,22,"#ffb340")); w.push(mkBtn("close","Cerrar","hud.screen",screenArgs("madero.collection",false),"center",0,130,120,34)); screen("madero.collection","Madero: colección",false,w); }
    return scs; }
  void showScreen(const char* id,bool v){ for(size_t i=0;i<ed.hudScreens_.size();i++){ Json& s=const_cast<Json&>(ed.hudScreens_.at(i)); if(s["id"].asString()==id) s.set("visible",v); } }
  void hideScreens(){ for(const char* id:{"madero.board","madero.shop","madero.summary","madero.collection"}) showScreen(id,false); }
  void showSummary(){ hideScreens(); showScreen("madero.summary",true); }
  bool hasLayout()const{ for(size_t i=0;i<ed.hudScreens_.size();i++) if(ed.hudScreens_.at(i)["id"].asString()=="madero.main") return true; return false; }
  bool installHud(bool force,std::string* err=nullptr){
    ed.hudLoadLayout(); if(!force&&hasLayout()) return true; ed.hudScreens_=layout(); ed.hudLoaded_=true; if(!ed.project_.isOpen()) return true; return ed.hudSaveLayout(err); }
  static std::string arrow(float relRad){ static const char* g[]={"↑","↗","→","↘","↓","↙","←","↖"}; int k=(int)std::lround(relRad/.7853982f); k=((k%8)+8)%8; return g[k]; }
  Json values(){
    Json v=Json::object(); const Camera cam=ed.viewCamera(); Vec3 fw=cam.forward(); fw.y=0.f; const float fl=std::sqrt(fw.x*fw.x+fw.z*fw.z); if(fl>1e-4f){ fw.x/=fl; fw.z/=fl; } else fw={0,0,-1}; const Vec3 rt{-fw.z,0,fw.x};
    v.set("pesos",(double)pf.pesos); v.set("pesosText",pesosTxt(pf.pesos)); v.set("starsText",starsTxt(stars())); v.set("rushText",std::string(ph==Ph::Shift&&rush()?"Hora pico: propinas x1,2":"")); v.set("stamina",stamina); v.set("staminaMax",staminaMax());
    v.set("mateText",std::string(onBike()?"En bici: sin cansancio":(thermosMax()>0?"Mate x"+std::to_string(sh.charges):"Sin termo"))); v.set("clockText",clockTxt(hours())+(ph==Ph::Shift?"":" (fuera de turno)"));
    const double goal=ph==Ph::Shift?sh.goal:goalFor(pf.day); v.set("goalText",std::string("Jornada ")+std::to_string(pf.day)+": "+pesosTxt((long long)sh.earned)+" / "+pesosTxt((long long)goal));
    std::string bt; if(bridgeOpen) bt="Puente abierto: buscá otro cruce"; else if(bridgeWarn>0.f) bt="El puente abre en "+std::to_string((int)std::ceil(bridgeWarn))+" s"; v.set("bridgeText",bt); v.set("msg",msg);
    v.set("bagText",std::to_string(occupied())+"/"+std::to_string(capacity())); int n=0; Json markers=Json::array();
    for(int i=1;i<=4;i++) v.set("ord"+std::to_string(i),std::string(""));
    for(const Order& o:orders){ if(o.st!=St::Accepted&&o.st!=St::Carried&&o.st!=St::Stolen) continue; const Vec3 t=targetOf(o); const float d=xzDist(pos,t); const float rel=std::atan2((t.x-pos.x)*rt.x+(t.z-pos.z)*rt.z,(t.x-pos.x)*fw.x+(t.z-pos.z)*fw.z);
      std::string s; if(o.st==St::Accepted) s="Retirá en "+picks[o.pick].label; else if(o.st==St::Stolen) s="¡Gaviota! Recuperá el pedido"; else s="Entregá en "+drops[o.drop].label;
      s+="  "+std::to_string((int)std::lround(d))+" m "+arrow(rel)+"  "+timeTxt(o.st==St::Accepted?o.pickT:(o.st==St::Stolen?o.stolenT:o.tLeft)); if(o.st==St::Carried){ if(o.hot&&o.heat<.5f) s+=" (se enfría)"; if(!o.intact) s+=" (golpeado)"; }
      if(n<4) v.set("ord"+std::to_string(n+1),s); n++; Json m=Json::object(); m.set("id",o.id); m.set("label",o.st==St::Accepted?picks[o.pick].label:drops[o.drop].label); m.set("distance",d); m.set("arrow",arrow(rel)); m.set("relativeRad",rel);
      Camera c=cam; const float asp=c.aspect>0?c.aspect:(float)ed.vw_/(float)std::max<uint32_t>(1,ed.vh_); const Vec3 q{t.x,t.y+2.f,t.z}; const bool front=dot(q-c.position,c.forward())>.1f; double sx=.5,sy=.5; if(front){ const Vec3 pr=(c.proj(asp)*c.view()).project(q); sx=pr.x*.5f+.5f; sy=.5f-pr.y*.5f; }
      m.set("x",sx); m.set("y",sy); m.set("onScreen",front&&sx>=0&&sx<=1&&sy>=0&&sy<=1); markers.push(m); }
    int k=0; for(const Order& o:orders){ if(o.st!=St::Offered) continue; k++; if(k>6) break; char b[200]; std::snprintf(b,sizeof b,"%s -> %s · %d m · %s%s%s · base %s · vence %s",picks[o.pick].label.c_str(),drops[o.drop].label.c_str(),(int)std::lround(o.dist),starsTxt(o.diff).c_str(),o.fragile?" · frágil":"",o.hot?" · caliente":"",pesosTxt((long long)o.base).c_str(),timeTxt(cfg.offerLife-o.age).c_str()); v.set("offer"+std::to_string(k),std::string(b)); }
    for(int i=k+1;i<=6;i++) v.set("offer"+std::to_string(i),std::string(i==1?"No hay pedidos por ahora":""));
    for(int i=0;i<4;i++){ const UpDef& u=kUps[i]; const int l=lvl(u.id); std::string s=std::string(u.name)+" (nv "+std::to_string(l)+"/"+std::to_string(u.levels)+")\n"; s+=l>=u.levels?"Ya lo tenés al máximo":pesosTxt(u.price[l])+" · "+u.desc; v.set("shop"+std::to_string(i+1),s); }
    float sd=0; nearestShop(&sd); v.set("shopNote",std::string(ph==Ph::Shift&&cfg.shopNeedsNear&&!shops.empty()&&sd>cfg.shopR?"Acercate al taller para comprar":""));
    v.set("sumDay",std::string("(jornada ")+std::to_string(sh.goal>0?pf.day-(sh.reached?1:0):pf.day)+")"); v.set("sumOutcome",std::string(sh.reached?"¡Meta cumplida! Nota "+sh.grade:(sh.outcome.empty()?"":"No llegaste a la meta. Nota "+sh.grade)));
    v.set("sumEarned","Ganaste "+pesosTxt(sh.earned)+" de "+pesosTxt((long long)sh.goal)); v.set("sumTips","Propinas "+pesosTxt(sh.tips)+(sh.bonus>0?" · bono "+pesosTxt(sh.bonus):"")); v.set("sumDeliveries","Entregas "+std::to_string(sh.delivered)+" ("+std::to_string(sh.intactN)+" intactas)");
    v.set("sumLost","Perdidos "+std::to_string(sh.expired)+" · robados "+std::to_string(sh.stolen)); v.set("sumCollect","Postales +"+std::to_string(sh.cardsN)+" · figuritas +"+std::to_string(sh.stickersN)); v.set("sumRep","Reputación "+starsTxt(stars())+" · plata "+pesosTxt(pf.pesos));
    v.set("sumNext",std::string(pf.campaign?"¡Terminaste la campaña! Seguí laburando.":"Próxima meta: "+pesosTxt((long long)goalFor(pf.day))));
    v.set("cardsGot",(int)pf.cards.size()); v.set("cardsTotal",cardTotal()); std::string cl; for(const Marker& m:cards) cl+=std::string(pf.cards.count(m.name)?"[x] ":"[ ] ")+m.label+"   "; v.set("cardsList",cl); v.set("stickersGot",(int)pf.stickers.size()); v.set("stickersTotal",stickerTotal());
    std::string sb; const int tot=stickerTotal(), st=(int)pf.stickers.size(); for(int i=0;i<10;i++) sb+=(i*tot<st*10)?"■":"□"; v.set("stickersBar",sb); v.set("markers_",markers); return v; }
  // ---------------------------------------------------------------------------------------------------------------------------- frame hook
  void frame(float dt,bool run){
    if(!run){ if(wasRun){ wasRun=false; abandon(); } return; }
    if(!wasRun){ wasRun=true; scan(); if(haveMarkers()){ std::string e; load(&e); installHud(false); ed.hud_.faction="investigator"; if(cfg.autoStart&&ph!=Ph::Shift) startShift(Json::object()); } }
    if(haveMarkers()) tick(dt); }
};
// ====================================================================================================================================== Editor glue
void Editor::maderoFrame(float dt,bool run){ if(madero_) madero_->frame(dt,run&&playing_); }
void Editor::maderoMergeHud(Json& layout){ if(!madero_||!madero_->hasLayout()) return; Json v=layout["values"]; Json mv=madero_->values(); for(auto& m:mv.members()) if(m.first!="markers_") v.set(m.first,m.second); layout.set("values",v); layout.set("markers",mv["markers_"]); }
void Editor::maderoGullTheft(){ if(madero_) madero_->gullTheft(); } void Editor::maderoGullReturned(){ if(madero_) madero_->gullReturned(); }
void Editor::maderoBridgeWarning(float s){ if(madero_&&std::isfinite(s)){ madero_->bridgeWarn=std::max(0.f,std::min(600.f,s)); madero_->event("bridge.warn","",s); } }
void Editor::maderoSetBridgeOpen(bool o){ if(madero_){ madero_->bridgeOpen=o; if(o) madero_->bridgeWarn=0.f; madero_->event(o?"bridge.open":"bridge.close"); } }
void Editor::maderoSetRain(bool on){ if(madero_) madero_->rain=on; } void Editor::maderoBump(){ if(madero_&&madero_->ph==MaderoGame::Ph::Shift) madero_->bump(); }
bool Editor::maderoBridgeOpen()const{ return madero_&&madero_->bridgeOpen; } float Editor::maderoClockHours()const{ return madero_?madero_->hours():8.f; } bool Editor::maderoShiftActive()const{ return madero_&&madero_->ph==MaderoGame::Ph::Shift; }
void Editor::registerMaderoActions(){
  madero_=std::make_shared<MaderoGame>(*this); std::shared_ptr<MaderoGame> g=madero_;
  auto reg=[this](const char* id,const char* label,std::function<Json(const Json&)> fn){ Action a; a.id=id; a.label=label; a.menu="Madero"; a.run=std::move(fn); registerAction(std::move(a)); };
  auto need=[g]{ if(g->picks.empty()&&g->drops.empty()) g->scan(); };
  reg("madero.status","Madero: status",[g,need](const Json&){ need(); return g->statusJson(); });
  reg("madero.scan","Madero: rescan markers",[g](const Json&){ g->scan(); return g->statusJson(); });
  reg("madero.shift.start","Madero: start shift",[g,need](const Json& a){ need(); if(g->ph==MaderoGame::Ph::Idle&&!g->cfg.seed) g->cfg.seed=1; if(!g->hasLayout()) g->installHud(false); return g->startShift(a); });
  reg("madero.shift.end","Madero: end shift",[g](const Json&){ return g->endShift(false); });
  reg("madero.shift.summary","Madero: last shift summary",[g](const Json&){ Json j=g->summaryJson(); j.set("ok",true); return j; });
  reg("madero.orders","Madero: order board",[g](const Json&){ Json j=Json::object(); j.set("ok",true); j.set("orders",g->ordersJson()); j.set("capacity",g->capacity()); return j; });
  reg("madero.accept","Madero: accept an order",[g](const Json& a){ int id=a["id"].asInt(0); if(a["slot"].isNumber()){ int k=0; id=0; for(auto& o:g->orders) if(o.st==MaderoGame::St::Offered&&++k==a["slot"].asInt()){ id=o.id; break; } } return g->acceptOrder(id); });
  reg("madero.drop","Madero: cancel an order",[g](const Json& a){ return g->dropOrder(a["id"].asInt(0)); });
  reg("madero.shop.list","Madero: shop",[g](const Json&){ Json j=Json::object(); j.set("ok",true); j.set("items",g->shopJson()); j.set("pesos",(double)g->pf.pesos); return j; });
  reg("madero.shop.buy","Madero: buy",[g](const Json& a){ return g->buy(a["id"].asString()); });
  reg("madero.mate.use","Madero: drink thermos mate",[g](const Json&){ return g->useMate(); });
  reg("madero.bike.toggle","Madero: bike on/off",[g](const Json&){ return g->toggleBike(); });
  reg("madero.collection","Madero: collection",[g](const Json&){ Json j=g->collectionJson(); j.set("ok",true); return j; });
  reg("madero.events","Madero: drain events",[g](const Json&){ Json j=Json::object(); j.set("ok",true); Json e=Json::array(); for(auto& x:g->events) e.push(x); g->events.clear(); j.set("events",e); return j; });
  reg("madero.save","Madero: save",[g](const Json&){ std::string e; return g->save(&e)?okJ():errJ(e); });
  reg("madero.load","Madero: load",[g](const Json&){ std::string e; return g->load(&e)?okJ():errJ(e); });
  reg("madero.reset","Madero: new game",[g](const Json&){ g->pf=MaderoGame::Profile(); g->sh=MaderoGame::Shift(); g->orders.clear(); g->ph=MaderoGame::Ph::Idle; return okJ(); });
  reg("madero.hud.preset","Madero: install the HUD",[g](const Json&){ std::string e; return g->installHud(true,&e)?okJ():errJ(e); });
  reg("madero.config","Madero: tune",[g](const Json& a){ auto& c=g->cfg; if(a["shiftMinutes"].isNumber()) c.shiftMinutes=std::max(.2f,std::min(60.f,a["shiftMinutes"].asFloat())); if(a["autoStart"].isBool()) c.autoStart=a["autoStart"].asBool(); if(a["shopNeedsNear"].isBool()) c.shopNeedsNear=a["shopNeedsNear"].asBool();
    if(a["seed"].isNumber()) c.seed=(uint64_t)std::max(0.0,a["seed"].asNumber()); if(a["offerEvery"].isNumber()) c.offerEvery=std::max(1.f,a["offerEvery"].asFloat()); if(a["refSpeed"].isNumber()) c.refSpeed=std::max(1.f,a["refSpeed"].asFloat()); return okJ(); });
  // inputs fed by the world / ambient agent
  reg("madero.gull.theft","Madero: gull steals the order",[this](const Json&){ const bool r=madero_&&madero_->gullTheft(); Json j=okJ(); j.set("stolen",r); return j; });
  reg("madero.gull.returned","Madero: gull chase won",[this](const Json&){ const bool r=madero_&&madero_->gullReturned(); Json j=okJ(); j.set("recovered",r); return j; });
  reg("madero.bridge","Madero: bridge state",[this](const Json& a){ if(a["open"].isBool()) maderoSetBridgeOpen(a["open"].asBool()); if(a["warn"].isNumber()) maderoBridgeWarning(a["warn"].asFloat()); return okJ(); });
  reg("madero.rain","Madero: rain on/off",[this](const Json& a){ maderoSetRain(a["on"].asBool(true)); return okJ(); });
  reg("madero.bump","Madero: the order got hit",[this](const Json&){ maderoBump(); return okJ(); });
  reg("madero.interior","Madero: player inside a dock",[g](const Json& a){ g->interior=a["on"].asBool(true); if(g->interior) g->bike=false; return okJ(); });
  // headless / test helpers (the real game moves the PlayerRig)
  reg("madero.dev.teleport","Madero dev: set player position (no PlayerRig); jump:true = do not count it as movement",[g](const Json& a){ g->pos={a["x"].asFloat(),a["y"].asFloat(0),a["z"].asFloat()}; g->havePrev=a["jump"].asBool(false)?false:g->havePrev; return okJ(); });
  reg("madero.dev.sprint","Madero dev: hold sprint",[g](const Json& a){ g->devSprint=a["on"].asBool(true); return okJ(); });
  reg("madero.dev.tick","Madero dev: advance the rules",[g,need](const Json& a){ need(); const float s=a["seconds"].asFloat(.1f), st=std::max(.01f,std::min(.25f,a["step"].asFloat(.1f))); float t=0.f; int n=0; while(t<s-1e-6f&&n++<200000){ const float d=std::min(st,s-t); g->tick(d); t+=d; } return a["quiet"].asBool(false)?okJ():g->statusJson(); });
  reg("madero.dev.walkto","Madero dev: walk to x,z at the player's real speeds (sprint while stamina lasts), ticking the rules",[g,need](const Json& a){ need(); const float tx=a["x"].asFloat(), tz=a["z"].asFloat(), dt=std::max(.02f,std::min(.25f,a["dt"].asFloat(.1f))), maxS=a["maxSeconds"].asFloat(60.f); float t=0.f; bool arrived=false; g->devSprint=true; const auto ph0=g->ph;
    while(t<maxS&&g->ph==ph0){ const float dx=tx-g->pos.x, dz=tz-g->pos.z, d=std::sqrt(dx*dx+dz*dz); if(d<.5f){ arrived=true; break; } const bool run=!g->lock||g->onBike(); const float v=(run?g->cfg.refSpeed:1.5f)*std::max(.5f,g->speedMult), step=std::min(d,v*dt); g->pos={g->pos.x+dx/d*step,g->pos.y,g->pos.z+dz/d*step}; g->tick(dt); t+=dt; }
    Json j=okJ(); j.set("arrived",arrived); j.set("seconds",t); return j; });
  reg("madero.dev.give","Madero dev: add pesos",[g](const Json& a){ g->pf.pesos=std::max(0LL,std::min(1000000000LL,g->pf.pesos+(long long)std::max(-1e9,std::min(1e9,a["amount"].asNumber(1000))))); return okJ(); });
  reg("madero.dev.set","Madero dev: set a value",[g](const Json& a){ if(a["stamina"].isNumber()) g->stamina=std::max(0.f,std::min(100.f,a["stamina"].asFloat())); if(a["rep"].isNumber()) g->pf.rep=std::max(0,std::min(500,a["rep"].asInt())); if(a["day"].isNumber()) g->pf.day=std::max(1,std::min(99,a["day"].asInt())); if(a["clockMin"].isNumber()&&g->ph==MaderoGame::Ph::Shift) g->sh.clockMin=std::max(0.f,std::min(839.f,a["clockMin"].asFloat())); return okJ(); });
  registerPanel("madero",[g]{ return g->statusJson(); });
}
}
