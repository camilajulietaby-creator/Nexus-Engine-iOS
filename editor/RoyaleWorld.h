#pragma once
// G04 (World/Environment) helper API shared by EditorRoyaleMap/Loot/Drop/Zone.cpp and their tests. NOT part of the lead's contract (RoyaleTypes.h is untouched); see docs/game/CONTRACT_PROPOSALS.md.
#include "RoyaleTypes.h"
namespace nx::editor::royale {
// ---- map ----
bool mapPointInWater(float x,float z);                         // analytic Puerto Madero water: 4 diques (x 108..168), lagoon (455,320 r 32), river x>=523
bool mapInBounds(float x,float z,float margin);                // walkable rectangle x 0..549, z 0..450 shrunk by margin
bool mapPointWalkable(Editor& ed,float x,float z,float* groundY=nullptr);   // analytic checks, plus ground ray / obstacle overlap when Play physics runs (ed.simulation())
int mapZoneCandidates(Editor& ed,std::vector<Vec3>& out);      // scene markers "Zona centro NN" (zone-centre candidates)
// ---- loot ----
constexpr int kLootGroups=10, kLootZones=4, kRarities=4;
int lootGroupOf(int item);                                     // 0..4 weapon by class, 5 ammo, 6 heal, 7 armor, 8 helmet, 9 gadget (-1 invalid)
int lootZoneOf(Vec3 p);                                        // 0 west bank/galpones, 1 diques/east quay, 2 towers/plaza/costanera, 3 reserve
float lootWeight(int item,int markerClass /*0 Loot, 1 Loot Raro*/,int zone);
int lootRoll(Match& m,int markerClass,int zone);               // item id, consumes Match RNG
// ---- drop ----
Vec3 dropPlanePos(const PlanePath& p);                         // PlanePath::t = metres travelled along start->end, length = metres; position at `height`
Vec3 dropResolveLanding(Editor& ed,Vec3 p);                    // nearest valid standing point (never inside geometry / water / outside the map)
// ---- zone ----
int zoneDebugDamageCalls();                                    // number of damage() calls made by zoneTick since process start (test hook)
}
