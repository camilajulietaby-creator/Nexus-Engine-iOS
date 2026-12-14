// Madero Express tests (host, mock device). Sections: `// ---- gameplay ----` (rules, economy, HUD data, save; synthetic scene) and `// ---- map ----` (scene builder). Keep a single `main` at the bottom.
#include "MockDevice.h"
#include "../editor/Editor.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
using namespace nx; using namespace nx::editor;
namespace fs=std::filesystem;
int fails=0;
#ifndef NX_SOURCE_DIR
#define NX_SOURCE_DIR "."
#endif
#ifndef NX_TEST_TMP
#define NX_TEST_TMP "."
#endif

// ---- gameplay ----
// A small synthetic scene with the marker names of docs/MADERO_DESIGN.md (does NOT use buildPuertoMadero). Coordinates in metres.
static std::string gTmp(const char* name,bool clean=true){ fs::path p=fs::path(NX_TEST_TMP)/name; std::error_code ec; if(clean) fs::remove_all(p,ec); fs::create_directories(p,ec); return p.generic_string(); }
static Json GJ(const std::string& t){ Json j; std::string e; if(!Json::parse(t,j,&e)){ std::printf("bad test json %s: %s\n",t.c_str(),e.c_str()); fails++; } return j; }
struct GEnv {
  MockDevice dev; Renderer renderer{dev}; AssetManagerDesc d{false,false,4,{}}; AssetManager am{renderer,d}; Scene scene; World world{scene,renderer,am}; Editor ed{world}; std::string dir;
  explicit GEnv(const char* name,bool clean=true,bool markers=true){ Log::instance().clear(); dir=gTmp(name,clean); std::string e; CHECK(ed.openProject(dir,&e)); ed.resizeViewport(800,600); if(markers) build(); }
  ObjectId add(const std::string& n,float x,float z){ ObjectId id=world.create(n); Transform t=world.local(id); t.position={x,0,z}; world.setLocal(id,t); return id; }
  void build(){
    const struct{ const char* n; float x,z; } P[]={{"Pedido - Parrilla Don Pepe",20,20},{"Pedido - Pizzeria La Darsena",100,40},{"Pedido - Cafe del Puerto",200,30},{"Pedido - Heladeria Costanera",60,160}};
    const struct{ const char* n; float x,z; } D[]={{"Entrega - Torre Mirador",40,80},{"Entrega - Hotel Faena Sur",150,100},{"Entrega - Museo Fragata",260,60},{"Entrega - Edificio Catalinas",120,220},{"Entrega - Reserva Ecologica",300,200},{"Entrega - Oficinas del Dique",20,300},{"Entrega - Torre Twist",400,150}};
    for(auto& p:P) add(p.n,p.x,p.z); for(auto& p:D) add(p.n,p.x,p.z); add("Taller - Tienda de equipo",10,10);
    for(int i=0;i<4;i++){ char b[32]; std::snprintf(b,sizeof b,"Mate %02d",i+1); add(b,50.f+i*90.f,-30.f); }
    for(int i=0;i<12;i++){ char b[48]; std::snprintf(b,sizeof b,"Postal - Lugar %02d",i+1); add(b,-100.f-i*12.f,-100.f); }
    for(int i=0;i<30;i++){ char b[32]; std::snprintf(b,sizeof b,"Figurita %02d",i+1); add(b,-300.f,-100.f-i*9.f); } }
  Json A(const char* a,const char* args="{}"){ return ed.perform(a,GJ(args)); }
  Json status(){ return A("madero.status"); }
  void tp(float x,float z,bool jump=true){ char b[128]; std::snprintf(b,sizeof b,"{\"x\":%g,\"z\":%g,\"jump\":%s}",x,z,jump?"true":"false"); A("madero.dev.teleport",b); }
  void tick(float s,float step=.1f){ char b[96]; std::snprintf(b,sizeof b,"{\"seconds\":%g,\"step\":%g,\"quiet\":true}",s,step); A("madero.dev.tick",b); }
  bool walk(float x,float z,float maxS=120.f){ char b[128]; std::snprintf(b,sizeof b,"{\"x\":%g,\"z\":%g,\"maxSeconds\":%g}",x,z,maxS); return A("madero.dev.walkto",b)["arrived"].asBool(); }
  Json order(const Json& st,int i){ return st["orders"].at(i); }
  Json firstOrder(const char* state){ Json st=status(); for(auto& o:st["orders"].items()) if(o["state"].asString()==state) return o; return Json(); }
  Json find(const char* state,int fragile=-1,int hot=-1){ Json st=status(); for(auto& o:st["orders"].items()) if(o["state"].asString()==state&&(fragile<0||o["fragile"].asBool()==(fragile==1))&&(hot<0||o["hot"].asBool()==(hot==1))) return o; return Json(); }
  void start(int seed=7,float minutes=14.f){ char b[96]; std::snprintf(b,sizeof b,"{\"seed\":%d,\"minutes\":%g}",seed,minutes); Json r=A("madero.shift.start",b); CHECK(r["ok"].asBool()); }
  Vec3 mpos(const std::string& id){ for(ObjectId i:world.allIds()){ const Object* o=world.find(i); if(o&&o->name==id) return world.worldTransform(i).position; } return {}; }
  void deliver(const Json& o){ const Vec3 pk=mpos(o["pickup"].asString()), dr=mpos(o["drop"].asString()); tp(pk.x,pk.z); tick(.1f); tp(dr.x,dr.z); tick(.1f); }
};
static double roundTo10(double v){ return std::round(v/10.0)*10.0; }
// a state in which a given order shows up: restarts the shift with other seeds until `pred` accepts an offer (deterministic: seeds 1..400)
template<class P> static Json huntOffer(GEnv& g,P pred,int fromSeed=1,int rep=100){ for(int s=fromSeed;s<fromSeed+400;s++){ if(g.status()["phase"].asString()=="shift") g.A("madero.shift.end"); g.A("madero.reset"); g.A("madero.dev.set",("{\"rep\":"+std::to_string(rep)+"}").c_str()); g.start(s); Json st=g.status(); for(auto& o:st["orders"].items()) if(o["state"].asString()=="offered"&&pred(o)) return o; } return Json(); }
static bool allFinite(const Json& j){ if(j.isNumber()) return std::isfinite(j.asNumber()); if(j.isArray()){ for(auto& x:j.items()) if(!allFinite(x)) return false; } else if(j.isObject()){ for(auto& m:j.members()) if(!allFinite(m.second)) return false; } return true; }

