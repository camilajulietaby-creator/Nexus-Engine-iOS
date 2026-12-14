// Madero Royale bot skills: movement, perception, aim, cover (R08). STUB: the R08 agent owns this file.
#include "Editor.h"
#include "RoyaleTypes.h"
namespace nx::editor { namespace royale {
bool botMoveTo(Editor&,Match&,int,Vec3,float,float){ return true; } bool botSees(Editor&,Match&,int,int){ return false; } int botNearestVisibleEnemy(Editor&,Match&,int,float){ return -1; }
Vec3 botAim(Editor&,Match&,int,int,float){ return Vec3{0,0,1}; } Vec3 botCoverPoint(Editor&,Match&,int,int){ return Vec3{}; }
} }
