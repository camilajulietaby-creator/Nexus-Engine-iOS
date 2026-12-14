// Madero Royale loot: item table, spawn tables, ground items (R09). STUB: the R09 agent owns this file (ItemDef table).
#include "Editor.h"
#include "RoyaleTypes.h"
namespace nx::editor { namespace royale {
const ItemDef* itemDef(int){ return nullptr; } int itemCount(){ return 0; } int itemByKey(const char*){ return -1; }
void lootBuild(Editor&,Match&){} void lootTick(Editor&,Match&,float){} int lootSpawn(Editor&,Match&,Vec3,int,int){ return -1; } void lootDropCorpse(Editor&,Match&,int){} int lootNearest(const Match&,Vec3,float){ return -1; }
} }
