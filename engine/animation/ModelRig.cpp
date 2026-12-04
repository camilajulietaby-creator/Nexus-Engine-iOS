#include "ModelRig.h"
#include <set>
namespace nx::anim {
static bool fail(std::string* e,const std::string& m){ if(e) *e=m; return false; }
bool buildClip(const ModelData& m,const ModelAnimation& a,const ModelRig& rig,AnimationClip& out,std::string* err){
  out=AnimationClip{}; out.name=a.name;
  for(const AnimationChannel& ch:a.channels){
    if(ch.node<0||(size_t)ch.node>=rig.nodeToBone.size()||rig.nodeToBone[(size_t)ch.node]<0) continue;
    if(ch.path==AnimationPath::Weights) continue;
    if(ch.sampler<0||(size_t)ch.sampler>=a.samplers.size()) return fail(err,"animation '"+a.name+"': channel with invalid sampler");
    const AnimationSampler& s=a.samplers[(size_t)ch.sampler]; const std::string& bone=rig.skeleton->bone(rig.nodeToBone[(size_t)ch.node]).name;
    const bool cubic=s.interpolation==Interpolation::CubicSpline; const size_t n=s.times.size(), comp=s.components; if(n==0||comp==0) return fail(err,"animation '"+a.name+"': empty sampler");
    if(s.values.size()<n*comp*(cubic?3:1)) return fail(err,"animation '"+a.name+"': sampler output is too short");
    Interp ip=cubic?Interp::Cubic:(s.interpolation==Interpolation::Step?Interp::Step:Interp::Linear); BoneTrack& tr=out.addTrack(bone);
    auto at=[&](size_t k,int part)->const float*{ return &s.values[(cubic?(k*3+(size_t)part):k)*comp]; };    // part: 0 in-tangent, 1 value, 2 out-tangent
    if(ch.path==AnimationPath::Rotation){ QuatTrack& t=tr.rotation; t=QuatTrack{}; t.interp=ip; t.times=s.times;
      for(size_t k=0;k<n;k++){ const float* v=at(k,1); t.values.push_back(Quat{v[0],v[1],v[2],v[3]}.normalized());
        if(cubic){ const float *i=at(k,0),*o=at(k,2); t.inTan.push_back({i[0],i[1],i[2],i[3]}); t.outTan.push_back({o[0],o[1],o[2],o[3]}); } } }
    else { Vec3Track& t=ch.path==AnimationPath::Translation?tr.translation:tr.scale; t=Vec3Track{}; t.interp=ip; t.times=s.times;
      for(size_t k=0;k<n;k++){ const float* v=at(k,1); t.values.push_back({v[0],v[1],v[2]}); if(cubic){ const float *i=at(k,0),*o=at(k,2); t.inTan.push_back({i[0],i[1],i[2]}); t.outTan.push_back({o[0],o[1],o[2]}); } } } }
  out.duration=std::max(a.duration,out.computeDuration()); (void)m; return out.validate(err); }
bool buildModelRig(const ModelData& m,ModelRig& rig,std::string* err){
  rig=ModelRig{}; const size_t N=m.nodes.size(); rig.nodeToBone.assign(N,-1);
  std::vector<uint8_t> need(N,0), inScene(N,0);
  { std::vector<int> st(m.roots.rbegin(),m.roots.rend()); while(!st.empty()){ int n=st.back(); st.pop_back(); if(n<0||(size_t)n>=N||inScene[(size_t)n]) continue; inScene[(size_t)n]=1; for(int c:m.nodes[(size_t)n].children) st.push_back(c); } }
  auto mark=[&](int n){ for(int i=n;i>=0&&(size_t)i<N&&!need[(size_t)i];i=m.nodes[(size_t)i].parent) need[(size_t)i]=1; };
  for(const ModelSkin& s:m.skins) for(int j:s.joints){ if(j<0||(size_t)j>=N) return fail(err,"skin joint index out of range"); mark(j); }
  for(const ModelAnimation& a:m.animations) for(const AnimationChannel& c:a.channels) if(c.node>=0&&(size_t)c.node<N&&c.path!=AnimationPath::Weights) mark(c.node);
  for(size_t i=0;i<N;i++) if(need[i]&&!inScene[i]) need[i]=0;                              // nodes outside the default scene are not instantiated
  std::set<std::string> used; std::vector<int> st(m.roots.rbegin(),m.roots.rend());
  while(!st.empty()){ int n=st.back(); st.pop_back(); if(n<0||(size_t)n>=N||!need[(size_t)n]||rig.nodeToBone[(size_t)n]>=0) continue; const ModelNode& nd=m.nodes[(size_t)n];
    std::string name=nd.name.empty()?"node"+std::to_string(n):nd.name; if(used.count(name)){ std::string base=name; int k=1; do{ name=base+"#"+std::to_string(n)+(k>1?"_"+std::to_string(k):""); k++; }while(used.count(name)); rig.warnings.push_back("duplicate node name '"+base+"' renamed to '"+name+"'"); }
    used.insert(name); int parent=nd.parent>=0?rig.nodeToBone[(size_t)nd.parent]:kNoBone; if(nd.parent>=0&&parent<0) parent=kNoBone;
    BoneXform bx; bx.t=nd.translation; bx.r=nd.rotation; bx.s=nd.scale; if(!nd.matrixIsTRS) bx=BoneXform::fromMatrix(nd.local);
    std::string e; int b=rig.skeleton->addBone(name,parent,bx,nullptr,n,&e); if(b<0) return fail(err,e);
    rig.nodeToBone[(size_t)n]=b; rig.boneToNode.push_back(n); for(auto it=nd.children.rbegin();it!=nd.children.rend();++it) st.push_back(*it); }
  { std::string e; if(!rig.skeleton->validate(&e)) return fail(err,"rig skeleton invalid: "+e); }
  for(const ModelSkin& s:m.skins){ SkinBinding sb; sb.name=s.name; for(size_t j=0;j<s.joints.size();j++){ int b=rig.nodeToBone[(size_t)s.joints[j]]; if(b<0) return fail(err,"skin joint is not part of the default scene");
      sb.jointBone.push_back(b); sb.inverseBind.push_back(j<s.inverseBindMatrices.size()?s.inverseBindMatrices[j]:Mat4{}); } rig.skins.push_back(std::move(sb)); }
  std::set<std::string> clipNames;
  for(size_t i=0;i<m.animations.size();i++){ AnimationClip c; std::string e; if(!buildClip(m,m.animations[i],rig,c,&e)) return fail(err,e);
    if(m.animations[i].channels.size()&&c.tracks.empty()) rig.warnings.push_back("animation '"+c.name+"': no channel targets a node of the default scene");
    if(c.name.empty()) c.name="animation"+std::to_string(i); if(clipNames.count(c.name)){ std::string b=c.name; c.name=b+"#"+std::to_string(i); rig.warnings.push_back("duplicate animation name '"+b+"' renamed to '"+c.name+"'"); }
    clipNames.insert(c.name); rig.clips->add(c); }
  for(const ModelAnimation& a:m.animations){ bool wt=false; for(const AnimationChannel& c:a.channels) wt=wt||c.path==AnimationPath::Weights; if(wt){ rig.warnings.push_back("morph-target weight channels are not supported and were skipped"); break; } }
  return true; }
}

