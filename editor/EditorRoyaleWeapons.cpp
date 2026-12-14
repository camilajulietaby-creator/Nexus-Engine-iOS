// Madero Royale weapons and ballistics (R04). STUB: the R04 agent owns this file (weapon table WeaponDef).
#include "Editor.h"
#include "RoyaleTypes.h"
namespace nx::editor { namespace royale {
const WeaponDef* weaponDef(int){ return nullptr; } int weaponCount(){ return 0; } int weaponByKey(const char*){ return -1; }
bool weaponFire(Editor&,Match&,int){ return false; } bool weaponReload(Editor&,Match&,int){ return false; } void weaponTick(Editor&,Match&,float){}
} }