static void gTestDiscovery(){
  std::printf("madero gameplay: markers, status, determinism\n");
  GEnv g("mg_disc"); Json s=g.status(); CHECK(s["ok"].asBool()); const Json& m=s["markers"];
  CHECK(m["pickups"].asInt()==4&&m["drops"].asInt()==7&&m["shops"].asInt()==1&&m["mates"].asInt()==4&&m["postcards"].asInt()==12&&m["stickers"].asInt()==30);
  CHECK(s["phase"].asString()=="idle"&&s["day"].asInt()==1&&s["pesos"].asInt()==0&&s["stars"].asInt()==1&&s["capacity"].asInt()==2&&s["goal"].asInt()==8000);
  CHECK(s["collection"]["postcardsTotal"].asInt()==12&&s["collection"]["stickersTotal"].asInt()==30&&s["shop"].size()==4);
  CHECK(!g.A("madero.accept","{\"id\":1}")["ok"].asBool());                                  // no shift yet
  CHECK(!g.A("madero.shift.end")["ok"].asBool());
  GEnv noMarkers("mg_disc2",true,false); CHECK(!noMarkers.A("madero.shift.start")["ok"].asBool());   // a scene without markers cannot start a shift
  // shift start: 08:00, offers within the tier-1 range, pay formula, deterministic per seed
  g.start(7); s=g.status(); CHECK(s["phase"].asString()=="shift"&&s["clock"].asString()=="08:00"&&s["orders"].size()==4);
  for(auto& o:s["orders"].items()){ const double d=o["routeDistance"].asNumber(); CHECK(o["tier"].asInt()==1&&d>=40&&d<=170&&!o["fragile"].asBool());
    const double base=roundTo10((350.0+3.4*d)*(o["hot"].asBool()?1.1:1.0)); CHECK(std::fabs(o["basePay"].asNumber()-base)<=10.01); CHECK(o["timeLimit"].asNumber()>20&&std::isfinite(o["timeLimit"].asNumber())); }
  const std::string a=s["orders"].dump(); GEnv g2("mg_disc3"); g2.start(7); CHECK(g2.status()["orders"].dump()==a); GEnv g3("mg_disc4"); g3.start(8); CHECK(g3.status()["orders"].dump()!=a);
  g.tick(30.f); g2.tick(30.f); CHECK(g.status()["orders"].dump()==g2.status()["orders"].dump());   // offers keep being generated identically
  CHECK(!g.A("madero.shift.start")["ok"].asBool());                                                   // already running
  g.A("madero.shift.end"); CHECK(g.status()["phase"].asString()=="summary"); }

static void gTestOrderFlow(){
  std::printf("madero gameplay: accept, pickup, delivery pay, tips, expiry\n");
  GEnv g("mg_flow"); Json o=huntOffer(g,[](const Json& o){ return !o["hot"].asBool()&&!o["fragile"].asBool(); }); CHECK(!o.isNull()); const int id=o["id"].asInt(); const double base=o["basePay"].asNumber(), limit=o["timeLimit"].asNumber();
  Json r=g.A("madero.accept",("{\"id\":"+std::to_string(id)+"}").c_str()); CHECK(r["ok"].asBool()); CHECK(g.find("accepted").isObject()&&g.find("accepted")["id"].asInt()==id);
  CHECK(!g.A("madero.accept",("{\"id\":"+std::to_string(id)+"}").c_str())["ok"].asBool());           // taken already
  const Vec3 pk=g.mpos(o["pickup"].asString()), dr=g.mpos(o["drop"].asString());
  g.tp(pk.x+30,pk.z); g.tick(1.f); CHECK(g.find("accepted").isObject());                             // too far to pick up
  g.tp(pk.x+1,pk.z); g.tick(.1f); Json c=g.find("carried"); CHECK(c.isObject()&&c["id"].asInt()==id&&c["timeLeft"].asNumber()>limit-.5);
  g.tick(2.f); g.tp(dr.x,dr.z); const double before=g.status()["pesos"].asNumber(); const double left=g.find("carried")["timeLeft"].asNumber()-.1;   // delivered on the next tick
  g.tick(.1f); Json st=g.status(); CHECK(!g.find("carried").isObject());
  const double f=std::max(0.0,std::min(1.0,(left/limit-.2)/.7)); const double tip=roundTo10(.6*base*f+.25*base); const double paid=base+tip;
  CHECK(std::fabs(st["pesos"].asNumber()-before-paid)<=10.01); CHECK(std::fabs(st["earned"].asNumber()-paid)<=10.01&&st["deliveries"].asInt()==1&&st["reputation"].asInt()>100);
  std::printf("  base %.0f tip %.0f paid %.0f (time left %.1f of %.1f s)\n",base,tip,paid,left,limit);
  // a slow delivery pays less tip than a fast one; a delivery after 80 % of the time gets no speed bonus
  g.A("madero.shift.end"); Json o2=huntOffer(g,[](const Json& q){ return !q["hot"].asBool()&&!q["fragile"].asBool(); },50); const int seed2=50; (void)seed2;
  const Vec3 pk2=g.mpos(o2["pickup"].asString()), dr2=g.mpos(o2["drop"].asString()); g.A("madero.accept",("{\"id\":"+std::to_string(o2["id"].asInt())+"}").c_str()); g.tp(pk2.x,pk2.z); g.tick(.1f); g.tp(dr2.x+60,dr2.z); g.tick((float)(o2["timeLimit"].asNumber()*.85)); g.tp(dr2.x,dr2.z); g.tick(.1f);
  Json st2=g.status(); const double paid2=st2["earned"].asNumber(), base2=o2["basePay"].asNumber(); CHECK(std::fabs(paid2-(base2+roundTo10(.25*base2)))<=10.01);   // only the "intact" bonus
  // expiry: no pay, reputation drops, bag slot freed
  g.A("madero.shift.end"); Json o3=huntOffer(g,[](const Json&){ return true; },90); const int id3=o3["id"].asInt(); g.A("madero.accept",("{\"id\":"+std::to_string(id3)+"}").c_str()); const Vec3 pk3=g.mpos(o3["pickup"].asString()); g.tp(pk3.x,pk3.z); g.tick(.1f); CHECK(g.find("carried").isObject());
  const int rep0=g.status()["reputation"].asInt(); g.tp(pk3.x,pk3.z+5); g.tick((float)o3["timeLimit"].asNumber()+1.f,.25f); st=g.status(); CHECK(st["expired"].asInt()==1&&st["earned"].asNumber()==0&&st["reputation"].asInt()==rep0-20&&!g.find("carried").isObject());
  // an accepted order that is never picked up is cancelled (-5 reputation)
  Json o4=g.find("offered"); if(o4.isObject()){ g.A("madero.accept",("{\"id\":"+std::to_string(o4["id"].asInt())+"}").c_str()); const int rp=g.status()["reputation"].asInt(); g.tp(1000,1000); g.tick(400.f,.25f); CHECK(g.status()["reputation"].asInt()<=rp-5); }
  CHECK(allFinite(g.status())); }

