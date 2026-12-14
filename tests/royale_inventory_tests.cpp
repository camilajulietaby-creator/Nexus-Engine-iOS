// Madero Royale inventory tests (G02): pickup/drop/swap rules, caps, stacking, auto-equip, conservation + invariants under random operation sequences,
// player actions with hostile JSON. Loot table = test double (tests/royale_g02_mocks.h): items 0-11 weapons, 12-16 ammo(30), 17-19 heal, 20-22 armor, 23-25 helmet, 26-29 gadgets.
#define RM_FX
#define RM_LOOT
#define RM_CORE
#include "royale_g02_mocks.h"
#include <cmath>
#include <limits>
#include <random>
using namespace nx; using namespace nx::editor; using namespace nx::editor::royale;
int fails=0;
static bool near(float a,float b,float e=.01f){ return std::fabs(a-b)<=e; }
enum { W=0, AM=12, HE=17, AR=20, HM=23, GA=26 };
static int put(Match& m,int item,int amount,Vec3 p={1,0,0}){ GroundItem g; g.item=item; g.amount=amount; g.pos=p; m.items.push_back(g); return (int)m.items.size()-1; }
static int groundCount(const Match& m,int item){ int n=0; for(const GroundItem& g:m.items) if(g.alive&&g.item==item) n+=g.amount; return n; }
static void invariants(const Match& m,const Combatant& c){
  const Inventory& v=c.inv; CHECK(v.active>=0&&v.active<kWeaponSlots); CHECK(v.weapon[0]<12&&v.weapon[1]<12&&v.weapon[0]>=-1&&v.weapon[1]>=-1); CHECK(v.weapon[0]<0||v.weapon[0]!=v.weapon[1]);
  for(int s=0;s<kWeaponSlots;s++){ const WeaponDef* d=weaponDef(v.weapon[s]); CHECK(v.mag[s]>=0&&(d?v.mag[s]<=d->mag:v.mag[s]==0)); }
  static const int ac[5]={120,180,180,48,30}; for(int i=0;i<5;i++) CHECK(v.ammo[i]>=0&&v.ammo[i]<=ac[i]); static const int hc[3]={10,4,5}; for(int i=0;i<3;i++) CHECK(v.heal[i]>=0&&v.heal[i]<=hc[i]); static const int gc[4]={5,5,3,3}; for(int i=0;i<4;i++) CHECK(v.gadget[i]>=0&&v.gadget[i]<=gc[i]);
  CHECK(v.armorLevel>=0&&v.armorLevel<=3&&v.helmetLevel>=0&&v.helmetLevel<=3&&v.armorHp>=0.f&&v.helmetHp>=0.f); CHECK((v.armorLevel==0)==(v.armorHp==0.f)); CHECK((v.helmetLevel==0)==(v.helmetHp==0.f));
  for(const GroundItem& g:m.items) CHECK(g.amount>=0&&(g.alive||g.amount>=0)); }
