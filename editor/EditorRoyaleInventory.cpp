// Madero Royale inventory + player actions (royale.fire, royale.reload, royale.pickup, royale.use ...) (R10). STUB: the R10 agent owns this file.
#include "Editor.h"
#include "RoyaleTypes.h"
namespace nx::editor { namespace royale {
bool invPickup(Editor&,Match&,int,int){ return false; } void invAutoPickup(Editor&,Match&,int){} bool invSwitch(Editor&,Match&,int,int){ return false; } bool invUse(Editor&,Match&,int,int,int){ return false; } bool invDrop(Editor&,Match&,int,int){ return false; }
void registerRoyaleInventoryActions(Editor&){}
} }