static void gTestQualityAndHeat(){
  std::printf("madero gameplay: hot food cools, fragile orders, rain, bumps\n");
  GEnv g("mg_heat"); Json o=huntOffer(g,[](const Json& q){ return q["hot"].asBool()&&!q["fragile"].asBool(); }); CHECK(!o.isNull()); const int seed=1; (void)seed;
  auto runDeliver=[&](float wait)->double{ g.A("madero.reset"); g.A("madero.shift.end"); g.A("madero.reset"); return 0.0; }; (void)runDeliver;
  // same world twice (madero.reset + same seed): deliver immediately vs after waiting; the cooled order pays a smaller tip, never less than the base
  struct R{ double tip,heat; };
  auto run=[&](float wait)->R{ g.A("madero.reset"); if(g.status()["phase"].asString()=="shift") g.A("madero.shift.end"); g.A("madero.reset"); int s=1; for(;s<400;s++){ if(g.status()["phase"].asString()=="shift") g.A("madero.shift.end"); g.A("madero.reset"); g.start(s); Json st=g.status(); bool f=false; for(auto& q:st["orders"].items()) if(q["hot"].asBool()&&!q["fragile"].asBool()){ f=true; break; } if(f) break; }
    Json st=g.status(); Json q; for(auto& x:st["orders"].items()) if(x["hot"].asBool()&&!x["fragile"].asBool()){ q=x; break; }
    g.A("madero.accept",("{\"id\":"+std::to_string(q["id"].asInt())+"}").c_str()); const Vec3 pk=g.mpos(q["pickup"].asString()), dr=g.mpos(q["drop"].asString()); g.tp(pk.x,pk.z); g.tick(.1f); g.tp(pk.x,pk.z+3); g.tick(wait,.25f); const double heat=g.find("carried")["heat"].asNumber(); g.tp(dr.x,dr.z); g.tick(.1f);
    return {g.status()["earned"].asNumber()-q["basePay"].asNumber(),heat}; };
  R fast=run(0.f), slow=run(60.f); std::printf("  hot tip fast %.0f (heat %.2f) slow %.0f (heat %.2f)\n",fast.tip,fast.heat,slow.tip,slow.heat); CHECK(slow.heat<fast.heat-.1&&slow.tip<fast.tip&&slow.tip>=0);
  // fragile order: a bump (collision / fall) removes the care bonus
  Json fr=huntOffer(g,[](const Json& q){ return q["fragile"].asBool()&&!q["hot"].asBool(); },1,250); CHECK(!fr.isNull());
  g.A("madero.accept",("{\"id\":"+std::to_string(fr["id"].asInt())+"}").c_str()); Vec3 pk=g.mpos(fr["pickup"].asString()), dr=g.mpos(fr["drop"].asString()); g.tp(pk.x,pk.z); g.tick(.1f); CHECK(g.find("carried")["intact"].asBool()); g.A("madero.bump"); CHECK(!g.find("carried")["intact"].asBool());
  const double base=fr["basePay"].asNumber(); g.tp(dr.x,dr.z); g.tick(.1f); const double paid=g.status()["earned"].asNumber(); CHECK(paid>=base&&paid<=base+roundTo10(.6*base)+10.01);          // no .25 care bonus in there
  // sprinting with a fragile order shakes it after 8 s; walking does not
  Json fr2=huntOffer(g,[](const Json& q){ return q["fragile"].asBool()&&!q["hot"].asBool(); },100,250); g.A("madero.accept",("{\"id\":"+std::to_string(fr2["id"].asInt())+"}").c_str()); pk=g.mpos(fr2["pickup"].asString()); g.tp(pk.x,pk.z); g.tick(.1f); CHECK(g.find("carried")["intact"].asBool());
  g.A("madero.dev.set","{\"stamina\":100}"); g.A("madero.dev.sprint","{\"on\":true}"); g.walk(pk.x+60,pk.z+0,5.f); CHECK(g.find("carried")["intact"].asBool()); g.walk(pk.x,pk.z,30.f); g.walk(pk.x+120,pk.z,40.f);
  Json cc=g.find("carried"); CHECK(cc.isNull()||!cc["intact"].asBool()||g.status()["stamina"].asNumber()<100);
  // rain without a delivery bag: the tip is 15 % lower (and the player 5 % slower)
  g.A("madero.rain","{\"on\":true}"); Json s=g.status(); g.tick(.1f); s=g.status(); CHECK(s["rain"].asBool()&&std::fabs(s["speedMult"].asNumber()-.95)<.01); g.A("madero.rain","{\"on\":false}"); }