#include <filesystem>
#include <algorithm>
namespace nx::anim {
static float hipHeight(const Skeleton& sk,int& root){ root=-1; for(int i=0;i<sk.boneCount();i++) if(sk.bone(i).parent==kNoBone){ root=i; break; } if(root<0) return 0.f;
  std::vector<Mat4> g; sk.bindGlobals(g); int h=root; for(int i=0;i<sk.boneCount();i++){ std::string n=sk.bone(i).name; for(char& c:n) c=(char)std::tolower((unsigned char)c); if(n.find("hips")!=std::string::npos){ h=i; break; } }
  root=h; return std::fabs(g[(size_t)h].m[13]); }
std::vector<LibraryClipInfo> libraryClipInfo(const std::vector<std::string>& dirs){
  namespace fs=std::filesystem; std::vector<LibraryClipInfo> out;
  for(const std::string& d:dirs){ std::error_code ec; if(!fs::is_directory(d,ec)) continue; std::vector<std::string> files;
    for(auto& e:fs::directory_iterator(d,ec)) if(e.is_regular_file()&&e.path().extension()==".glb") files.push_back(e.path().string()); std::sort(files.begin(),files.end());
    for(const std::string& f:files){ ModelData md; ModelImportOptions opt; opt.decodeImages=false; std::string ie; if(!importModel(f,md,&ie,opt)) continue;
      for(auto& a:md.animations){ bool dup=false; for(auto& o:out) if(o.name==a.name) dup=true; if(dup) continue; LibraryClipInfo i; i.name=a.name; i.file=fs::path(f).filename().string(); i.duration=a.duration; i.tracks=(int)a.channels.size(); out.push_back(i); } } }
  return out; }
std::vector<std::string> libraryClipNames(const std::vector<std::string>& dirs){
  namespace fs=std::filesystem; std::vector<std::string> out;
  for(const std::string& d:dirs){ std::error_code ec; if(!fs::is_directory(d,ec)) continue; std::vector<std::string> files;
    for(auto& e:fs::directory_iterator(d,ec)) if(e.is_regular_file()&&e.path().extension()==".glb") files.push_back(e.path().string()); std::sort(files.begin(),files.end());
    for(const std::string& f:files){ ModelData md; ModelImportOptions opt; opt.decodeImages=false; std::string ie; if(!importModel(f,md,&ie,opt)) continue;
      for(auto& a:md.animations) if(std::find(out.begin(),out.end(),a.name)==out.end()) out.push_back(a.name); } }
  return out; }
int addLibraryClips(ModelRig& rig,const std::vector<std::string>& dirs,std::vector<std::string>* warnings){
  namespace fs=std::filesystem; int added=0; if(rig.empty()) return 0;
  int rootC=-1; const float hc=hipHeight(*rig.skeleton,rootC); auto own=std::make_shared<ClipLibrary>(*rig.clips); rig.clips=own;
  for(const std::string& d:dirs){ std::error_code ec; if(!fs::is_directory(d,ec)) continue; std::vector<std::string> files;
    for(auto& e:fs::directory_iterator(d,ec)){ if(e.is_regular_file()&&e.path().extension()==".glb") files.push_back(e.path().string()); } std::sort(files.begin(),files.end());
    for(const std::string& f:files){ ModelData md; ModelImportOptions opt; opt.decodeImages=false; std::string ie;
      if(!importModel(f,md,&ie,opt)){ if(warnings) warnings->push_back("animation library "+f+": "+ie); continue; }
      ModelRig lr; std::string re; if(!buildModelRig(md,lr,&re)||lr.empty()){ if(warnings) warnings->push_back("animation library "+f+": no skeleton"); continue; }
      int rootL=-1; const float hl=hipHeight(*lr.skeleton,rootL); const float ratio=(hl>1e-5f&&hc>1e-5f)?hc/hl:1.f;
      const std::string rootName=rootL>=0?lr.skeleton->bone(rootL).name:std::string();
      for(const ModelAnimation& a:md.animations){ if(rig.clips->find(a.name)) continue; AnimationClip c; std::string ce; if(!buildClip(md,a,lr,c,&ce)) continue;
        for(BoneTrack& t:c.tracks){   // delta retarget: rotation = charRest * inverse(libRest) * clipRotation, so a character whose bind pose differs (A-pose vs T-pose) still plays the clip correctly
          const int bl=lr.skeleton->find(t.bone), bc=rig.skeleton->find(t.bone);
          if(bl>=0&&bc>=0&&!t.rotation.empty()){ const Quat rl=lr.skeleton->bone(bl).bind.r.normalized(), rc=rig.skeleton->bone(bc).bind.r.normalized(); const Quat d=rc*rl.conjugate();
            for(Quat& q:t.rotation.values) q=(d*q).normalized(); for(Quat& q:t.rotation.inTan) q=d*q; for(Quat& q:t.rotation.outTan) q=d*q; }
          if(t.bone==rootName){ for(Vec3& v:t.translation.values) v=v*ratio; for(Vec3& v:t.translation.inTan) v=v*ratio; for(Vec3& v:t.translation.outTan) v=v*ratio; } else { t.translation=Vec3Track(); } }
        c.updateDuration(); rig.clips->add(c); added++; } } }
  return added; }
}
