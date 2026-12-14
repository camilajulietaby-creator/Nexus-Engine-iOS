#pragma once
// MADERO ROYALE shared contract (written by the lead). Every module (editor/EditorRoyale*.cpp) implements the functions declared here and may
// ONLY call other modules through these declarations. Add fields/functions here only if you must: append, never rename or reorder, and tell the lead.
// Offline battle royale vs bots (no networking). Original game: names, art and rules are original (no Free Fire / Garena assets or names).
#include "../engine/core/Math.h"
#include "../engine/core/Json.h"
#include "../engine/world/World.h"
#include <cstdint>
#include <functional>
#include <string>
#include <vector>
namespace nx::editor { class Editor; }
namespace nx::editor::royale {
constexpr int kMaxCombatants=64, kWeaponSlots=2, kAmmoTypes=5, kHealTypes=3, kGadgetTypes=4;
enum class AmmoType:uint8_t { Pistol, Smg, Rifle, Shotgun, Sniper };
enum class WeaponClass:uint8_t { Pistol, Smg, Rifle, Shotgun, Sniper, Melee };
enum class Rarity:uint8_t { Common, Uncommon, Rare, Epic };
enum class ItemKind:uint8_t { Weapon, Ammo, Heal, Armor, Helmet, Gadget, Attachment };
enum class MatchPhase:uint8_t { Idle, Lobby, Plane, Playing, Ended };
enum class CState:uint8_t { Waiting, InPlane, Falling, Gliding, Alive, Downed, Dead };
enum class EventType:uint8_t { Shot, Hit, Kill, Down, Revive, Pickup, Reload, Heal, Gadget, Explosion, ZoneShrink, ZoneWarn, PlaneJump, Land, Win, Lose, Ping, Emote };
// ---------------------------------------------------------------- data tables (owners: weapons -> R04, items -> R09, gadgets -> R06)
struct WeaponDef { int id; const char* key; const char* name; WeaponClass cls; AmmoType ammo; float damage, headMult, rps /*rounds per s*/, range, falloffStart, spreadHip, spreadAim, recoil, moveSpreadMult, reloadSec;
                   int mag, pellets; bool automatic; Rarity rarity; const char* model; const char* sound; };
struct ItemDef { int id; const char* key; const char* name; ItemKind kind; Rarity rarity; int amount /*ammo count, hp healed, armor points, gadget count*/; float useSec; int ref /*weapon id / ammo type / heal type / armor level*/; const char* model; };
struct GadgetDef { int id; const char* key; const char* name; float fuseSec, radius, damage, durationSec, cooldownSec; };
// ---------------------------------------------------------------- state
struct Inventory { int weapon[kWeaponSlots]={-1,-1}; int mag[kWeaponSlots]={0,0}; int ammo[kAmmoTypes]={0,0,0,0,0}; int heal[kHealTypes]={0,0,0} /*bandage, medkit, energy*/; int gadget[kGadgetTypes]={0,0,0,0} /*frag, smoke, flash, barrier*/; int armorLevel=0, helmetLevel=0; float armorHp=0.f, helmetHp=0.f; int active=0; };
struct Combatant {
  int id=0, team=0; bool human=false, bot=false; ObjectId obj=0; CState state=CState::Waiting; Vec3 pos{}, vel{}; float yaw=0.f;
  float hp=100.f, hpMax=100.f; Inventory inv; int kills=0, assists=0; float damageDealt=0.f; int placement=0; float diedAt=-1.f;
  bool firing=false, aiming=false, crouching=false, sprinting=false; Vec3 aimDir{0,0,1};      // set by input (human) or bot skills
  float fireCd=0.f, reloadLeft=0.f, useLeft=0.f; int useItem=-1; float lastHitAt=-100.f; int lastAttacker=-1;
  float chute=0.f /*0 none, 1 open*/; float spreadNow=0.f; float recoilNow=0.f;
  // bot brain scratch (owner R07/R08)
  int difficulty=1 /*0 easy,1 normal,2 hard*/; int botState=0, target=-1; Vec3 goal{}; float think=0.f, stateT=0.f, strafeT=0.f; float reactionLeft=0.f; Vec3 lastSeen{};
  // squad (R12)
  int squadId=-1; float reviveProgress=0.f; int reviver=-1;
};
struct GroundItem { int item=-1; int amount=1; Vec3 pos{}; ObjectId obj=0; bool alive=true; float despawn=-1.f; int fromCorpse=-1; };
struct ZonePhase { float waitSec, shrinkSec, radius /*end radius m*/, dmgPerSec; };
struct Zone { Vec3 center{}, nextCenter{}; float radius=0.f, nextRadius=0.f, startRadius=0.f; int phase=0 /*0 = before first shrink*/; float phaseT=0.f; bool shrinking=false, finalPhase=false; float dmgPerSec=1.f; };
struct Event { EventType type; int a=-1, b=-1; float value=0.f; int extra=0; Vec3 pos{}; float t=0.f; };
struct KillFeedEntry { float t=0.f; int killer=-1, victim=-1, weapon=-1; bool head=false; std::string text; };
struct MatchConfig { uint32_t seed=1; int bots=29; int squadSize=1 /*1 solo, 2 duo*/; int difficulty=1; float zoneSpeed=1.f; bool lootBoost=false; bool fastDrop=false; };
struct PlanePath { Vec3 start{}, end{}; float speed=60.f, height=180.f, t=0.f, length=1.f; bool active=false; };
struct MapMarkers { std::vector<Vec3> loot /*"Loot NN" ground loot points*/, lootRare /*"Loot Raro NN"*/, spawns /*"Aterrizaje NN" bot landing hints*/, cover; Vec3 mapMin{0,0,0}, mapMax{600,0,450}; bool valid=false; };
struct Match {
  MatchConfig cfg; MatchPhase phase=MatchPhase::Idle; float time=0.f; uint64_t rng=1; int human=0 /*index of the human in `c`*/; int aliveCount=0;
  std::vector<Combatant> c; Zone zone; PlanePath plane; MapMarkers map; std::vector<GroundItem> items; std::vector<Event> events /*drained by HUD/FX each frame*/; std::vector<KillFeedEntry> feed;
  int winnerTeam=-1; bool humanWon=false; float endT=0.f;
};
inline float frand(Match& m){ m.rng=m.rng*6364136223846793005ULL+1442695040888963407ULL; return (float)((m.rng>>40)&0xFFFFFF)/16777216.f; }
inline void pushEvent(Match& m,EventType t,int a=-1,int b=-1,float v=0.f,int extra=0,Vec3 pos={}){ Event e; e.type=t; e.a=a; e.b=b; e.value=v; e.extra=extra; e.pos=pos; e.t=m.time; m.events.push_back(e); if(m.events.size()>512) m.events.erase(m.events.begin(),m.events.begin()+256); }
// ================================================================ module interfaces (stubs exist in every owner file; implement your own, call others freely)
// ---- R01 core (EditorRoyale.cpp): match lifecycle ----
void royaleReg(Editor& ed,const char* id,const char* label,std::function<Json(const Json&)> fn);   // registers an editor action (menu "Royale")
Match* royaleMatch(Editor& ed);                                                                        // the live match or nullptr when no match runs

void matchStart(Editor& ed,Match& m,const MatchConfig& cfg);   // builds combatants, collects markers, calls dropStart/zoneInit/lootBuild/botsSpawn/squadInit
void matchStop(Editor& ed,Match& m);                           // removes spawned objects, resets state
void matchTick(Editor& ed,Match& m,float dt);                  // calls the module ticks in this order: dropTick, zoneTick, weaponTick, combatTick, gadgetsTick, botsTick, lootTick, squadTick, fxTick, then win check
Json matchStatus(Editor& ed,const Match& m);                    // json for royale.status (delegates the HUD part to hudStatus)
// ---- R02 drop (EditorRoyaleDrop.cpp): plane + parachute ----
void dropStart(Editor& ed,Match& m); void dropTick(Editor& ed,Match& m,float dt); bool dropJump(Editor& ed,Match& m,int who); void dropChute(Editor& ed,Match& m,int who,bool open);
// ---- R03 zone (EditorRoyaleZone.cpp) ----
void zoneInit(Editor& ed,Match& m); void zoneTick(Editor& ed,Match& m,float dt); float zoneDistOutside(const Match& m,Vec3 p) /*<=0 inside*/; const ZonePhase& zonePhaseDef(int phase); int zonePhaseCount();
// ---- R04 weapons (EditorRoyaleWeapons.cpp) ----
const WeaponDef* weaponDef(int id); int weaponCount(); int weaponByKey(const char* key);
bool weaponFire(Editor& ed,Match& m,int shooter);              // one trigger pull using c.aimDir / spread; hitscan or pellets; calls damage() for hits
bool weaponReload(Editor& ed,Match& m,int who); void weaponTick(Editor& ed,Match& m,float dt);   // cooldowns, auto-fire for c.firing, reload completion, spread/recoil recovery
// ---- R05 combat (EditorRoyaleCombat.cpp) ----
void damage(Editor& ed,Match& m,int victim,float amount,bool head,int attacker,int weaponId);       // armor/helmet absorption, down/death, kill feed, events, drops corpse loot
bool healStart(Editor& ed,Match& m,int who,int healType); void combatTick(Editor& ed,Match& m,float dt); void eliminate(Editor& ed,Match& m,int victim,int attacker,int weaponId);
// ---- R06 gadgets (EditorRoyaleGadgets.cpp) ----
const GadgetDef* gadgetDef(int id); bool gadgetThrow(Editor& ed,Match& m,int who,int gadgetId); void gadgetsTick(Editor& ed,Match& m,float dt);
// ---- R07 bots brain (EditorRoyaleBots.cpp) ----
void botsSpawn(Editor& ed,Match& m); void botsTick(Editor& ed,Match& m,float dt);
// ---- R08 bot skills (EditorRoyaleBotSkills.cpp): primitives used by the brain ----
bool botMoveTo(Editor& ed,Match& m,int bot,Vec3 goal,float speed,float dt);   // nav/steering, obstacle avoidance, writes pos/yaw of the bot object; true when arrived
bool botSees(Editor& ed,Match& m,int bot,int target); int botNearestVisibleEnemy(Editor& ed,Match& m,int bot,float maxDist);
Vec3 botAim(Editor& ed,Match& m,int bot,int target,float dt);                 // aim direction with difficulty-dependent error/reaction/lead
Vec3 botCoverPoint(Editor& ed,Match& m,int bot,int threat);
// ---- R09 loot (EditorRoyaleLoot.cpp) ----
const ItemDef* itemDef(int id); int itemCount(); int itemByKey(const char* key);
void lootBuild(Editor& ed,Match& m); void lootTick(Editor& ed,Match& m,float dt);
int lootSpawn(Editor& ed,Match& m,Vec3 pos,int item,int amount);   // returns index in m.items or -1
void lootDropCorpse(Editor& ed,Match& m,int who); int lootNearest(const Match& m,Vec3 p,float maxDist);
// ---- R10 inventory + player actions (EditorRoyaleInventory.cpp) ----
bool invPickup(Editor& ed,Match& m,int who,int groundIndex); void invAutoPickup(Editor& ed,Match& m,int who); bool invSwitch(Editor& ed,Match& m,int who,int slot);
bool invUse(Editor& ed,Match& m,int who,int itemKind,int ref); bool invDrop(Editor& ed,Match& m,int who,int slot); void registerRoyaleInventoryActions(Editor& ed);
// ---- R11 map (EditorRoyaleMap.cpp): Editor::buildMaderoRoyale lives there; marker collection here ----
void mapCollect(Editor& ed,Match& m);   // fills m.map from scene objects named "Loot NN", "Loot Raro NN", "Aterrizaje NN", "Cobertura NN"
// ---- R12 squad (EditorRoyaleSquad.cpp): duo mode, revive, pings ----
void squadInit(Editor& ed,Match& m); void squadTick(Editor& ed,Match& m,float dt); bool reviveStart(Editor& ed,Match& m,int who,int downed); void registerRoyaleSquadActions(Editor& ed);
// ---- R13 meta (EditorRoyaleMeta.cpp): ranks, XP, coins, cosmetics, daily missions, save ----
void metaOnMatchEnd(Editor& ed,const Match& m); Json metaStatus(Editor& ed); void registerRoyaleMetaActions(Editor& ed);
// ---- R14 HUD data (EditorRoyaleHud.cpp) ----
Json hudStatus(Editor& ed,const Match& m); void hudMerge(Editor& ed,const Match& m,Json& layout); void registerRoyaleHudActions(Editor& ed);
// ---- R20 FX + audio (EditorRoyaleFx.cpp) ----
void fxShot(Editor& ed,Match& m,int shooter,Vec3 muzzle,Vec3 dir,Vec3 hitPos,bool hit); void fxImpact(Editor& ed,Vec3 pos,Vec3 normal,int surface); void fxExplosion(Editor& ed,Vec3 pos,float radius);
void fxSmoke(Editor& ed,Vec3 pos,float radius,float seconds); void sfx(Editor& ed,const char* name,Vec3 pos,float volume=1.f); void fxTick(Editor& ed,Match& m,float dt);
}
