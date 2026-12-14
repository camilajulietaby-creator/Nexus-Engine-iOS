// Madero Royale safe zone (R03). STUB: the R03 agent owns this file.
#include "Editor.h"
#include "RoyaleTypes.h"
namespace nx::editor { namespace royale {
static const ZonePhase kStubPhase{60.f,30.f,50.f,1.f};
void zoneInit(Editor&,Match&){} void zoneTick(Editor&,Match&,float){} float zoneDistOutside(const Match&,Vec3){ return -1.f; } const ZonePhase& zonePhaseDef(int){ return kStubPhase; } int zonePhaseCount(){ return 1; }
} }
