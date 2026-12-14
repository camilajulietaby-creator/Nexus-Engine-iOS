// Madero Royale loot (G04): item table (30 ids, stable), rarity/zone weighted deterministic rolls with the Match RNG, ground items at "Loot NN" / "Loot Raro NN" markers, corpse drops.
// ASSUMPTION (UNVERIFIED against the weapons table of G02): weapon item `ref` = weapon id in contract order (Pistola Costanera 0 ... Ballesta Fragata 10; Remo = 11 is never looted).
// Item ids: 0-10 weapons, 11 reserved (melee, not an item), 12-16 ammo (pistol..sniper), 17-19 heal (venda, botiquin, mate), 20-22 armor 1-3, 23-25 helmet 1-3, 26-29 gadgets (frag, humo, flash, barrera).
#include "Editor.h"
#include "RoyaleTypes.h"
#include "RoyaleWorld.h"
#include <algorithm>
#include <cmath>
namespace nx::editor { namespace royale {
static const ItemDef kItems[]={
  {0,"pistola_costanera","Pistola Costanera",ItemKind::Weapon,Rarity::Common,1,0.f,0,""},{1,"revolver_darsena","Revólver Dársena",ItemKind::Weapon,Rarity::Uncommon,1,0.f,1,""},
  {2,"metralleta_dique","Metralleta Dique",ItemKind::Weapon,Rarity::Uncommon,1,0.f,2,""},{3,"compacta_madero","Compacta Madero",ItemKind::Weapon,Rarity::Common,1,0.f,3,""},
  {4,"fusil_puente","Fusil Puente",ItemKind::Weapon,Rarity::Uncommon,1,0.f,4,""},{5,"carabina_reserva","Carabina Reserva",ItemKind::Weapon,Rarity::Rare,1,0.f,5,""},
  {6,"fusil_ladrillo","Fusil Ladrillo",ItemKind::Weapon,Rarity::Epic,1,0.f,6,""},{7,"escopeta_galpon","Escopeta Galpón",ItemKind::Weapon,Rarity::Uncommon,1,0.f,7,""},
  {8,"doble_cano","Doble Caño",ItemKind::Weapon,Rarity::Rare,1,0.f,8,""},{9,"francotirador_faro","Francotirador Faro",ItemKind::Weapon,Rarity::Rare,1,0.f,9,""},
  {10,"ballesta_fragata","Ballesta Fragata",ItemKind::Weapon,Rarity::Epic,1,0.f,10,""},{11,"remo_reservado","(reservado)",ItemKind::Attachment,Rarity::Common,0,0.f,-1,""},
  {12,"ammo_pistol","Balas de pistola",ItemKind::Ammo,Rarity::Common,30,0.f,0,""},{13,"ammo_smg","Balas de metralleta",ItemKind::Ammo,Rarity::Common,40,0.f,1,""},{14,"ammo_rifle","Balas de fusil",ItemKind::Ammo,Rarity::Common,30,0.f,2,""},
  {15,"ammo_shotgun","Cartuchos",ItemKind::Ammo,Rarity::Common,8,0.f,3,""},{16,"ammo_sniper","Balas de precisión",ItemKind::Ammo,Rarity::Common,5,0.f,4,""},
  {17,"venda","Venda",ItemKind::Heal,Rarity::Common,15,2.f,0,""},{18,"botiquin","Botiquín",ItemKind::Heal,Rarity::Rare,60,5.f,1,""},{19,"mate_energetico","Mate energético",ItemKind::Heal,Rarity::Uncommon,25,4.f,2,""},
  {20,"armadura_1","Chaleco nivel 1",ItemKind::Armor,Rarity::Common,50,0.f,1,""},{21,"armadura_2","Chaleco nivel 2",ItemKind::Armor,Rarity::Rare,75,0.f,2,""},{22,"armadura_3","Chaleco nivel 3",ItemKind::Armor,Rarity::Epic,100,0.f,3,""},
  {23,"casco_1","Casco nivel 1",ItemKind::Helmet,Rarity::Common,40,0.f,1,""},{24,"casco_2","Casco nivel 2",ItemKind::Helmet,Rarity::Rare,60,0.f,2,""},{25,"casco_3","Casco nivel 3",ItemKind::Helmet,Rarity::Epic,80,0.f,3,""},
  {26,"granada_frag","Granada de fragmentación",ItemKind::Gadget,Rarity::Uncommon,1,0.f,0,""},{27,"humo","Humo",ItemKind::Gadget,Rarity::Common,1,0.f,1,""},{28,"aturdidora","Aturdidora",ItemKind::Gadget,Rarity::Uncommon,1,0.f,2,""},{29,"barrera_rapida","Barrera rápida",ItemKind::Gadget,Rarity::Rare,1,0.f,3,""}};
static const int kNItems=(int)(sizeof(kItems)/sizeof(kItems[0]));
// base weight per item (before rarity/zone multipliers); id 11 is never rolled
static const float kBase[kNItems]={3,2,3,3,3,2,1,3,2,2,1,0, 5,4,4,3,2, 6,2,3, 3,2,1, 3,2,1, 2,3,2,1.5f};
static const float kRarW[2][kRarities]={{60,28,10,2},{10,32,38,20}};                       // per marker class (Loot / Loot Raro): Common, Uncommon, Rare, Epic
// zone multipliers per group (0 pistol,1 smg,2 rifle,3 shotgun,4 sniper,5 ammo,6 heal,7 armor,8 helmet,9 gadget)
static const float kZoneMul[kLootZones][kLootGroups]={{1.f,1.1f,.8f,1.4f,.6f,1.f,1.f,.9f,.9f,1.f},      // 0 west bank / galpones: close quarters
  {1.f,1.f,1.f,1.f,1.f,1.f,1.1f,1.f,1.f,1.2f},                                                            // 1 diques / east quay: balanced
  {.8f,1.f,1.4f,.9f,1.2f,1.f,1.f,1.5f,1.5f,1.1f},                                                         // 2 towers / plaza / costanera: contested, better gear
  {1.f,.9f,1.f,.8f,1.5f,1.1f,1.4f,.8f,.8f,.9f}};                                                         // 3 reserve: open, snipers and heals
const ItemDef* itemDef(int id){ return (id>=0&&id<kNItems&&id!=11)?&kItems[id]:nullptr; }
int itemCount(){ return kNItems; }
int itemByKey(const char* key){ if(!key) return -1; for(int i=0;i<kNItems;i++) if(i!=11&&std::string(kItems[i].key)==key) return i; return -1; }
int lootGroupOf(int item){ const ItemDef* d=itemDef(item); if(!d) return -1; switch(d->kind){ case ItemKind::Weapon:{ static const int g[11]={0,0,1,1,2,2,2,3,3,4,4}; return g[item]; } case ItemKind::Ammo: return 5; case ItemKind::Heal: return 6; case ItemKind::Armor: return 7; case ItemKind::Helmet: return 8; case ItemKind::Gadget: return 9; default: return -1; } }
int lootZoneOf(Vec3 p){ if(!std::isfinite(p.x)) return 1; return p.x<108.f?0:p.x<198.f?1:p.x<300.f?2:3; }
float lootWeight(int item,int cls,int zone){ const ItemDef* d=itemDef(item); if(!d) return 0.f; cls=cls?1:0; zone=std::max(0,std::min(kLootZones-1,zone)); return kBase[item]*kRarW[cls][(int)d->rarity]*kZoneMul[zone][lootGroupOf(item)]; }
int lootRoll(Match& m,int cls,int zone){ float tot=0.f; for(int i=0;i<kNItems;i++) tot+=lootWeight(i,cls,zone); float r=frand(m)*tot; int last=0; for(int i=0;i<kNItems;i++){ const float w=lootWeight(i,cls,zone); if(w<=0.f) continue; last=i; if(r<w) return i; r-=w; } return last; }
static void freeObj(Editor& ed,GroundItem& g){ if(g.obj){ ed.world().destroy(g.obj); g.obj=0; } }
int lootSpawn(Editor& ed,Match& m,Vec3 pos,int item,int amount){
  const ItemDef* d=itemDef(item); if(!d||!std::isfinite(pos.x)||!std::isfinite(pos.y)||!std::isfinite(pos.z)||amount<=0||amount>9999||m.items.size()>=4096) return -1;
  GroundItem g; g.item=item; g.amount=amount; g.pos=pos; g.alive=true; g.despawn=-1.f;
  World& w=ed.world(); ObjectId o=w.create(std::string("Botin ")+d->key); if(o){ Transform t; t.position=Vec3{pos.x,pos.y+.2f,pos.z}; t.scale=Vec3{.35f,.35f,.35f}; w.setLocal(o,t); w.addComponent(o,"MeshRenderer"); g.obj=o; }
  m.items.push_back(g); return (int)m.items.size()-1; }
static int ammoItemFor(int weaponRef){ static const int a[11]={12,12,13,13,14,14,14,15,15,16,16}; return (weaponRef>=0&&weaponRef<11)?a[weaponRef]:-1; }
void lootBuild(Editor& ed,Match& m){
  for(GroundItem& g:m.items) freeObj(ed,g); m.items.clear();
  const float scale=std::max(.5f,std::min(2.f,(float)(m.cfg.bots+1)/30.f)); const float prob=std::min(1.f,.85f*(m.cfg.lootBoost?1.35f:1.f)*scale);
  auto place=[&](const std::vector<Vec3>& pts,int cls){ for(const Vec3& p:pts){ if(cls==0&&frand(m)>=prob) continue;
      const int zone=lootZoneOf(p); const int item=lootRoll(m,cls,zone); const ItemDef* d=itemDef(item); if(!d) continue; lootSpawn(ed,m,p,item,d->amount);
      if(d->kind==ItemKind::Weapon){ const int ai=ammoItemFor(d->ref); if(ai>=0&&(cls==1||frand(m)<.7f)) lootSpawn(ed,m,Vec3{p.x+.6f,p.y,p.z},ai,itemDef(ai)->amount*(cls?2:1)); }
      if(cls==1){ int it2=lootRoll(m,1,zone); if(itemDef(it2)->kind==ItemKind::Weapon) it2=(it2%2)?17:18; lootSpawn(ed,m,Vec3{p.x-.6f,p.y,p.z},it2,itemDef(it2)->amount); } } };
  place(m.map.loot,0); place(m.map.lootRare,1); }
void lootTick(Editor& ed,Match& m,float dt){ (void)dt; for(GroundItem& g:m.items){ if(g.alive&&g.despawn>=0.f&&m.time>=g.despawn) g.alive=false; if(!g.alive) freeObj(ed,g); } }
void lootDropCorpse(Editor& ed,Match& m,int who){
  if(who<0||who>=(int)m.c.size()) return; const Combatant& c=m.c[who]; const Inventory& v=c.inv; std::vector<std::pair<int,int>> drops;
  for(int s=0;s<kWeaponSlots;s++) if(v.weapon[s]>=0&&v.weapon[s]<11) drops.push_back({v.weapon[s],1});
  for(int a=0;a<kAmmoTypes;a++) if(v.ammo[a]>0) drops.push_back({12+a,std::min(v.ammo[a],9999)});
  static const int heal[3]={17,18,19}; for(int h=0;h<kHealTypes;h++) for(int n=0;n<std::min(v.heal[h],20);n++) drops.push_back({heal[h],1});
  if(v.armorLevel>=1&&v.armorLevel<=3&&v.armorHp>0.f) drops.push_back({19+v.armorLevel,std::max(1,(int)v.armorHp)}); if(v.helmetLevel>=1&&v.helmetLevel<=3&&v.helmetHp>0.f) drops.push_back({22+v.helmetLevel,std::max(1,(int)v.helmetHp)});
  for(int g=0;g<kGadgetTypes;g++) if(v.gadget[g]>0) drops.push_back({26+g,std::min(v.gadget[g],99)});
  const int n=(int)drops.size(); for(int i=0;i<n;i++){ const float a=6.2831853f*(float)i/(float)std::max(1,n); const Vec3 p{c.pos.x+std::cos(a)*.9f,c.pos.y,c.pos.z+std::sin(a)*.9f}; const int idx=lootSpawn(ed,m,p,drops[i].first,drops[i].second); if(idx>=0){ m.items[idx].fromCorpse=who; m.items[idx].despawn=m.time+240.f; } } }
int lootNearest(const Match& m,Vec3 p,float maxDist){ if(!std::isfinite(p.x)||!std::isfinite(p.y)||!std::isfinite(p.z)||!std::isfinite(maxDist)||maxDist<=0.f) return -1; int best=-1; float bd=maxDist*maxDist;
  for(int i=0;i<(int)m.items.size();i++){ const GroundItem& g=m.items[i]; if(!g.alive) continue; const float dx=g.pos.x-p.x, dy=g.pos.y-p.y, dz=g.pos.z-p.z; const float d=dx*dx+dy*dy+dz*dz; if(d<=bd){ bd=d; best=i; } } return best; }
} }