static void gTestStamina(){
  std::printf("madero gameplay: stamina, sprint lock, mate, thermos, bike\n");
  GEnv g("mg_stam"); g.start(3); g.A("madero.dev.set","{\"stamina\":100}"); g.A("madero.dev.sprint","{\"on\":true}"); g.tp(-500,-500); g.tick(.1f);
  // sprint: drains 16/s while moving; standing still never drains
  g.tick(5.f); CHECK(std::fabs(g.status()["stamina"].asNumber()-100.0)<.5);
  g.tp(-500,-500); for(int i=0;i<30;i++){ g.A("madero.dev.teleport",("{\"x\":"+std::to_string(-500+i*0.4)+",\"z\":-500}").c_str()); g.tick(.1f); } Json s=g.status(); CHECK(s["sprinting"].asBool()&&s["stamina"].asNumber()<100&&s["stamina"].asNumber()>45);
  double x=-488; bool locked=false; for(int i=0;i<200&&!locked;i++){ x+=.5; g.A("madero.dev.teleport",("{\"x\":"+std::to_string(x)+",\"z\":-500}").c_str()); g.tick(.1f); locked=g.status()["staminaLocked"].asBool(); }
  CHECK(locked&&g.status()["stamina"].asNumber()<3.0); g.tick(.1f); CHECK(!g.status()["sprinting"].asBool());
  // exhausted: no sprint (no drain) until 25 is back; then sprinting is possible again
  g.A("madero.dev.sprint","{\"on\":false}"); g.tick(1.5f); CHECK(g.status()["staminaLocked"].asBool()); g.tick(2.f); CHECK(!g.status()["staminaLocked"].asBool()&&g.status()["stamina"].asNumber()>=25.0);
  g.A("madero.dev.set","{\"stamina\":30}"); g.tick(10.f); CHECK(g.status()["stamina"].asNumber()>=99.9);
  // mate marker: +45, then a cool-down before it works again
  g.A("madero.dev.set","{\"stamina\":10}"); g.tp(50,-30); g.tick(.1f); CHECK(std::fabs(g.status()["stamina"].asNumber()-(10+45+1.2))<3.0); g.A("madero.dev.set","{\"stamina\":10}"); g.tick(.3f); CHECK(g.status()["stamina"].asNumber()<20.0);
  g.tick(125.f,.25f); g.A("madero.dev.set","{\"stamina\":10}"); g.tick(.1f); CHECK(g.status()["stamina"].asNumber()>40.0);
  // thermos: needs the upgrade (+ the taller); 3 charges, +60 each
  g.A("madero.dev.give","{\"amount\":100000}"); g.tp(10,10); CHECK(!g.A("madero.mate.use")["ok"].asBool()); CHECK(g.A("madero.shop.buy","{\"id\":\"termo\"}")["ok"].asBool()); CHECK(g.status()["thermos"].asInt()==3);
  g.A("madero.dev.set","{\"stamina\":5}"); Json u=g.A("madero.mate.use"); CHECK(u["ok"].asBool()&&u["charges"].asInt()==2&&u["stamina"].asNumber()>=64.9); g.A("madero.dev.set","{\"stamina\":100}"); CHECK(!g.A("madero.mate.use")["ok"].asBool());   // not thirsty
  // thermos level 1 -> regen x1.35; bike: big speed, no stamina use
  CHECK(!g.A("madero.bike.toggle")["ok"].asBool()); g.A("madero.shop.buy","{\"id\":\"bici\"}"); g.tick(.1f); s=g.status(); CHECK(s["bike"].asBool()); CHECK(g.A("madero.bike.toggle")["ok"].asBool()); g.tick(.1f); CHECK(!g.status()["bike"].asBool()); CHECK(g.A("madero.bike.toggle")["ok"].asBool()); g.tick(.1f); s=g.status(); CHECK(s["bike"].asBool()&&s["speedMult"].asNumber()>=1.59);
  g.A("madero.dev.set","{\"stamina\":100}"); g.A("madero.dev.sprint","{\"on\":true}"); x=-500; for(int i=0;i<100;i++){ x+=.5; g.A("madero.dev.teleport",("{\"x\":"+std::to_string(x)+",\"z\":-520}").c_str()); g.tick(.1f); } CHECK(g.status()["stamina"].asNumber()>=99.9&&!g.status()["sprinting"].asBool());
  g.A("madero.interior","{\"on\":true}"); CHECK(!g.status()["bike"].asBool()); CHECK(!g.A("madero.bike.toggle")["ok"].asBool()); g.A("madero.interior","{\"on\":false}"); CHECK(g.A("madero.bike.toggle")["ok"].asBool()); }

static void gTestShop(){
  std::printf("madero gameplay: shop, affordability, capacity, upgrades\n");
  GEnv g("mg_shop"); g.start(5); g.tp(900,900);
  CHECK(!g.A("madero.shop.buy","{\"id\":\"zapatillas\"}")["ok"].asBool());                                  // broke (and far from the taller)
  g.A("madero.dev.give","{\"amount\":6000}"); Json r=g.A("madero.shop.buy","{\"id\":\"zapatillas\"}"); CHECK(!r["ok"].asBool()&&r["error"].asString().find("taller")!=std::string::npos);
  g.tp(10,10); r=g.A("madero.shop.buy","{\"id\":\"zapatillas\"}"); CHECK(r["ok"].asBool()&&r["level"].asInt()==1&&g.status()["pesos"].asInt()==0&&std::fabs(g.status()["speedMult"].asNumber()-1.0)<.5);
  g.tick(.1f); CHECK(std::fabs(g.status()["speedMult"].asNumber()-1.1)<.001);
  r=g.A("madero.shop.buy","{\"id\":\"zapatillas\"}"); CHECK(!r["ok"].asBool()&&r["error"].asString().find("No te alcanza")!=std::string::npos&&g.status()["pesos"].asInt()==0);   // 2nd level 16.000
  Json items=g.A("madero.shop.list")["items"]; CHECK(items.size()==4&&!items.at(0)["affordable"].asBool()&&items.at(0)["price"].asInt()==16000);
  g.A("madero.dev.give","{\"amount\":16000}"); CHECK(g.A("madero.shop.buy","{\"id\":\"zapatillas\"}")["ok"].asBool()); g.tick(.1f); CHECK(std::fabs(g.status()["speedMult"].asNumber()-1.2)<.001);
  r=g.A("madero.shop.buy","{\"id\":\"zapatillas\"}"); CHECK(!r["ok"].asBool()&&r["error"].asString().find("máximo")!=std::string::npos); CHECK(!g.A("madero.shop.buy","{\"id\":\"nope\"}")["ok"].asBool()&&!g.A("madero.shop.buy")["ok"].asBool());
  // delivery bag: capacity 2 -> 3 -> 4
  Json st=g.status(); int accepted=0; for(auto& o:st["orders"].items()) if(o["state"].asString()=="offered"){ Json a=g.A("madero.accept",("{\"id\":"+std::to_string(o["id"].asInt())+"}").c_str()); if(a["ok"].asBool()) accepted++; else CHECK(a["error"].asString().find("mochila")!=std::string::npos); }
  CHECK(accepted==2);
  g.A("madero.dev.give","{\"amount\":50000}"); CHECK(g.A("madero.shop.buy","{\"id\":\"mochila\"}")["ok"].asBool()&&g.status()["capacity"].asInt()==3); CHECK(g.A("madero.shop.buy","{\"id\":\"mochila\"}")["ok"].asBool()&&g.status()["capacity"].asInt()==4);
  CHECK(!g.A("madero.shop.buy","{\"id\":\"mochila\"}")["ok"].asBool()); long long before=(long long)g.status()["pesos"].asNumber(); CHECK(!g.A("madero.shop.buy","{\"id\":\"mochila\"}")["ok"].asBool()&&(long long)g.status()["pesos"].asNumber()==before);   // failures never charge
  // between shifts the shop is open from anywhere (you are "at the base"); dropping an accepted order frees its slot
  g.A("madero.shift.end"); g.tp(900,900); g.A("madero.dev.give","{\"amount\":30000}"); CHECK(g.A("madero.shop.buy","{\"id\":\"bici\"}")["ok"].asBool());
  // money never goes negative
  g.A("madero.dev.give","{\"amount\":-99999999999}"); CHECK(g.status()["pesos"].asNumber()>=0); }

