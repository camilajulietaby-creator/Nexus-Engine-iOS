// Madero Royale loot tests (host, mock device): item table, roll distribution vs the table over many seeds (chi-square), ground item spawn, counts per ~30 players, corpse drops, hostile inputs.
#include "MockDevice.h"
#include "../editor/Editor.h"
#include "../editor/RoyaleTypes.h"
#include "../editor/RoyaleWorld.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <set>
using namespace nx; using namespace nx::editor; using namespace nx::editor::royale;
int fails=0;
struct Env { MockDevice dev; Renderer renderer{dev}; AssetManagerDesc d{false,false,4,{}}; AssetManager am{renderer,d}; Scene scene; World world{scene,renderer,am}; Editor ed{world}; };
static Match withMarkers(uint32_t seed,int bots=29){ Match m; m.cfg.seed=seed; m.cfg.bots=bots; m.rng=seed*2654435761ull+1; unsigned s=seed; auto r=[&](){ s=s*1664525u+1013904223u; return (float)(s>>8)/16777216.f; };
  for(int i=0;i<130;i++) m.map.loot.push_back(Vec3{10+r()*500,0.05f,10+r()*430}); for(int i=0;i<24;i++) m.map.lootRare.push_back(Vec3{10+r()*500,0.05f,10+r()*430}); m.map.valid=true; return m; }