static void pickups(Env& e){
  { Match m=arena(1); Combatant& c=m.c[0]; c.inv.ammo[0]=100; int g=put(m,AM+0,30); CHECK(invPickup(e.ed,m,0,g)); CHECK(c.inv.ammo[0]==120&&m.items[g].alive&&m.items[g].amount==10);   // cap 120: partial
    CHECK(!invPickup(e.ed,m,0,g)); CHECK(c.inv.ammo[0]==120&&m.items[g].amount==10); c.inv.ammo[0]=0; CHECK(invPickup(e.ed,m,0,g)); CHECK(c.inv.ammo[0]==10&&!m.items[g].alive); CHECK(!invPickup(e.ed,m,0,g)); bool pk=false; for(const Event& ev:m.events) if(ev.type==EventType::Pickup) pk=true; CHECK(pk); }
  { Match m=arena(1); Combatant& c=m.c[0]; int g=put(m,HE+1,3); CHECK(invPickup(e.ed,m,0,g)); CHECK(c.inv.heal[1]==3&&!m.items[g].alive); int h=put(m,HE+1,3); CHECK(invPickup(e.ed,m,0,h)); CHECK(c.inv.heal[1]==4&&m.items[h].amount==2); }                 // cap 4
  { Match m=arena(1); Combatant& c=m.c[0]; int g=put(m,GA+2,5); CHECK(invPickup(e.ed,m,0,g)); CHECK(c.inv.gadget[2]==3&&m.items[g].amount==2); }                                                                                       // flash cap 3
  { Match m=arena(1); Combatant& c=m.c[0]; int g=put(m,AR+1,1); CHECK(invPickup(e.ed,m,0,g)); CHECK(c.inv.armorLevel==2&&near(c.inv.armorHp,60.f)); int l1=put(m,AR+0,1); CHECK(!invPickup(e.ed,m,0,l1)&&m.items[l1].alive);   // worse armor refused
    int l3=put(m,AR+2,1); CHECK(invPickup(e.ed,m,0,l3)); CHECK(c.inv.armorLevel==3&&near(c.inv.armorHp,80.f)); CHECK(groundCount(m,AR+1)==1); c.inv.armorHp=10.f; int again=put(m,AR+2,1); CHECK(invPickup(e.ed,m,0,again)&&near(c.inv.armorHp,80.f)&&groundCount(m,AR+2)==1); }   // same level but damaged: swap
  { Match m=arena(1); Combatant& c=m.c[0]; int g=put(m,HM+0,1); CHECK(invPickup(e.ed,m,0,g)&&c.inv.helmetLevel==1&&near(c.inv.helmetHp,20.f)); int h=put(m,HM+2,1); CHECK(invPickup(e.ed,m,0,h)&&c.inv.helmetLevel==3&&groundCount(m,HM+0)==1); }
  { Match m=arena(1); Combatant& c=m.c[0]; int g=put(m,W+0,1); CHECK(invPickup(e.ed,m,0,g)); CHECK(c.inv.weapon[0]==0&&c.inv.mag[0]==12&&c.inv.active==0&&!m.items[g].alive);                       // first weapon: slot 0, full mag, equipped
    int h=put(m,W+4,1); CHECK(invPickup(e.ed,m,0,h)); CHECK(c.inv.weapon[1]==4&&c.inv.mag[1]==30&&c.inv.active==0);                                                                                         // second goes to the free slot, no switch
    int d=put(m,W+0,1); CHECK(!invPickup(e.ed,m,0,d)&&m.items[d].alive); c.inv.mag[0]=5; c.inv.ammo[0]=40; int s=put(m,W+7,1); CHECK(invPickup(e.ed,m,0,s)); CHECK(c.inv.weapon[0]==7&&c.inv.weapon[1]==4&&c.inv.mag[0]==6);   // swap with the active slot
    CHECK(c.inv.ammo[0]==45); CHECK(groundCount(m,W+0)==3); int enc=0; for(const GroundItem& gi:m.items) if(gi.alive&&gi.item==W+0) enc=gi.amount; CHECK(enc==2);                                                      // its 5 rounds returned to the reserve; empty pistol on the ground
    int rp=put(m,W+0,2+9); c.inv.active=1; CHECK(invPickup(e.ed,m,0,rp)); CHECK(c.inv.weapon[1]==0&&c.inv.mag[1]==9); }                                                            // encoded rounds restored
  { Match m=arena(1); Combatant& c=m.c[0]; c.inv.weapon[0]=4; c.inv.mag[0]=3; c.inv.active=0; int g=put(m,W+9,1); CHECK(invPickup(e.ed,m,0,g)); CHECK(c.inv.weapon[1]==9&&c.inv.active==0); }                                                // free slot 1: do not switch away
  { Match m=arena(1); Combatant& c=m.c[0]; c.inv.weapon[1]=4; c.inv.mag[1]=3; c.inv.active=0; int g=put(m,W+9,1); CHECK(invPickup(e.ed,m,0,g)); CHECK(c.inv.weapon[0]==9&&c.inv.active==0&&c.inv.weapon[1]==4); }                          // empty active slot gets it
  { Match m=arena(1); Combatant& c=m.c[0]; int g=put(m,W+0,1,{3.5f,0,0}); CHECK(!invPickup(e.ed,m,0,g)); CHECK(c.inv.weapon[0]==-1); m.items[g].pos={2.9f,0,0}; CHECK(invPickup(e.ed,m,0,g)); }                                           // reach 3 m
}
static void autoPickup(Env& e){
  { Match m=arena(1); Combatant& c=m.c[0]; put(m,AM+1,20,{1,0,0}); put(m,HE,2,{0,0,1.5f}); put(m,GA,1,{1.f,0,1.f}); put(m,W+2,1,{0,0,1}); put(m,AR+0,1,{.5f,0,0}); put(m,AM+0,10,{1.9f,0,0}); put(m,HE+2,1,{5,0,0});
    invAutoPickup(e.ed,m,0); CHECK(c.inv.ammo[1]==20&&c.inv.heal[0]==2&&c.inv.gadget[0]==1&&c.inv.weapon[0]==2&&c.inv.armorLevel==0+0+0+0+0||c.inv.armorLevel==1); CHECK(c.inv.ammo[0]==0&&c.inv.heal[2]==0);     // beyond 1.8 m / 4 pickups per call
    invAutoPickup(e.ed,m,0); CHECK(c.inv.armorLevel==1); CHECK(c.inv.ammo[0]==0); }
  { Match m=arena(1); Combatant& c=m.c[0]; c.inv.weapon[0]=4; c.inv.weapon[1]=7; c.inv.mag[0]=c.inv.mag[1]=1; int g=put(m,W+9,1); invAutoPickup(e.ed,m,0); CHECK(m.items[g].alive&&c.inv.weapon[0]==4&&c.inv.weapon[1]==7); }      // no automatic weapon swapping
  { Match m=arena(1); Combatant& c=m.c[0]; c.inv.armorLevel=2; c.inv.armorHp=60.f; put(m,AR+2,1); invAutoPickup(e.ed,m,0); CHECK(c.inv.armorLevel==2); CHECK(invPickup(e.ed,m,0,0)&&c.inv.armorLevel==3); }                                      // auto never swaps armor, manual does
  { Match m=arena(1); put(m,AM+0,10); m.c[0].state=CState::Downed; invAutoPickup(e.ed,m,0); CHECK(m.items[0].alive); invAutoPickup(e.ed,m,-1); invAutoPickup(e.ed,m,5); }
}
static void switchDrop(Env& e){
  { Match m=arena(1); Combatant& c=m.c[0]; giveWeapon(c,0,0,5,10); c.inv.weapon[1]=4; c.inv.mag[1]=7; c.inv.active=0; c.reloadLeft=1.f; CHECK(invSwitch(e.ed,m,0,1)); CHECK(c.inv.active==1&&c.reloadLeft==0.f&&c.fireCd>=.29f); CHECK(!invSwitch(e.ed,m,0,1)); CHECK(!invSwitch(e.ed,m,0,2)&&!invSwitch(e.ed,m,0,-1)&&!invSwitch(e.ed,m,0,1<<30)&&!invSwitch(e.ed,m,3,0)); CHECK(c.inv.active==1); }
  { Match m=arena(1); Combatant& c=m.c[0]; giveWeapon(c,0,0,5,10); CHECK(invSwitch(e.ed,m,0,1)&&c.inv.active==1&&c.inv.weapon[1]==-1); }                                       // empty slot = Remo
  { Match m=arena(1); Combatant& c=m.c[0]; giveWeapon(c,0,0,5,118); CHECK(invDrop(e.ed,m,0,0)); CHECK(c.inv.weapon[0]==-1&&c.inv.mag[0]==0&&c.inv.ammo[0]==120); CHECK(groundCount(m,AM+0)==3&&groundCount(m,W+0)==2); CHECK(!invDrop(e.ed,m,0,0)&&!invDrop(e.ed,m,0,1)); }   // 2 rounds to the reserve, 3 on the ground (cap)
  { Match m=arena(1); Combatant& c=m.c[0]; c.inv.ammo[2]=75; CHECK(invDrop(e.ed,m,0,2+2)); CHECK(c.inv.ammo[2]==45&&groundCount(m,AM+2)==30); c.inv.ammo[2]=7; CHECK(invDrop(e.ed,m,0,4)&&c.inv.ammo[2]==0&&groundCount(m,AM+2)==37); CHECK(!invDrop(e.ed,m,0,4)); }
  { Match m=arena(1); Combatant& c=m.c[0]; c.inv.heal[1]=2; c.inv.gadget[3]=1; CHECK(invDrop(e.ed,m,0,8)&&c.inv.heal[1]==1&&groundCount(m,HE+1)==1); CHECK(invDrop(e.ed,m,0,13)&&c.inv.gadget[3]==0); CHECK(!invDrop(e.ed,m,0,13)&&!invDrop(e.ed,m,0,7)); }
  { Match m=arena(1); for(int s:{-1,-100,14,15,100,1<<30,-(1<<30),(int)std::numeric_limits<int>::min(),(int)std::numeric_limits<int>::max()}) CHECK(!invDrop(e.ed,m,0,s)); CHECK(!invDrop(e.ed,m,-1,0)&&!invDrop(e.ed,m,4,0)); CHECK(m.items.empty()); }
  { Match m=arena(1); Combatant& c=m.c[0]; c.inv.heal[0]=1; c.hp=50.f; CHECK(invUse(e.ed,m,0,(int)ItemKind::Heal,0)&&c.useLeft>0.f); c.useLeft=0.f; c.inv.gadget[0]=1; c.aimDir={0,0,1}; CHECK(invUse(e.ed,m,0,(int)ItemKind::Gadget,0)&&c.inv.gadget[0]==0);
    giveWeapon(c,0,0,2,10); CHECK(invUse(e.ed,m,0,(int)ItemKind::Ammo,0)&&c.reloadLeft>0.f); for(int k:{(int)ItemKind::Armor,(int)ItemKind::Helmet,(int)ItemKind::Attachment,-1,99,1<<30,-(1<<30)}) CHECK(!invUse(e.ed,m,0,k,0)); CHECK(!invUse(e.ed,m,0,(int)ItemKind::Heal,-1)&&!invUse(e.ed,m,0,(int)ItemKind::Heal,99)&&!invUse(e.ed,m,0,(int)ItemKind::Gadget,1<<30)); }
  { Match m=arena(1); m.phase=MatchPhase::Plane; put(m,AM,5); CHECK(!invPickup(e.ed,m,0,0)); m.phase=MatchPhase::Playing; for(int g:{-1,1,1<<30,-(1<<30)}) CHECK(!invPickup(e.ed,m,0,g)); CHECK(!invPickup(e.ed,m,-1,0)&&!invPickup(e.ed,m,3,0)); m.items[0].item=999; CHECK(!invPickup(e.ed,m,0,0)); m.items[0].item=AM; m.items[0].amount=-4; CHECK(!invPickup(e.ed,m,0,0)); }
}
// conservation: total rounds per ammo type, heal/gadget units, weapons and armor items are constant under any sequence of pickup/drop/swap/switch
static void conservation(Env& e){
  std::mt19937 rng(777); for(int round=0;round<12;round++){ Match m=arena(2); Combatant& c=m.c[0]; m.c[1].pos={900,0,900};
    for(int i=0;i<60;i++){ const int k=(int)(rng()%6); Vec3 p{(float)(rng()%5)-2.f,0.f,(float)(rng()%5)-2.f}; switch(k){ case 0: put(m,W+(int)(rng()%12),2,p); break; case 1: put(m,AM+(int)(rng()%5),1+(int)(rng()%60),p); break; case 2: put(m,HE+(int)(rng()%3),1+(int)(rng()%4),p); break; case 3: put(m,AR+(int)(rng()%3),1,p); break; case 4: put(m,HM+(int)(rng()%3),1,p); break; default: put(m,GA+(int)(rng()%4),1+(int)(rng()%3),p); } }
    auto ledger=[&](long* out){ for(int i=0;i<64;i++) out[i]=0; for(int t=0;t<5;t++){ out[t]=c.inv.ammo[t]; for(int s=0;s<2;s++){ const WeaponDef* d=weaponDef(c.inv.weapon[s]); if(d&&(int)d->ammo==t) out[t]+=c.inv.mag[s]; } for(const GroundItem& g:m.items) if(g.alive&&g.item==AM+t) out[t]+=g.amount; }
      for(int t=0;t<3;t++){ out[5+t]=c.inv.heal[t]; for(const GroundItem& g:m.items) if(g.alive&&g.item==HE+t) out[5+t]+=g.amount; } for(int t=0;t<4;t++){ out[8+t]=c.inv.gadget[t]; for(const GroundItem& g:m.items) if(g.alive&&g.item==GA+t) out[8+t]+=g.amount; }
      int w=0; for(int s=0;s<2;s++) if(c.inv.weapon[s]>=0) w++; for(const GroundItem& g:m.items) if(g.alive&&g.item<12) w+=1; out[12]=w; int a=c.inv.armorLevel>0, h=c.inv.helmetLevel>0; for(const GroundItem& g:m.items) if(g.alive){ if(g.item>=AR&&g.item<AR+3) a++; if(g.item>=HM&&g.item<HM+3) h++; } out[13]=a; out[14]=h; };
    long before[64], after[64]; for(int t=0;t<5;t++) c.inv.ammo[t]=(int)(rng()%20); ledger(before);
    for(int step=0;step<3000;step++){ const int op=(int)(rng()%8); c.pos={(float)(rng()%5)-2.f,0.f,(float)(rng()%5)-2.f};
      switch(op){ case 0: invPickup(e.ed,m,0,(int)(rng()%(m.items.size()+2))-1); break; case 1: invAutoPickup(e.ed,m,0); break; case 2: invSwitch(e.ed,m,0,(int)(rng()%4)-1); break; case 3: invDrop(e.ed,m,0,(int)(rng()%16)-1); break;
        case 4: invPickup(e.ed,m,0,(int)(rng()%m.items.size())); break; case 5: invDrop(e.ed,m,0,(int)(rng()%2)); break; case 6: invDrop(e.ed,m,0,2+(int)(rng()%5)); break; default: invPickup(e.ed,m,0,(int)(rng()%m.items.size())); }
      invariants(m,c); }
    ledger(after); for(int i=0;i<15;i++){ if(before[i]!=after[i]) std::printf("ledger %d: %ld -> %ld\n",i,before[i],after[i]); CHECK(before[i]==after[i]); } } }