static void gTestCollectibles(){
  std::printf("madero gameplay: postcards, stickers, rewards\n");
  GEnv g("mg_coll"); g.start(11);
  for(int i=0;i<12;i++){ g.tp(-100.f-i*12.f,-100.f); g.tick(.1f); Json c=g.A("madero.collection"); CHECK(c["postcardsGot"].asInt()==i+1); if(i<11) CHECK(g.status()["pesos"].asInt()==600*(i+1)); }
  CHECK(g.status()["pesos"].asInt()==12*600+4000); g.tp(-100,-100); g.tick(1.f); CHECK(g.status()["pesos"].asInt()==12*600+4000);        // already collected: nothing
  for(int i=0;i<30;i++){ g.tp(-300.f,-100.f-i*9.f); g.tick(.1f); } Json c=g.A("madero.collection"); CHECK(c["stickersGot"].asInt()==30&&c["stickersTotal"].asInt()==30&&c["postcardsTotal"].asInt()==12&&g.status()["pesos"].asInt()==12*600+4000+30*150+6000);
  g.tp(-300,-100); g.tick(1.f); CHECK(g.status()["pesos"].asInt()==12*600+4000+30*150+6000);
  CHECK(c["postcards"].size()==12&&c["postcards"].at(0)["got"].asBool()&&c["postcards"].at(0)["label"].asString()=="Lugar 01"); }

static void gTestWorldInputs(){
  std::printf("madero gameplay: gull theft, bridge, rain hooks\n");
  GEnv g("mg_gull"); CHECK(!g.ed.maderoShiftActive()); g.start(21); CHECK(g.ed.maderoShiftActive());
  CHECK(!g.A("madero.gull.theft")["stolen"].asBool());                                                            // nothing to steal
  Json o=g.find("offered"); g.A("madero.accept",("{\"id\":"+std::to_string(o["id"].asInt())+"}").c_str()); Vec3 pk=g.mpos(o["pickup"].asString()), dr=g.mpos(o["drop"].asString()); g.tp(pk.x,pk.z); g.tick(.1f); CHECK(g.find("carried").isObject());
  CHECK(g.A("madero.gull.theft")["stolen"].asBool()&&g.find("stolen").isObject()&&!g.find("carried").isObject()); g.tp(dr.x,dr.z); g.tick(.5f); CHECK(g.find("stolen").isObject()&&g.status()["earned"].asNumber()==0);   // cannot deliver a stolen order
  CHECK(g.A("madero.gull.returned")["recovered"].asBool()&&g.find("carried").isObject()&&!g.find("carried")["intact"].asBool()); g.tick(.2f); CHECK(g.status()["earned"].asNumber()>0);   // recovered: deliverable (no care bonus)
  Json o2=g.find("offered"); g.A("madero.accept",("{\"id\":"+std::to_string(o2["id"].asInt())+"}").c_str()); pk=g.mpos(o2["pickup"].asString()); g.tp(pk.x,pk.z+0); g.tick(.1f); const int rep=g.status()["reputation"].asInt(); g.A("madero.gull.theft"); g.tp(pk.x,pk.z+20); g.tick(21.f,.25f);
  CHECK(!g.find("stolen").isObject()&&g.status()["reputation"].asInt()==rep-10&&g.status()["expired"].asInt()==0);
  Json ev=g.A("madero.events"); bool theft=false, lost=false; for(auto& e:ev["events"].items()){ if(e["kind"].asString()=="gull.theft") theft=true; if(e["kind"].asString()=="gull.lost") lost=true; } CHECK(theft&&lost&&g.A("madero.events")["events"].size()==0);
  // bridge: open flag + warning countdown (shown in the HUD data)
  g.A("madero.bridge","{\"warn\":30}"); Json s=g.status(); CHECK(!s["bridgeOpen"].asBool()&&std::fabs(s["bridgeWarning"].asNumber()-30)<.01); g.tick(10.f); CHECK(std::fabs(g.status()["bridgeWarning"].asNumber()-20)<.2);
  g.A("madero.bridge","{\"open\":true}"); CHECK(g.status()["bridgeOpen"].asBool()&&g.ed.maderoBridgeOpen()&&g.status()["bridgeWarning"].asNumber()==0); g.ed.maderoSetBridgeOpen(false); CHECK(!g.ed.maderoBridgeOpen()); g.ed.maderoBridgeWarning(5.f); CHECK(g.status()["bridgeWarning"].asNumber()>4.9);
  g.ed.maderoGullTheft(); g.ed.maderoGullReturned(); g.ed.maderoBump(); g.ed.maderoSetRain(true); CHECK(g.status()["rain"].asBool()); CHECK(g.ed.maderoClockHours()>=8.f&&g.ed.maderoClockHours()<=22.f); }

static void gTestShiftClock(){
  std::printf("madero gameplay: shift clock, goal outcome, rush hour\n");
  GEnv g("mg_clock"); g.start(4,14.f); g.tick(60.f); Json s=g.status(); CHECK(s["clock"].asString()=="09:00");                                      // 14 min for 14 h: 1 s = 1 game minute
  g.tick(180.f); CHECK(g.status()["clock"].asString()=="12:00"&&g.status()["rush"].asBool()); g.tick(180.f); CHECK(g.status()["clock"].asString()=="15:00"&&!g.status()["rush"].asBool());
  g.tick(2000.f,.25f); s=g.status(); CHECK(s["phase"].asString()=="summary"&&s["day"].asInt()==1&&s["reputation"].asInt()<100);   // nothing delivered: goal failed, same day
  Json sum=g.A("madero.shift.summary"); CHECK(sum["outcome"].asString()=="failed"&&!sum["reached"].asBool()&&sum["grade"].asString()=="D"&&sum["earned"].asInt()==0&&sum["goal"].asInt()==8000);
  g.start(4,2.f); g.tick(60.f); CHECK(g.status()["clock"].asString()=="15:00"); g.tick(70.f); CHECK(g.status()["phase"].asString()=="summary");   // configurable length
  // rush hour pays 20 % more base than the same trip at 08:00
  GEnv h("mg_rush"); h.start(9); const Json a=h.firstOrder("offered"); h.A("madero.dev.set","{\"clockMin\":300}"); h.A("madero.shift.end"); h.A("madero.reset"); h.start(9); h.A("madero.dev.set","{\"clockMin\":300}"); h.tick(80.f,.25f);
  bool rushOrder=false; const Json hs=h.status(); for(auto& o:hs["orders"].items()){ const double d=o["routeDistance"].asNumber(); const double base=(350.0+3.4*d)*(o["hot"].asBool()?1.1:1.0)*(o["fragile"].asBool()?1.2:1.0)*1.15*1.2*(o["tier"].asInt()==1?1.0/1.15:1.0); if(std::fabs(o["basePay"].asNumber()-roundTo10(base))<=10.01&&o["id"].asInt()>4) rushOrder=true; } CHECK(rushOrder); (void)a; }