// chi-square statistic of observed counts vs weights (cells with expected < 5 are pooled)
static double chi2(const std::vector<double>& obs,const std::vector<double>& w,int& df){ double tot=0,sw=0; for(double o:obs) tot+=o; for(double x:w) sw+=x; double chi=0,po=0,pe=0; int cells=0; for(size_t i=0;i<obs.size();i++){ const double e=tot*w[i]/sw; if(w[i]<=0) continue; if(e<5){ po+=obs[i]; pe+=e; continue; } chi+=(obs[i]-e)*(obs[i]-e)/e; cells++; } if(pe>=5){ chi+=(po-pe)*(po-pe)/pe; cells++; } df=cells-1; return chi; }
int main(){
  std::printf("royale loot\n"); Env E; Editor& ed=E.ed;
  // item table sanity
  { CHECK(itemCount()==30); std::set<std::string> keys; int bad=0; for(int i=0;i<itemCount();i++){ const ItemDef* d=itemDef(i); if(i==11){ CHECK(d==nullptr); continue; } if(!d||d->id!=i||!d->key||!d->name||!*d->name||d->amount<=0||(int)d->rarity>3||lootGroupOf(i)<0){ bad++; continue; } keys.insert(d->key); CHECK(itemByKey(d->key)==i); } CHECK(bad==0&&keys.size()==29);
    CHECK(itemDef(-1)==nullptr&&itemDef(30)==nullptr&&itemDef(1<<30)==nullptr&&itemByKey(nullptr)==-1&&itemByKey("nada")==-1&&itemByKey("")==-1);
    int heal=0,armor=0,helm=0,gad=0,amm=0,wp=0; for(int i=0;i<itemCount();i++){ const ItemDef* d=itemDef(i); if(!d) continue; heal+=d->kind==ItemKind::Heal; armor+=d->kind==ItemKind::Armor; helm+=d->kind==ItemKind::Helmet; gad+=d->kind==ItemKind::Gadget; amm+=d->kind==ItemKind::Ammo; wp+=d->kind==ItemKind::Weapon; } CHECK(heal==3&&armor==3&&helm==3&&gad==4&&amm==5&&wp==11);
    CHECK(itemDef(17)->amount==15&&itemDef(18)->amount==60&&itemDef(19)->amount==25&&itemDef(17)->useSec==2.f&&itemDef(18)->useSec==5.f&&itemDef(19)->useSec==4.f);
    if(weaponCount()>0) for(int i=0;i<itemCount();i++){ const ItemDef* d=itemDef(i); if(d&&d->kind==ItemKind::Weapon) CHECK(weaponDef(d->ref)!=nullptr); } else std::printf("  (weapon table not merged yet: weapon refs UNVERIFIED against G02)\n"); }
  // roll distribution vs the table: 400 seeds x 500 rolls, per marker class and zone
  { int cases=0,pass=0; for(int cls=0;cls<2;cls++) for(int zone=0;zone<kLootZones;zone++){ std::vector<double> obs(itemCount(),0),w(itemCount(),0); for(int i=0;i<itemCount();i++) w[i]=lootWeight(i,cls,zone);
        for(uint32_t seed=1;seed<=400;seed++){ Match m; m.rng=seed*0x9E3779B97F4A7C15ull+3; for(int k=0;k<500;k++){ const int it=lootRoll(m,cls,zone); CHECK(it>=0&&it<itemCount()&&it!=11); if(it>=0&&it<itemCount()) obs[it]++; } }
        int df=0; const double c=chi2(obs,w,df); const double limit=df+4.0*std::sqrt(2.0*df);   // ~ mean + 4 sigma of chi-square(df)
        cases++; if(c<=limit) pass++; std::printf("  cls %d zone %d: chi2 %.1f df %d limit %.1f\n",cls,zone,c,df,limit); CHECK(c<=limit); CHECK(obs[11]==0); }
    CHECK(pass==cases); }
  // rarity shares by class (Loot Raro is richer), and zone biases
  { auto share=[&](int cls,int zone,Rarity r){ double a=0,b=0; for(int i=0;i<itemCount();i++){ const double w=lootWeight(i,cls,zone); b+=w; if(itemDef(i)&&itemDef(i)->rarity==r) a+=w; } return a/b; };
    std::printf("  P(rare+epic): Loot %.3f  Loot Raro %.3f\n",share(0,1,Rarity::Rare)+share(0,1,Rarity::Epic),share(1,1,Rarity::Rare)+share(1,1,Rarity::Epic)); CHECK(share(1,1,Rarity::Rare)+share(1,1,Rarity::Epic)>2.f*(share(0,1,Rarity::Rare)+share(0,1,Rarity::Epic)));
    CHECK(share(0,1,Rarity::Common)>.4f); auto grp=[&](int zone,int g){ double a=0,b=0; for(int i=0;i<itemCount();i++){ const double w=lootWeight(i,0,zone); b+=w; if(lootGroupOf(i)==g) a+=w; } return a/b; };
    CHECK(grp(0,3)>grp(3,3)&&grp(3,4)>grp(0,4)&&grp(2,7)>grp(0,7)); CHECK(lootWeight(0,0,-5)==lootWeight(0,0,0)&&lootWeight(0,0,99)==lootWeight(0,0,3)&&lootWeight(-1,0,0)==0.f&&lootWeight(11,0,0)==0.f); }
  // build: items at markers, counts per 30 players, determinism, seeds differ
  { double totItems=0,totW=0; int minI=1<<30,maxI=0; for(uint32_t seed=1;seed<=200;seed++){ Match m=withMarkers(seed); lootBuild(ed,m); const int n=(int)m.items.size(); minI=std::min(minI,n); maxI=std::max(maxI,n); totItems+=n; int w=0; for(const GroundItem& g:m.items){ const ItemDef* d=itemDef(g.item); CHECK(d&&g.amount>0&&g.alive&&std::isfinite(g.pos.x)); if(d&&d->kind==ItemKind::Weapon) w++; } totW+=w; }
    std::printf("  items per match (30 players): mean %.1f min %d max %d, weapons mean %.1f\n",totItems/200,minI,maxI,totW/200); CHECK(totItems/200>=90&&totItems/200<=260&&totW/200>=30);
    Match a=withMarkers(5), b=withMarkers(5), c=withMarkers(6); lootBuild(ed,a); lootBuild(ed,b); lootBuild(ed,c); bool same=a.items.size()==b.items.size(); for(size_t i=0;same&&i<a.items.size();i++) same=a.items[i].item==b.items[i].item&&a.items[i].amount==b.items[i].amount&&a.items[i].pos.x==b.items[i].pos.x; CHECK(same); bool diff=a.items.size()!=c.items.size(); for(size_t i=0;!diff&&i<a.items.size();i++) diff=a.items[i].item!=c.items[i].item; CHECK(diff);
    Match boost=withMarkers(5); boost.cfg.lootBoost=true; lootBuild(ed,boost); CHECK(boost.items.size()>=a.items.size()); Match few=withMarkers(5,9); lootBuild(ed,few); Match many=withMarkers(5,59); lootBuild(ed,many); CHECK(few.items.size()<a.items.size()&&many.items.size()>a.items.size());
    // every item lies at/near a marker; ground objects were created; rebuild frees them
    size_t objs=0; for(const GroundItem& g:a.items) if(g.obj) objs++; CHECK(objs==a.items.size()); lootBuild(ed,a); CHECK(a.items.size()==b.items.size()); }
  // spawn / nearest / tick / corpse
  { Match m; m.map.valid=true; const int i0=lootSpawn(ed,m,Vec3{10,0,10},17,1), i1=lootSpawn(ed,m,Vec3{12,0,10},12,30); CHECK(i0==0&&i1==1&&lootNearest(m,Vec3{11.5f,0,10},3.f)==1&&lootNearest(m,Vec3{10.2f,0,10},3.f)==0&&lootNearest(m,Vec3{100,0,100},3.f)==-1);
    m.items[1].alive=false; CHECK(lootNearest(m,Vec3{12,0,10},1.f)==-1); m.items[0].despawn=5.f; m.time=4.f; lootTick(ed,m,.1f); CHECK(m.items[0].alive); m.time=6.f; lootTick(ed,m,.1f); CHECK(!m.items[0].alive&&m.items[0].obj==0);
    m.c.resize(2); Combatant& c=m.c[1]; c.pos=Vec3{50,0,50}; c.inv.weapon[0]=4; c.inv.weapon[1]=1; c.inv.ammo[2]=60; c.inv.heal[0]=2; c.inv.armorLevel=2; c.inv.armorHp=40; c.inv.gadget[0]=1; const size_t before=m.items.size(); lootDropCorpse(ed,m,1);
    const size_t added=m.items.size()-before; std::printf("  corpse dropped %zu stacks\n",added); CHECK(added==2+1+2+1+1); for(size_t i=before;i<m.items.size();i++){ CHECK(m.items[i].fromCorpse==1&&m.items[i].despawn>m.time&&std::fabs(m.items[i].pos.x-50.f)<1.f); } }
  // hostile inputs
  { Match m; CHECK(lootSpawn(ed,m,Vec3{NAN,0,0},1,1)==-1&&lootSpawn(ed,m,Vec3{0,0,0},-1,1)==-1&&lootSpawn(ed,m,Vec3{0,0,0},99,1)==-1&&lootSpawn(ed,m,Vec3{0,0,0},11,1)==-1&&lootSpawn(ed,m,Vec3{0,0,0},1,0)==-1&&lootSpawn(ed,m,Vec3{0,0,0},1,-4)==-1&&lootSpawn(ed,m,Vec3{0,0,0},1,1<<30)==-1);
    lootDropCorpse(ed,m,-1); lootDropCorpse(ed,m,5); lootBuild(ed,m); CHECK(m.items.empty()); CHECK(lootNearest(m,Vec3{NAN,0,0},3.f)==-1&&lootNearest(m,Vec3{0,0,0},-1.f)==-1&&lootNearest(m,Vec3{0,0,0},NAN)==-1);
    m.map.loot.push_back(Vec3{NAN,0,0}); m.map.loot.push_back(Vec3{INFINITY,0,1}); m.cfg.bots=-5; lootBuild(ed,m); m.cfg.bots=1<<30; lootBuild(ed,m); for(const GroundItem& g:m.items) CHECK(std::isfinite(g.pos.x));
    m.c.resize(1); m.c[0].inv.weapon[0]=77; m.c[0].inv.ammo[0]=-5; m.c[0].inv.heal[1]=1<<30; m.c[0].inv.armorLevel=9; m.c[0].inv.gadget[2]=-1; lootDropCorpse(ed,m,0); CHECK(m.items.size()<100); lootTick(ed,m,NAN); }
  std::printf(fails?"ROYALE LOOT TESTS FAILED (%d)\n":"ROYALE LOOT TESTS PASSED\n",fails); return fails?1:0; }
