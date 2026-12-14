// Madero Royale HUD tests (host): royale.status schema per phase, finite numbers, hostile Match states, kill feed order/truncation, minimap transform, UTF-8.
#include "MockDevice.h"
#include "../editor/Editor.h"
#include "../editor/RoyaleTypes.h"
#include <cmath>
#include <cstdio>
using namespace nx; using namespace nx::editor; using namespace nx::editor::royale;
int fails=0;
namespace nx::editor::royale {   // declared in EditorRoyaleHud.cpp (not part of the contract header)
std::string hudUtf8Clean(const std::string& s,size_t maxBytes); std::string hudClock(float secs); void hudMinimapUV(const MapMarkers& mk,float x,float z,float& u,float& v); Json hudStatusBuild(const Match& m,const Json* meta);
}
static bool allFinite(const Json& j){ if(j.isNumber()) return std::isfinite(j.asNumber()); for(const Json& x:j.items()) if(!allFinite(x)) return false; for(auto& mem:j.members()) if(!allFinite(mem.second)) return false; return true; }
static bool validUtf8(const std::string& s){ size_t i=0; while(i<s.size()){ unsigned char c=(unsigned char)s[i]; int n=c<0x80?1:(c>=0xC2&&c<=0xDF)?2:(c>=0xE0&&c<=0xEF)?3:(c>=0xF0&&c<=0xF4)?4:0; if(!n||i+n>s.size()) return false; for(int k=1;k<n;k++) if(((unsigned char)s[i+k]&0xC0)!=0x80) return false; i+=n; } return true; }
static bool allUtf8(const Json& j){ if(j.isString()&&!validUtf8(j.asString())) return false; for(const Json& x:j.items()) if(!allUtf8(x)) return false; for(auto& mem:j.members()) if(!allUtf8(mem.second)) return false; return true; }
static Match make(MatchPhase ph,int n){
  Match m; m.phase=ph; m.time=75.f; m.human=0; m.map.mapMin={0,0,0}; m.map.mapMax={600,0,450}; m.map.valid=true;
  for(int i=0;i<n;i++){ Combatant c; c.id=i; c.team=i; c.human=i==0; c.bot=i!=0; c.state=CState::Alive; c.pos={100.f+i*10.f,2.f,200.f}; m.c.push_back(c); }
  m.aliveCount=n; m.zone.center={300,0,225}; m.zone.radius=250.f; m.zone.nextCenter={320,0,230}; m.zone.nextRadius=140.f; m.zone.dmgPerSec=2.f;
  m.plane.start={0,0,0}; m.plane.end={600,0,450}; m.plane.length=750.f; m.plane.t=375.f; m.plane.active=ph==MatchPhase::Plane; return m; }
static void schema(const Json& s,const char* ctx){
  const char* top[]={"ok","phase","t","alive","total","kills","placement","me","zone","plane","nearby","feed","events","compass","minimap","texts"};
  for(const char* k:top){ if(!s.has(k)){ std::printf("FAIL %s missing %s\n",ctx,k); fails++; } }
  const char* me[]={"hp","hpMax","armor","helmet","state","x","y","z","yaw","weapons","active","heal","gadgets","reloading","using"}; for(const char* k:me) if(!s["me"].has(k)){ std::printf("FAIL %s me.%s\n",ctx,k); fails++; }
  const char* zn[]={"cx","cz","r","nextCx","nextCz","nextR","secsLeft","shrinking","phase","dmg"}; for(const char* k:zn) if(!s["zone"].has(k)){ std::printf("FAIL %s zone.%s\n",ctx,k); fails++; }
  const char* pl[]={"x","z","dirX","dirZ","active","canJump"}; for(const char* k:pl) if(!s["plane"].has(k)){ std::printf("FAIL %s plane.%s\n",ctx,k); fails++; }
  CHECK(s["minimap"].has("size")&&s["minimap"]["markers"].isArray()); CHECK(s["feed"].isArray()&&s["nearby"].isArray()&&s["events"].isArray()); CHECK(s["compass"].has("yaw"));
  CHECK(s["me"]["heal"].has("venda")&&s["me"]["heal"].has("botiquin")&&s["me"]["heal"].has("mate")); CHECK(s["me"]["gadgets"].has("frag")&&s["me"]["gadgets"].has("humo")&&s["me"]["gadgets"].has("flash")&&s["me"]["gadgets"].has("barrera"));
  CHECK(allFinite(s)); CHECK(allUtf8(s)); std::string txt=s.dump(); Json back; CHECK(Json::parse(txt,back)); CHECK(back==s); }