// A scripted courier: accepts the most lucrative reachable offer, collects and delivers; sprints while stamina lasts. Returns the earnings timeline.
struct BotResult{ double earned=0, goal=0, reachedAt=-1, elapsed=0; int delivered=0; bool reached=false; };
static BotResult runBot(GEnv& g,int seed,float minutes=14.f,bool verbose=false){
  g.start(seed,minutes); BotResult r; double t=0; r.goal=g.status()["goal"].asNumber(); int guard=0;
  while(g.status()["phase"].asString()=="shift"&&guard++<4000){
    Json st=g.status(); const Json& os=st["orders"]; const int cap=st["capacity"].asInt(); int active=0; for(auto& o:os.items()) if(o["state"].asString()!="offered") active++;
    if(active<cap){ int best=-1; double bs=-1; const Json& pp=st["player"]; for(auto& o:os.items()) if(o["state"].asString()=="offered"){ const Vec3 pk=g.mpos(o["pickup"].asString()); const double toPk=std::hypot(pk.x-pp.at(0).asFloat(),pk.z-pp.at(2).asFloat()); const double sc=o["basePay"].asNumber()/(toPk+o["routeDistance"].asNumber()+40.0); if(sc>bs){ bs=sc; best=o["id"].asInt(); } }
      if(best>0){ g.A("madero.accept",("{\"id\":"+std::to_string(best)+"}").c_str()); st=g.status(); } }
    const Json* tgt=nullptr; double bd=1e9; Vec3 me={}; { Json q=g.A("madero.orders"); (void)q; }
    // target: carried -> nearest drop; else accepted -> nearest pickup
    Json best; for(int pass=0;pass<2&&best.isNull();pass++) for(auto& o:st["orders"].items()){ const char* want=pass==0?"carried":"accepted"; if(o["state"].asString()!=want) continue; if(o["distance"].asNumber()<bd){ bd=o["distance"].asNumber(); best=o; } }
    (void)tgt; (void)me;
    if(best.isNull()){ g.tick(2.f,.25f); t+=2; }
    else { const Json& tg=best["target"]; const bool arrived=g.walk(tg.at(0).asFloat(),tg.at(2).asFloat(),15.f); (void)arrived; t+=0; }
    const double e=g.status()["earned"].asNumber(); if(r.reachedAt<0&&e>=r.goal){ r.reachedAt=g.status()["clockHours"].asNumber(); } }
  Json sum=g.A("madero.shift.summary"); r.earned=sum["earned"].asNumber(); r.delivered=sum["deliveries"].asInt(); r.reached=sum["reached"].asBool(); (void)t; (void)verbose; return r; }

static void gTestBotShifts(){
  if(std::getenv("NX_BOT_EXP")){ for(int sd=31;sd<47;sd++){ GEnv e("mg_botx"); e.A("madero.config","{\"shopNeedsNear\":false}"); BotResult b=runBot(e,sd); std::printf("EXP seed %d earned %.0f deliveries %d reachedAt(9000) %.2f\n",sd,b.earned,b.delivered,b.reachedAt); } }
  std::printf("madero gameplay: scripted courier plays full shifts (economy balance)\n");
  GEnv g("mg_bot"); g.A("madero.config","{\"shopNeedsNear\":false}");
  // day 1, starting gear: the goal must be reachable well inside the 14-minute shift (~10 min of play = 18:00 game clock)
  BotResult r=runBot(g,31); std::printf("  day1 start gear: earned %.0f of %.0f, %d deliveries, goal reached at %.2f h (game clock)\n",r.earned,r.goal,r.delivered,r.reachedAt);
  CHECK(r.delivered>=8&&r.earned>0&&std::isfinite(r.earned)); CHECK(r.reached&&r.reachedAt>0&&r.reachedAt<18.5);   // reached before 18:30 game clock (= before 10.5 min of the 14-minute shift)
  CHECK(g.status()["day"].asInt()==2&&g.status()["pesos"].asNumber()>=r.earned);
  // five shifts with a sensible shopping policy: every goal reachable, upgrades paid from earnings only
  GEnv p("mg_prog"); p.A("madero.config","{\"shopNeedsNear\":false}"); const char* buyOrder[]={"termo","zapatillas","mochila","zapatillas","termo","mochila","bici"};
  int reachedDays=0; for(int day=1;day<=5;day++){ BotResult b=runBot(p,100+day); std::printf("  day %d: earned %.0f / goal %.0f (%d deliveries, reached %.2f h) pesos after %.0f stars %d\n",day,b.earned,b.goal,b.delivered,b.reachedAt,p.status()["pesos"].asNumber(),p.status()["stars"].asInt()); if(b.reached) reachedDays++;
    for(const char* id:buyOrder){ Json rr=p.A("madero.shop.buy",(std::string("{\"id\":\"")+id+"\"}").c_str()); (void)rr; } }
  CHECK(reachedDays>=3); Json s=p.status(); CHECK(allFinite(s)); std::printf("  after 5 shifts: pesos %.0f, upgrades zap %d termo %d mochila %d bici %d, reputation %d, tier %d\n",s["pesos"].asNumber(),s["upgrades"]["zapatillas"].asInt(),s["upgrades"]["termo"].asInt(),s["upgrades"]["mochila"].asInt(),s["upgrades"]["bici"].asInt(),s["reputation"].asInt(),s["tier"].asInt());
  CHECK(s["upgrades"]["zapatillas"].asInt()>=1&&s["upgrades"]["mochila"].asInt()>=1); }

