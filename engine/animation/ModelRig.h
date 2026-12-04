#pragma once
// glTF / GLB -> animation data (Stage 7). Builds, from the Stage 4 ModelData:
//   - a Skeleton with one bone per node that is a skin joint, an animation target, or an ancestor of those (so the full parent chain up to the
//     scene root is kept and global transforms equal the glTF world transforms),
//   - a ClipLibrary (every glTF animation; translation / rotation / scale channels, Step / Linear / CubicSpline samplers),
//   - one SkinBinding per glTF skin (joint -> bone mapping + the file's inverse bind matrices).
// Morph-target weight channels are reported as warnings and skipped (no morph targets in Stage 7).
#include "Animator.h"
#include "../assets/Model.h"
namespace nx::anim {
struct ModelRig {
  std::shared_ptr<Skeleton> skeleton=std::make_shared<Skeleton>(); std::shared_ptr<ClipLibrary> clips=std::make_shared<ClipLibrary>();
  std::vector<SkinBinding> skins;
  std::vector<int> nodeToBone, boneToNode;            // glTF node index <-> bone index (-1 = not a bone)
  std::vector<std::string> warnings;
  bool empty()const{ return skeleton->boneCount()==0; }
};
// Adds the clips of the animation-library GLBs found in `dirs` to `rig` (clips the model already has win). Tracks bind by bone name; the root bone's translation is scaled by the
// ratio of the two skeletons' hip heights and other bones' translations are dropped, so libraries made on a different-sized Mixamo rig fit. Returns the number of clips added.
int addLibraryClips(ModelRig& rig,const std::vector<std::string>& dirs,std::vector<std::string>* warnings=nullptr);
// Names of the clips offered by the library GLBs in `dirs` (no clips are built).
struct LibraryClipInfo { std::string name, file; float duration=0; int tracks=0; };
std::vector<LibraryClipInfo> libraryClipInfo(const std::vector<std::string>& dirs);   // every clip of the library GLBs (first definition of a name wins)
std::vector<std::string> libraryClipNames(const std::vector<std::string>& dirs);
bool buildModelRig(const ModelData& m,ModelRig& out,std::string* err=nullptr);
// Converts one glTF animation to a clip (bone names taken from `rig.skeleton` through nodeToBone). Channels whose node is not a bone are skipped.
bool buildClip(const ModelData& m,const ModelAnimation& a,const ModelRig& rig,AnimationClip& out,std::string* err=nullptr);
}
