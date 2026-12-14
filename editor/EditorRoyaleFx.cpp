// Madero Royale FX + audio hooks: muzzle flash, tracers, impacts, explosions, smoke, sfx (R20). STUB: the R20 agent owns this file.
#include "Editor.h"
#include "RoyaleTypes.h"
namespace nx::editor { namespace royale {
void fxShot(Editor&,Match&,int,Vec3,Vec3,Vec3,bool){} void fxImpact(Editor&,Vec3,Vec3,int){} void fxExplosion(Editor&,Vec3,float){} void fxSmoke(Editor&,Vec3,float,float){}
void sfx(Editor&,const char*,Vec3,float){} void fxTick(Editor&,Match&,float){}
} }