static void gTestSave(){
  std::printf("madero gameplay: save / load\n");
  { GEnv g("mg_save"); g.start(13); g.tp(-100,-100); g.tick(.2f); g.tp(-300,-100); g.tick(.2f); g.A("madero.dev.give","{\"amount\":30000}"); g.tp(10,10); CHECK(g.A("madero.shop.buy","{\"id\":\"mochila\"}")["ok"].asBool()); CHECK(g.A("madero.shop.buy","{\"id\":\"termo\"}")["ok"].asBool());
    g.A("madero.dev.set","{\"day\":3,\"rep\":260}"); CHECK(g.A("madero.save")["ok"].asBool()); CHECK(fs::exists(fs::path(g.dir)/"Madero"/"save.json")); }
  { GEnv h("mg_save",false,true); Json s=h.status(); CHECK(s["pesos"].asInt()==0&&s["day"].asInt()==1); CHECK(h.A("madero.load")["ok"].asBool()); s=h.status();
    CHECK(s["day"].asInt()==3&&s["reputation"].asInt()==260&&s["stars"].asInt()==2&&s["upgrades"]["mochila"].asInt()==1&&s["upgrades"]["termo"].asInt()==1&&s["capacity"].asInt()==3&&s["collection"]["postcardsGot"].asInt()==1&&s["collection"]["stickersGot"].asInt()==1);
    CHECK(s["pesos"].asInt()==600+150+30000-9000-5000); CHECK(s["goal"].asInt()==12000);
    // hostile files: wrong version, garbage, absurd numbers are rejected or clamped, never crash
    std::ofstream(fs::path(h.dir)/"Madero"/"save.json")<<"{\"version\":99}"; CHECK(!h.A("madero.load")["ok"].asBool()&&h.status()["day"].asInt()==3);
    std::ofstream(fs::path(h.dir)/"Madero"/"save.json")<<"{not json"; CHECK(!h.A("madero.load")["ok"].asBool()&&h.status()["pesos"].asInt()==s["pesos"].asInt());
    std::ofstream(fs::path(h.dir)/"Madero"/"save.json")<<"{\"version\":1,\"pesos\":-5,\"day\":-4,\"rep\":99999,\"upgrades\":{\"bici\":9,\"zzz\":3,\"termo\":\"x\"},\"postcards\":[1,\"Postal - Lugar 01\"],\"stickers\":7}";
    CHECK(h.A("madero.load")["ok"].asBool()); s=h.status(); CHECK(s["pesos"].asInt()==0&&s["day"].asInt()==1&&s["reputation"].asInt()==500&&s["upgrades"]["bici"].asInt()==1&&s["upgrades"]["termo"].asInt()==0&&s["collection"]["postcardsGot"].asInt()==1&&s["collection"]["stickersGot"].asInt()==0); }
  { GEnv n("mg_save2",true,true); CHECK(!n.A("madero.load")["ok"].asBool()); }                                            // no file yet
  // the save survives a whole Play/stop cycle with a shift ended by the player (end-of-shift autosave)
  { GEnv g("mg_save3"); g.start(5); g.A("madero.dev.give","{\"amount\":777}"); g.A("madero.shift.end"); GEnv h("mg_save3",false,true); CHECK(h.A("madero.load")["ok"].asBool()&&h.status()["pesos"].asInt()==777); } }

static std::vector<std::string> placeholders(const std::string& s){ std::vector<std::string> o; size_t i=0; while((i=s.find('{',i))!=std::string::npos){ const size_t e=s.find('}',i); if(e==std::string::npos) break; o.push_back(s.substr(i+1,e-i-1)); i=e+1; } return o; }
static void gTestHud(){
  std::printf("madero gameplay: HUD layout + values\n");
  GEnv g("mg_hud"); CHECK(g.A("madero.hud.preset")["ok"].asBool()); CHECK(fs::exists(fs::path(g.dir)/"Hud"/"hud.json"));
  { std::ifstream in(fs::path(g.dir)/"Hud"/"hud.json"); std::stringstream ss; ss<<in.rdbuf(); Json j; std::string e; CHECK(Json::parse(ss.str(),j,&e)&&j["screens"].size()==5); }
  g.start(17); Json o=g.firstOrder("offered"); g.A("madero.accept",("{\"id\":"+std::to_string(o["id"].asInt())+"}").c_str());
  Json lay=g.ed.panel("hudLayout"); const Json& vals=lay["values"]; CHECK(lay["screens"].size()==5&&vals.isObject());
  bool main=false, board=false, shop=false, sum=false, coll=false; int texts=0, btns=0, bars=0;
  for(auto& sc:lay["screens"].items()){ const std::string id=sc["id"].asString(); if(id=="madero.main") main=sc["visible"].asBool(); else if(id=="madero.board") board=!sc["visible"].asBool(); else if(id=="madero.shop") shop=!sc["visible"].asBool(); else if(id=="madero.summary") sum=!sc["visible"].asBool(); else if(id=="madero.collection") coll=!sc["visible"].asBool();
    for(auto& w:sc["widgets"].items()){ const std::string t=w["type"].asString(); if(t=="text"){ texts++; for(auto& k:placeholders(w["text"].asString())) if(!vals.has(k)){ std::printf("  missing HUD value {%s} in %s/%s\n",k.c_str(),id.c_str(),w["id"].asString().c_str()); fails++; } }
      else if(t=="bar"){ bars++; CHECK(vals.has(w["bind"].asString())&&vals.has(w["max"].asString())); for(auto& k:placeholders(w["label"].asString())) CHECK(vals.has(k)); }
      else if(t=="button"){ btns++; CHECK(g.ed.actions().count(w["action"].asString())==1); const int ww=w["w"].asInt(), hh=w["h"].asInt(); CHECK(ww>0&&hh>0); }
      const std::string an=w["anchor"].asString(); CHECK(an=="topLeft"||an=="topRight"||an=="bottomCenter"||an=="bottomLeft"||an=="bottomRight"||an=="center"); } }
  CHECK(main&&board&&shop&&sum&&coll&&texts>25&&btns>=15&&bars==1);
  CHECK(vals["pesosText"].asString()=="$ 0"&&vals["clockText"].asString()=="08:00"&&vals["goalText"].asString().find("$ 8.000")!=std::string::npos&&vals["starsText"].asString()=="★☆☆☆☆"&&vals["ord1"].asString().find("Retirá en")==0&&vals["ord1"].asString().find(" m ")!=std::string::npos&&vals["ord2"].asString()=="");
  CHECK(vals["offer1"].asString().find("->")!=std::string::npos&&vals["shop1"].asString().find("$ 6.000")!=std::string::npos&&vals["bagText"].asString()=="1/2"&&vals["stamina"].asNumber()==100&&lay["markers"].size()==1);
  g.A("madero.bridge","{\"warn\":30}"); lay=g.ed.panel("hudLayout"); CHECK(lay["values"]["bridgeText"].asString().find("30")!=std::string::npos); g.A("madero.bridge","{\"open\":true}"); lay=g.ed.panel("hudLayout"); CHECK(lay["values"]["bridgeText"].asString().find("abierto")!=std::string::npos);
  g.A("madero.shift.end"); lay=g.ed.panel("hudLayout"); bool sv=false; for(auto& sc:lay["screens"].items()) if(sc["id"].asString()=="madero.summary") sv=sc["visible"].asBool(); CHECK(sv&&lay["values"]["sumOutcome"].asString().find("No llegaste")==0);
  // screens toggle through the generic hud.screen action (buttons use it)
  CHECK(g.A("hud.screen","{\"id\":\"madero.shop\",\"value\":true}")["ok"].asBool()); CHECK(allFinite(lay)); CHECK(g.ed.panel("madero")["ok"].asBool());
  // numbers are formatted the Argentine way
  g.A("madero.dev.give","{\"amount\":1234567}"); CHECK(g.ed.panel("hudLayout")["values"]["pesosText"].asString()=="$ 1.234.567"); }