static void testPhases(){
  const MatchPhase ph[]={MatchPhase::Idle,MatchPhase::Lobby,MatchPhase::Plane,MatchPhase::Playing,MatchPhase::Ended}; const char* names[]={"idle","lobby","plane","playing","ended"};
  for(int i=0;i<5;i++){ Match m=make(ph[i],8); if(ph[i]==MatchPhase::Plane) m.c[0].state=CState::InPlane; if(ph[i]==MatchPhase::Ended){ m.humanWon=true; m.c[0].placement=1; } Json s=hudStatusBuild(m,nullptr); schema(s,names[i]); CHECK(s["phase"].asString()==names[i]);
    if(ph[i]==MatchPhase::Ended){ CHECK(s.has("result")&&s["result"]["won"].asBool()&&s["result"]["placement"].asInt()==1); CHECK(s["texts"]["banner"].asString()=="¡CAMPEÓN DE MADERO!"); } else CHECK(!s.has("result")); }
  Match m=make(MatchPhase::Plane,4); m.c[0].state=CState::InPlane; Json s=hudStatusBuild(m,nullptr); CHECK(s["plane"]["canJump"].asBool()); CHECK(std::fabs(s["plane"]["x"].asNumber()-300)<1.0&&std::fabs(s["plane"]["z"].asNumber()-225)<1.0);
  m.c[0].state=CState::Falling; CHECK(!hudStatusBuild(m,nullptr)["plane"]["canJump"].asBool());
  Json meta=Json::object(); Json lr=Json::object(); lr.set("xp",120); lr.set("coins",35); meta.set("lastResult",lr); Match e=make(MatchPhase::Ended,3); Json se=hudStatusBuild(e,&meta); CHECK(se["result"]["xp"].asInt()==120&&se["result"]["coins"].asInt()==35); CHECK(se["texts"]["banner"].asString()=="Te eliminaron");
}
static void testHostile(){
  { Match m; Json s=hudStatusBuild(m,nullptr); schema(s,"default Match"); CHECK(s["alive"].asInt()==0&&s["me"]["state"].asString()=="waiting"); }
  { Match m=make(MatchPhase::Playing,5); m.aliveCount=0; m.c[0].state=CState::Dead; m.c[0].hp=-5.f; Json s=hudStatusBuild(m,nullptr); schema(s,"dead player"); CHECK(s["me"]["hp"].asNumber()==0); CHECK(s["alive"].asInt()==0); CHECK(s["nearby"].size()==0); }
  { Match m=make(MatchPhase::Playing,5); m.human=99; schema(hudStatusBuild(m,nullptr),"bad human index"); m.human=-1; schema(hudStatusBuild(m,nullptr),"negative human"); }
  { Match m=make(MatchPhase::Playing,3); const float nan=std::nanf(""), inf=INFINITY; m.c[0].pos={nan,inf,-inf}; m.c[0].yaw=nan; m.c[0].hp=nan; m.c[0].hpMax=inf; m.zone.radius=nan; m.zone.center={inf,0,nan}; m.zone.phaseT=nan; m.zone.dmgPerSec=inf; m.plane.t=nan; m.plane.length=0.f; m.plane.start={nan,0,0}; m.time=inf;
    m.c[0].inv.armorHp=nan; m.c[0].reloadLeft=inf; m.c[0].useLeft=nan; m.c[0].useItem=77; m.c[0].inv.weapon[0]=9999; m.c[0].inv.mag[0]=-4; m.c[0].inv.ammo[0]=-100; m.c[0].inv.active=7; m.c[0].inv.heal[1]=-3;
    GroundItem g; g.item=123456; g.pos={nan,0,0}; m.items.push_back(g); g.pos={100,2,200}; g.amount=-9; m.items.push_back(g); m.aliveCount=-3; m.map.mapMin={5,0,5}; m.map.mapMax={5,0,5};
    Json s=hudStatusBuild(m,nullptr); schema(s,"NaN/inf"); CHECK(s["alive"].asInt()==0); }
  { Match m=make(MatchPhase::Playing,3); for(int i=0;i<2000;i++) pushEvent(m,EventType::Hit,0,1,1.f,0,{1,0,1}); Json s=hudStatusBuild(m,nullptr); schema(s,"event flood"); CHECK(s["events"].size()<=16); }
  { Match m=make(MatchPhase::Playing,64); for(int i=0;i<64;i++) m.c[i].team=0; for(int i=0;i<500;i++){ GroundItem g; g.item=-1; g.pos={100.f+(float)(i%7),2.f,200.f+(float)(i%5)}; m.items.push_back(g); } Json s=hudStatusBuild(m,nullptr); schema(s,"crowd"); CHECK(s["minimap"]["markers"].size()<=48); CHECK(s["nearby"].size()<=6); }
}
static void testFeed(){
  Match m=make(MatchPhase::Playing,6);
  for(int i=0;i<9;i++){ KillFeedEntry e; e.t=10.f+(float)i; e.killer=1; e.victim=2+(i%3); e.text="Baja número "+std::to_string(i); m.feed.push_back(e); }
  Json s=hudStatusBuild(m,nullptr); CHECK(s["feed"].size()==5); CHECK(s["feed"].at(0)["text"].asString()=="Baja número 4"); CHECK(s["feed"].at(4)["text"].asString()=="Baja número 8"); for(size_t i=1;i<5;i++) CHECK(s["feed"].at(i)["t"].asNumber()>=s["feed"].at(i-1)["t"].asNumber());
  Match o=make(MatchPhase::Playing,6); for(int i=0;i<3;i++){ KillFeedEntry e; e.t=30.f-(float)i*10.f; e.text="E"+std::to_string(i); o.feed.push_back(e); } Json so=hudStatusBuild(o,nullptr); CHECK(so["feed"].at(0)["text"].asString()=="E2"&&so["feed"].at(2)["text"].asString()=="E0");   // out-of-order input gets sorted by time
  Match l=make(MatchPhase::Playing,3); KillFeedEntry e; e.t=1.f; e.text=std::string(500,'a')+"ñ"; l.feed.push_back(e); KillFeedEntry b; b.t=2.f; b.text=std::string("mal\xC3")+"\xFF\x01 fin"; l.feed.push_back(b); Json sl=hudStatusBuild(l,nullptr);
  CHECK(sl["feed"].at(0)["text"].asString().size()<=96); CHECK(validUtf8(sl["feed"].at(0)["text"].asString())); CHECK(validUtf8(sl["feed"].at(1)["text"].asString())); CHECK(allUtf8(sl));
  Match g=make(MatchPhase::Playing,4); KillFeedEntry a; a.t=1.f; a.killer=0; a.victim=2; g.feed.push_back(a); KillFeedEntry d; d.t=2.f; d.killer=3; d.victim=0; g.feed.push_back(d); KillFeedEntry z; z.t=3.f; z.killer=-1; z.victim=1; g.feed.push_back(z); Json sg=hudStatusBuild(g,nullptr);
  CHECK(sg["feed"].at(0)["text"].asString()=="Eliminaste a Bot 02"); CHECK(sg["feed"].at(1)["text"].asString()=="Bot 03 te eliminó"); CHECK(sg["feed"].at(2)["text"].asString()=="Bot 01 cayó fuera de la zona"); CHECK(sg["feed"].at(0)["mine"].asBool()&&!sg["feed"].at(2)["mine"].asBool());
}
static void testUtf8(){
  CHECK(hudUtf8Clean("Hola ñandú",64)=="Hola ñandú"); CHECK(hudUtf8Clean("abc",64)=="abc"); CHECK(hudUtf8Clean("",8).empty());
  std::string c=hudUtf8Clean("ñññññññññññññññññññ",9); CHECK(c.size()<=9&&validUtf8(c)); CHECK(c.size()>=3&&c.substr(c.size()-3)=="\xE2\x80\xA6");
  CHECK(hudUtf8Clean("a\xFF""b",16)=="a\xEF\xBF\xBD""b"); CHECK(hudUtf8Clean("a\nb",16)=="a b"); CHECK(hudUtf8Clean("\xE2\x82",16)=="\xEF\xBF\xBD\xEF\xBF\xBD"); CHECK(hudUtf8Clean("\xED\xA0\x80",16).find("\xED")==std::string::npos);
  CHECK(hudClock(0)=="0:00"); CHECK(hudClock(61.9f)=="1:01"); CHECK(hudClock(-5)=="0:00"); CHECK(hudClock(std::nanf(""))=="0:00"); CHECK(hudClock(1e9f)=="99:59");
}
static void testMinimap(){
  MapMarkers mk; mk.mapMin={0,0,0}; mk.mapMax={600,0,450}; float u,v;
  hudMinimapUV(mk,0,450,u,v); CHECK(u==0.f&&v==0.f); hudMinimapUV(mk,600,0,u,v); CHECK(u==1.f&&v==1.f); hudMinimapUV(mk,300,225,u,v); CHECK(std::fabs(u-.5f)<1e-6f&&std::fabs(v-.5f)<1e-6f);
  hudMinimapUV(mk,150,337.5f,u,v); CHECK(std::fabs(u-.25f)<1e-6f&&std::fabs(v-.25f)<1e-6f); hudMinimapUV(mk,-50,900,u,v); CHECK(u==0.f&&v==0.f); hudMinimapUV(mk,std::nanf(""),INFINITY,u,v); CHECK(std::isfinite(u)&&std::isfinite(v));
  MapMarkers off; off.mapMin={-100,0,-50}; off.mapMax={100,0,150}; hudMinimapUV(off,0,50,u,v); CHECK(std::fabs(u-.5f)<1e-6f&&std::fabs(v-.5f)<1e-6f); hudMinimapUV(off,-100,150,u,v); CHECK(u==0.f&&v==0.f);
  MapMarkers dg; dg.mapMin={3,0,3}; dg.mapMax={3,0,3}; hudMinimapUV(dg,9,9,u,v); CHECK(u==.5f&&v==.5f);
  Match m=make(MatchPhase::Playing,2); m.c[0].pos={150,2,337.5f}; Json s=hudStatusBuild(m,nullptr); const Json& mm=s["minimap"]; CHECK(mm["size"].asNumber()==600); CHECK(std::fabs(mm["zone"]["u"].asNumber()-.5)<1e-3&&std::fabs(mm["zone"]["r"].asNumber()-250.0/600)<1e-3);
  CHECK(mm["markers"].at(0)["kind"].asString()=="me"&&std::fabs(mm["markers"].at(0)["u"].asNumber()-.25)<1e-3&&std::fabs(mm["markers"].at(0)["v"].asNumber()-.25)<1e-3);
  Match inv=make(MatchPhase::Playing,2); inv.map.mapMin={0,0,0}; inv.map.mapMax={0,0,0}; CHECK(hudStatusBuild(inv,nullptr)["minimap"]["size"].asNumber()==600);   // invalid bounds fall back to the 600 x 450 arena
}
static void testZoneAndVitals(){
  Match m=make(MatchPhase::Playing,5); m.c[0].pos={300,2,225}; Json s=hudStatusBuild(m,nullptr); CHECK(s["zone"]["inside"].asBool()&&std::fabs(s["zone"]["playerDist"].asNumber()+250.0)<0.2);
  m.c[0].pos={600,2,225}; s=hudStatusBuild(m,nullptr); CHECK(!s["zone"]["inside"].asBool()&&std::fabs(s["zone"]["playerDist"].asNumber()-50.0)<0.2); CHECK(s["texts"]["zone"].asString()=="¡Estás fuera de la zona! -2 por segundo");
  m.c[0].inv.weapon[0]=-1; s=hudStatusBuild(m,nullptr); CHECK(s["me"]["weapons"].size()==0); m.c[0].hp=64.5f; m.c[0].inv.heal[0]=3; m.c[0].inv.gadget[3]=2; m.c[0].inv.armorLevel=2; m.c[0].inv.armorHp=33.f; s=hudStatusBuild(m,nullptr);
  CHECK(s["me"]["hp"].asNumber()==64.5&&s["me"]["heal"]["venda"].asInt()==3&&s["me"]["gadgets"]["barrera"].asInt()==2&&s["me"]["armorLevel"].asInt()==2&&s["me"]["armor"].asNumber()==33.0);
  m.c[0].yaw=0.f; s=hudStatusBuild(m,nullptr); CHECK(s["me"]["fwdZ"].asNumber()==-1.0&&std::fabs(s["me"]["fwdX"].asNumber())<1e-6);
  GroundItem g; g.item=-1; g.pos={301,2,225}; g.amount=2; m.c[0].pos={300,2,225}; m.items.push_back(g); g.pos={400,2,225}; m.items.push_back(g); s=hudStatusBuild(m,nullptr); CHECK(s["nearby"].size()==1&&s["nearby"].at(0)["index"].asInt()==0&&std::fabs(s["nearby"].at(0)["dist"].asNumber()-1.0)<0.1);
}
static void testEditorActions(){
  MockDevice dev; Renderer renderer{dev}; AssetManagerDesc d{false,false,4,{}}; AssetManager am{renderer,d}; Scene scene; World world{scene,renderer,am}; Editor ed{world};
  Match m=make(MatchPhase::Playing,6); Json s=hudStatus(ed,m); schema(s,"hudStatus"); Json layout=Json::object(); layout.set("screens",Json::array()); Json vals=Json::object(); vals.set("keep",1); layout.set("values",vals); hudMerge(ed,m,layout);
  CHECK(layout["values"]["keep"].asInt()==1&&layout["values"].has("rAliveText")&&layout["values"]["rAliveText"].asString()=="Vivos 6"); CHECK(layout["screens"].size()==1&&layout["screens"].at(0)["id"].asString()=="royale.main"); hudMerge(ed,m,layout); CHECK(layout["screens"].size()==1);
  Json notObj=Json::array(); hudMerge(ed,m,notObj); CHECK(notObj.isArray()); Match idle; Json sidle=hudStatus(ed,idle); schema(sidle,"hudStatus idle");
}
int main(){
  testPhases(); testHostile(); testFeed(); testUtf8(); testMinimap(); testZoneAndVitals(); testEditorActions();
  if(fails){ std::printf("ROYALE HUD TESTS FAILED (%d)\n",fails); return 1; } std::printf("ROYALE HUD TESTS PASSED\n"); return 0; }