static void actions(Env& e){
  Editor& ed=e.ed; Json r;
  for(const char* id:{"royale.fire","royale.aim","royale.reload","royale.switch","royale.pickup","royale.use","royale.drop","royale.throw","royale.jump","royale.crouch","royale.match.start","royale.match.stop","royale.status"}) CHECK(ed.perform(id,Json::object())["ok"].isBool());
  CHECK(!ed.perform("royale.fire",Json::object())["ok"].asBool());       // no match running
  Json st=Json::object(); st.set("seed",9); st.set("bots",3); CHECK(ed.perform("royale.match.start",st)["ok"].asBool()); Match* m=royaleMatch(ed); CHECK(m!=nullptr); if(!m) return;
  CHECK(!ed.perform("royale.fire",Json::object())["ok"].asBool());       // plane phase
  CHECK(ed.perform("royale.jump",Json::object())["ok"].asBool()&&m->c[0].state==CState::Falling);
  m->phase=MatchPhase::Playing; m->c[0].state=CState::Alive; m->c[0].team=0; giveWeapon(m->c[0],0,0,12,24); m->c[1].pos={0,0,6}; m->c[0].aimDir={0,0,1};
  Json a=Json::object(); a.set("down",true); Json dir=Json::array(); dir.push(0.0); dir.push(-.15); dir.push(1.0); a.set("dir",dir); r=ed.perform("royale.fire",a); CHECK(r["ok"].asBool()); CHECK(m->c[0].firing&&m->c[0].inv.mag[0]==11); a.set("down",false); CHECK(ed.perform("royale.fire",a)["ok"].asBool()&&!m->c[0].firing);
  Json on=Json::object(); on.set("on",true); CHECK(ed.perform("royale.aim",on)["ok"].asBool()&&m->c[0].aiming); CHECK(ed.perform("royale.crouch",on)["ok"].asBool()&&m->c[0].crouching); on.set("on",false); ed.perform("royale.crouch",on); CHECK(!m->c[0].crouching);
  CHECK(ed.perform("royale.reload",Json::object())["ok"].asBool()&&m->c[0].reloadLeft>0.f); m->c[0].reloadLeft=0.f;
  m->c[0].inv.weapon[1]=4; m->c[0].inv.mag[1]=3; Json sw=Json::object(); sw.set("slot",1); CHECK(ed.perform("royale.switch",sw)["done"].asBool()&&m->c[0].inv.active==1);
  int g=put(*m,AM+0,10); m->c[0].pos={0,0,0}; Json pk=Json::object(); CHECK(ed.perform("royale.pickup",pk)["done"].asBool()&&m->c[0].inv.ammo[0]==34); pk.set("index",g); CHECK(!ed.perform("royale.pickup",pk)["done"].asBool());
  Json dr=Json::object(); dr.set("slot",3); CHECK(ed.perform("royale.drop",dr)["ok"].asBool());
  Json us=Json::object(); us.set("kind","heal"); us.set("ref",0); m->c[0].hp=50.f; m->c[0].inv.heal[0]=1; CHECK(ed.perform("royale.use",us)["done"].asBool()); m->c[0].useLeft=0.f; Json th=Json::object(); th.set("gadget","frag"); m->c[0].inv.gadget[0]=1; CHECK(ed.perform("royale.throw",th)["done"].asBool()&&m->c[0].inv.gadget[0]==0);
  // hostile arguments: every action must answer with ok:false (or a harmless done:false) and leave the inventory valid
  const double nan=std::numeric_limits<double>::quiet_NaN(), inf=std::numeric_limits<double>::infinity(); std::vector<Json> bad; bad.push_back(Json()); bad.push_back(Json(true)); bad.push_back(Json("x")); bad.push_back(Json::array()); bad.push_back(Json(5));
  for(const char* key:{"slot","down","on","kind","ref","gadget","index","dir"}){ for(Json v:{Json("a"),Json(nan),Json(inf),Json(-inf),Json(1e300),Json(-1e300),Json(-1),Json(1<<30),Json(true),Json::array(),Json::object(),Json()}){ Json o=Json::object(); o.set(key,v); bad.push_back(o); } }
  Json bd=Json::object(); Json d3=Json::array(); d3.push(nan); d3.push(inf); d3.push("a"); bd.set("dir",d3); bd.set("down",true); bad.push_back(bd);
  int rejected=0; for(const char* id:{"royale.fire","royale.aim","royale.reload","royale.switch","royale.pickup","royale.use","royale.drop","royale.throw","royale.jump","royale.crouch"}) for(const Json& b:bad){ m->c[0].state=CState::Alive; Json rr=ed.perform(id,b); CHECK(rr["ok"].isBool()); if(!rr["ok"].asBool()){ rejected++; CHECK(rr["error"].isString()&&!rr["error"].asString().empty()); } invariants(*m,m->c[0]); CHECK(std::isfinite(m->c[0].aimDir.x+m->c[0].aimDir.y+m->c[0].aimDir.z)); }
  CHECK(rejected>100);
  m->c[0].state=CState::Dead; CHECK(!ed.perform("royale.reload",Json::object())["ok"].asBool()); CHECK(!ed.perform("royale.jump",Json::object())["ok"].asBool());
}
int main(){ Env e; pickups(e); autoPickup(e); switchDrop(e); conservation(e); actions(e);
  if(fails){ std::printf("ROYALE INVENTORY TESTS FAILED (%d)\n",fails); return 1; } std::printf("ROYALE INVENTORY TESTS PASSED\n"); return 0; }