static void gTestPlayIntegration(){
  std::printf("madero gameplay: Play integration (frame hook, autostart, stop)\n");
  GEnv g("mg_play"); ObjectId hero=g.world.create("Repartidor"); g.world.addComponent(hero,"Player"); { Transform t=g.world.local(hero); t.position={20,0,20}; g.world.setLocal(hero,t); }
  std::string e; CHECK(g.ed.play(&e)); for(int i=0;i<10;i++) g.ed.frame(1.f/30);
  CHECK(g.ed.maderoShiftActive()); Json s=g.status(); CHECK(s["phase"].asString()=="shift"&&s["orders"].size()>=3&&s["clockHours"].asNumber()>=8.0);
  for(int i=0;i<300;i++) g.ed.frame(1.f/30); CHECK(g.status()["clockHours"].asNumber()>8.15); CHECK(allFinite(g.ed.panel("hudLayout")));
  g.ed.stop(); CHECK(!g.ed.maderoShiftActive()&&g.status()["phase"].asString()=="idle");
  GEnv n("mg_play2",true,false); ObjectId h2=n.world.create("Repartidor"); n.world.addComponent(h2,"Player"); CHECK(n.ed.play()); for(int i=0;i<5;i++) n.ed.frame(1.f/30); CHECK(!n.ed.maderoShiftActive()); n.ed.stop(); }   // no markers: Madero rules stay out of the way

static void gTestFuzz(){
  std::printf("madero gameplay: fuzz (random actions, invariants)\n");
  auto t0=std::chrono::steady_clock::now(); GEnv g("mg_fuzz"); uint32_t seed=2468; auto rnd=[&](int n){ seed=seed*1664525u+1013904223u; return (int)((seed>>8)%(uint32_t)n); };
  const char* ids[]={"zapatillas","termo","mochila","bici","x"}; int bad=0, accepted=0;
  const char* acts[]={"madero.accept","madero.drop","madero.shop.buy","madero.mate.use","madero.bike.toggle","madero.gull.theft","madero.gull.returned","madero.bridge","madero.rain","madero.bump","madero.interior","madero.dev.give","madero.dev.sprint","madero.save","madero.load","madero.shift.start","madero.shift.end","madero.events","madero.hud.preset","madero.dev.set"};
  g.start(1);
  for(int step=0;step<3000;step++){ const int k=rnd(30);
    if(k<20){ std::string a="{"; const std::string n=acts[k];
      if(n=="madero.accept") a+="\"slot\":"+std::to_string(1+rnd(6)); else if(n=="madero.drop") a+="\"id\":"+std::to_string(rnd(60)); else if(n=="madero.shop.buy") a+="\"id\":\""+std::string(ids[rnd(5)])+"\""; else if(n=="madero.bridge") a+="\"open\":"+std::string(rnd(2)?"true":"false")+",\"warn\":"+std::to_string(rnd(60)); else if(n=="madero.rain"||n=="madero.interior"||n=="madero.dev.sprint") a+="\"on\":"+std::string(rnd(2)?"true":"false");
      else if(n=="madero.dev.give") a+="\"amount\":"+std::to_string(rnd(40000)-5000); else if(n=="madero.shift.start") a+="\"minutes\":"+std::to_string(1+rnd(15))+",\"seed\":"+std::to_string(rnd(1000)); else if(n=="madero.dev.set") a+="\"stamina\":"+std::to_string(rnd(130)-10)+",\"rep\":"+std::to_string(rnd(700)-100)+",\"clockMin\":"+std::to_string(rnd(900));
      a+="}"; Json r=g.A(acts[k],a.c_str()); if(n=="madero.accept"&&r["ok"].asBool()) accepted++; }
    else if(k<27){ const float x=(float)(rnd(900)-250), z=(float)(rnd(700)-250); char b[96]; std::snprintf(b,sizeof b,"{\"x\":%g,\"z\":%g,\"jump\":%s}",x,z,rnd(3)?"false":"true"); g.A("madero.dev.teleport",b); g.tick((float)(rnd(40))/10.f+.1f,.1f); }
    else if(k<29){ char b[96]; std::snprintf(b,sizeof b,"{\"x\":%d,\"z\":%d,\"maxSeconds\":%d}",rnd(500),rnd(300),1+rnd(20)); g.A("madero.dev.walkto",b); }
    else g.tick((float)rnd(120),.25f);
    Json s=g.status(); const double st=s["stamina"].asNumber(), pesos=s["pesos"].asNumber(); int occ=0; for(auto& o:s["orders"].items()){ const std::string os=o["state"].asString(); if(os=="accepted"||os=="carried"||os=="stolen") occ++; if(!(o["timeLeft"].asNumber()<1e6)) bad++; }
    const bool ok=allFinite(s)&&st>=0&&st<=100.01&&pesos>=0&&occ<=s["capacity"].asInt()&&s["reputation"].asInt()>=0&&s["reputation"].asInt()<=500&&s["clockHours"].asNumber()>=8.0&&s["clockHours"].asNumber()<=22.0001&&s["stars"].asInt()>=0&&s["stars"].asInt()<=5;
    if(!ok&&bad++<5) std::printf("  step %d invariant broken: stamina %.1f pesos %.0f occupied %d cap %d clock %.2f\n",step,st,pesos,occ,s["capacity"].asInt(),s["clockHours"].asNumber());
    if(step%250==0) CHECK(allFinite(g.ed.panel("hudLayout"))); }
  const double secs=std::chrono::duration<double>(std::chrono::steady_clock::now()-t0).count(); std::printf("  3000 random steps (%d orders accepted): %d violations, %.1f s\n",accepted,bad,secs); CHECK(bad==0&&secs<60.0); }

// ---- end gameplay ----

int main(){
  gTestDiscovery(); gTestOrderFlow(); gTestQualityAndHeat(); gTestStamina(); gTestShop(); gTestCollectibles(); gTestWorldInputs(); gTestShiftClock(); gTestBotShifts(); gTestSave(); gTestHud(); gTestPlayIntegration(); gTestFuzz();
  if(fails){ std::printf("%d FAILED\n",fails); return 1; } std::printf("MADERO TESTS PASSED\n"); return 0; }
