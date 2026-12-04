#pragma once
// FBX export (ASCII FBX 7.4): hierarchy, meshes (positions / normals / UV0), skin (clusters with bind matrices) and animation stacks (one per clip, translation + rotation
// curves per bone, Euler XYZ in degrees as FBX stores them). Clips come from the ModelRig, so the shared animation library clips are included. Textures are not embedded
// (the file carries geometry, skeleton, weights and animation). Units: 1 unit = 1 metre (UnitScaleFactor 100), Y up.
#include "ModelRig.h"
namespace nx::anim {
struct FbxExportOptions { bool animations=true; std::vector<std::string> clips; /* empty = every clip of the rig */ };
bool exportFBX(const ModelData& model,const ModelRig& rig,const std::string& path,const FbxExportOptions& opt={},std::string* err=nullptr);
}
