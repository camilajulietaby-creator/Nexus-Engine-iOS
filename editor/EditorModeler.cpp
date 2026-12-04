// Nexus Modeler (beta): editor side of engine/modeling/EditMesh. A modeled object is a normal Model object whose file is rewritten
// (Assets/Models/Modeler/<name>_<rev>.obj) after every operation; the EditMesh (n-gons, UVs) lives in memory with its own undo stack.
#include "Editor.h"
#include "../engine/core/Json.h"
#include "../engine/core/Log.h"
#include "../engine/assets/ObjLoader.h"
#include <cmath>
#include <filesystem>
#include <fstream>
namespace nx::editor {
namespace fs=std::filesystem; using modeling::EditMesh;
static Json ok(){ Json j=Json::object(); j.set("ok",true); return j; }
static Json fail(const std::string& m){ Json j=Json::object(); j.set("ok",false); j.set("error",m); return j; }

bool Editor::modelerCommit(ObjectId id,ModelerState& st,std::string* err){
  if(project_.root().empty()){ if(err)*err="open a project first"; return false; }
  // one OBJ group + material per face material (see kMat below); the .mtl sits next to the .obj
  struct MatDef{ const char* name; float kd[3], ke[3], pr, pm; };
  static const MatDef kMat[]={{"wall",{.62f,.61f,.58f},{0,0,0},.9f,0.f},{"glass",{.03f,.045f,.07f},{0,0,0},.08f,.6f},{"glass_lit",{.03f,.03f,.03f},{1.f,.78f,.46f},.1f,.2f},{"trim_roof",{.45f,.45f,.46f},{0,0,0},.85f,0.f},
                              {"asphalt",{.07f,.07f,.08f},{0,0,0},.92f,0.f},{"pavement",{.42f,.42f,.44f},{0,0,0},.9f,0.f},{"wood",{.35f,.2f,.1f},{0,0,0},.7f,0.f},{"metal",{.5f,.52f,.55f},{0,0,0},.4f,.9f}};
  const int nMat=(int)(sizeof(kMat)/sizeof(kMat[0])); const std::string base=st.name+"_"+std::to_string(st.rev+1);
  std::string txt="# Nexus Modeler\nmtllib "+base+".mtl\n", mtl="# Nexus Modeler materials\n"; char b[200]; uint32_t off=0;
  for(int mi:st.mesh.materialsUsed()){ const MatDef& D=kMat[std::max(0,std::min(nMat-1,mi))]; MeshData m=st.mesh.toMeshData(false,mi); if(m.indices.empty()) continue;
    txt+="o "+st.name+"_"+D.name+"\nusemtl "+D.name+"\n";
    for(const Vertex& v:m.vertices){ std::snprintf(b,sizeof b,"v %.6f %.6f %.6f\n",v.px,v.py,v.pz); txt+=b; }
    for(const Vertex& v:m.vertices){ std::snprintf(b,sizeof b,"vt %.6f %.6f\n",v.u,v.v); txt+=b; }
    for(const Vertex& v:m.vertices){ std::snprintf(b,sizeof b,"vn %.6f %.6f %.6f\n",v.nx,v.ny,v.nz); txt+=b; }
    for(size_t i=0;i+2<m.indices.size();i+=3){ const unsigned a0=m.indices[i]+1+off,a1=m.indices[i+1]+1+off,a2=m.indices[i+2]+1+off; std::snprintf(b,sizeof b,"f %u/%u/%u %u/%u/%u %u/%u/%u\n",a0,a0,a0,a1,a1,a1,a2,a2,a2); txt+=b; } off+=(uint32_t)m.vertices.size(); }
  for(int i=0;i<nMat;i++){ const MatDef& D=kMat[i]; std::snprintf(b,sizeof b,"newmtl %s\nKd %.3f %.3f %.3f\nKe %.3f %.3f %.3f\nPr %.3f\nPm %.3f\n",D.name,D.kd[0],D.kd[1],D.kd[2],D.ke[0],D.ke[1],D.ke[2],D.pr,D.pm); mtl+=b; }
  std::error_code ec; fs::create_directories(project_.abs("Assets/Models/Modeler"),ec);
  const std::string old=w_.find(id)&&w_.find(id)->model?w_.find(id)->model->path:std::string();
  const std::string rel="Assets/Models/Modeler/"+base+".obj"; ++st.rev;
  { std::ofstream o(project_.abs(rel),std::ios::binary); if(!o){ if(err)*err="could not write "+rel; return false; } o<<txt; }
  { std::ofstream o(project_.abs("Assets/Models/Modeler/"+base+".mtl"),std::ios::binary); o<<mtl; }
  w_.setProperty(id,"Model","path",Json(rel));
  if(!old.empty()&&old!=rel&&old.find("Assets/Models/Modeler/")==0){ fs::remove(project_.abs(old),ec); fs::remove(project_.abs(old.substr(0,old.size()-4)+".mtl"),ec); }
  w_.touch(); return true; }

Editor::ModelerState* Editor::modelerFor(ObjectId id,std::string* err){
  auto it=modeler_.find(id); if(it!=modeler_.end()) return &it->second;
  const Object* o=w_.find(id); if(!o||!o->model){ if(err)*err="select a model object first"; return nullptr; }
  const std::string& p=o->model->path; if(p.size()<4||p.substr(p.size()-4)!=".obj"){ if(err)*err="only objects made in the Modeler (or .obj models) can be edited"; return nullptr; }
  MeshData md; std::string le; if(!loadObjFromFile(w_.resolve(p),md,&le)){ if(err)*err=le; return nullptr; }
  ModelerState st; st.mesh=EditMesh::fromMeshData(md); st.name=fs::path(p).stem().string(); auto u=st.name.rfind('_'); if(u!=std::string::npos) st.name=st.name.substr(0,u);
  return &(modeler_[id]=std::move(st)); }

ObjectId Editor::modelerNew(const std::string& kind,std::string* err,const Json& a){
  if(project_.root().empty()){ if(err)*err="open a project first"; return 0; }
  ModelerState st; if(kind=="building"){ st.mesh=EditMesh::building(a["width"].asFloat(14.f),a["depth"].asFloat(12.f),std::max(1,std::min(60,a["floors"].asInt(6))),a["floorHeight"].asFloat(3.5f),a["bay"].asFloat(3.4f)); }
  else if(kind=="platform"){ const float sz=a["size"].asFloat(45.f); st.mesh=EditMesh::slab(sz,sz,.3f); int top=-1; for(int f=0;f<(int)st.mesh.faces.size();f++) if(st.mesh.faceNormal(f).y>.9f) top=f;
    st.mesh.setMaterial({top},5); auto in=st.mesh.insetFaces({top},a["sidewalk"].asFloat(5.f)); if(!in.empty()){ st.mesh.setMaterial({in[0]},4); st.mesh.extrudeFaces({in[0]},-.15f); } }          // pavement ring around a lower asphalt street
  else if(kind=="plane") st.mesh=EditMesh::plane(2,2,2,2); else if(kind=="cylinder") st.mesh=EditMesh::cylinder(.5f,1.f,16); else st.mesh=EditMesh::box(1,1,1);
  
  st.name="Model"+std::to_string(nextModelNumber_++);
  beginGroup("New model "+kind);
  ObjectId n=0; { // create the object first with a placeholder path, then write the real file
    n=w_.create(st.name,0); if(!n){ endGroup(); if(err)*err="could not create object"; return 0; }
    w_.addComponent(n,"Model"); Transform tr; tr.position={camera.target.x,(kind=="building"||kind=="platform")?0.f:.5f,camera.target.z}; w_.setLocal(n,tr); }
  std::string e; if(!modelerCommit(n,st,&e)){ w_.destroy(n); endGroup(); if(err)*err=e; return 0; }
  modeler_[n]=std::move(st); select(n); endGroup(); return n; }

int Editor::modelerPickFace(float px,float py){
  ObjectId id=primary(); auto it=modeler_.find(id); if(it==modeler_.end()) return -1;
  Ray r=pickRay(px,py); w_.refreshTransforms(); Mat4 inv=w_.worldMatrix(id).inverse();
  Vec3 o=inv.transformPoint(r.origin), d=normalize(inv.transformPoint(r.origin+r.dir)-o); const EditMesh& m=it->second.mesh; int best=-1; float bt=1e30f;
  for(int f=0;f<(int)m.faces.size();f++){ const auto& F=m.faces[f].v; for(size_t i=1;i+1<F.size();i++){
      Vec3 a=m.verts[F[0]],b=m.verts[F[i]],c=m.verts[F[i+1]]; Vec3 e1=b-a,e2=c-a,pv=cross(d,e2); float det=dot(e1,pv); if(std::fabs(det)<1e-9f) continue;
      float iv=1.f/det; Vec3 tv=o-a; float u=dot(tv,pv)*iv; if(u<0||u>1) continue; Vec3 qv=cross(tv,e1); float v=dot(d,qv)*iv; if(v<0||u+v>1) continue; float t=dot(e2,qv)*iv; if(t>1e-4f&&t<bt){ bt=t; best=f; } } }
  return best; }

bool Editor::modelerGizmoFrame(Vec3& c){
  if(!modelerFaceMode||playing_) return false; ObjectId id=primary(); auto it=modeler_.find(id); if(it==modeler_.end()||it->second.faces.empty()||isLocked(id)) return false;
  auto vs=it->second.mesh.vertsOfFaces(it->second.faces); if(vs.empty()) return false; Vec3 s{}; for(int v:vs) s=s+it->second.mesh.verts[v];
  w_.refreshTransforms(); c=w_.worldMatrix(id).transformPoint(s*(1.f/vs.size())); return true; }
Json Editor::modelerJson(){
  Json j=Json::object(); ObjectId id=primary(); auto it=modeler_.find(id); const bool has=it!=modeler_.end(); j.set("active",has); j.set("faceMode",modelerFaceMode);
  if(has){ const auto st=it->second.mesh.stats(); j.set("name",it->second.name); j.set("verts",(uint64_t)st.verts); j.set("faces",(uint64_t)st.faces); j.set("edges",(uint64_t)st.edges);
    j.set("selectedFaces",(uint64_t)it->second.faces.size()); j.set("closed",st.closed); j.set("openEdges",(uint64_t)st.boundaryEdges); j.set("volume",it->second.mesh.volume()); }
  return j; }
Json Editor::modelerOp(const std::string& op,const Json& a){
  ObjectId id=primary(); std::string e; ModelerState* st=modelerFor(id,&e); if(!st) return fail(e);
  const int nf=(int)st->mesh.faces.size();
  auto snapshot=[&]{ st->undo.push_back(st->mesh); if(st->undo.size()>50) st->undo.erase(st->undo.begin()); st->redo.clear(); };
  auto done=[&]()->Json{ std::string ce; if(!modelerCommit(id,*st,&ce)) return fail(ce); Json j=ok(); j.set("faces",(uint64_t)st->mesh.faces.size()); j.set("selected",(uint64_t)st->faces.size()); return j; };
  auto selCenter=[&]{ Vec3 c{}; auto vs=st->mesh.vertsOfFaces(st->faces); for(int v:vs) c=c+st->mesh.verts[v]; return vs.empty()?c:c*(1.f/vs.size()); };
  if(op=="select"){
    const std::string mode=a["mode"].asString("face"); const bool add=a["add"].asBool(false);
    if(mode=="all"){ st->faces.clear(); for(int i=0;i<nf;i++) st->faces.insert(i); }
    else if(mode=="none") st->faces.clear();
    else if(mode=="invert"){ std::set<int> n; for(int i=0;i<nf;i++) if(!st->faces.count(i)) n.insert(i); st->faces=n; }
    else if(mode=="next"||mode=="prev"){ int cur=st->faces.empty()?-1:*st->faces.rbegin(); cur=(cur+(mode=="next"?1:-1)+nf)%std::max(1,nf); st->faces={cur}; }
    else { int f=mode=="pick"?modelerPickFace(a["x"].asFloat(),a["y"].asFloat()):a["index"].asInt(-1); if(f<0||f>=nf){ if(!add) st->faces.clear(); }
      else if(add){ if(!st->faces.erase(f)) st->faces.insert(f); } else st->faces={f}; }
    w_.touch(); Json j=ok(); j.set("selected",(uint64_t)st->faces.size()); return j; }
  if(op=="undo"||op=="redo"){ auto& from=op=="undo"?st->undo:st->redo; auto& to=op=="undo"?st->redo:st->undo; if(from.empty()) return fail("nothing to "+op);
    to.push_back(st->mesh); st->mesh=from.back(); from.pop_back(); st->faces.clear(); return done(); }
  const bool needSel=op=="material"||op=="subdivide"||op=="extrude"||op=="inset"||op=="delete"||op=="move"||op=="scale"||op=="flip";
  if(needSel&&st->faces.empty()) return fail("select a face first");
  if(op=="material"){ snapshot(); st->mesh.setMaterial(st->faces,std::max(0,std::min(7,a["index"].asInt(0)))); return done(); }
  if(op=="subdivide"){ snapshot(); auto r=st->mesh.subdivideFaces(st->faces); st->faces=std::set<int>(r.begin(),r.end()); return done(); }
  if(op=="array"){ snapshot(); st->mesh.array(a["count"].asInt(2),{a["x"].asFloat(0),a["y"].asFloat(0),a["z"].asFloat(0)}); st->faces.clear(); return done(); }
  if(op=="extrude"){ snapshot(); auto r=st->mesh.extrudeFaces(st->faces,a["distance"].asFloat(.5f)); st->faces=std::set<int>(r.begin(),r.end()); return done(); }
  if(op=="inset"){ snapshot(); auto r=st->mesh.insetFaces(st->faces,a["amount"].asFloat(.1f)); st->faces=std::set<int>(r.begin(),r.end()); return done(); }
  if(op=="delete"){ snapshot(); st->mesh.deleteFaces(st->faces); st->faces.clear(); return done(); }
  if(op=="move"){ snapshot(); st->mesh.translate(st->mesh.vertsOfFaces(st->faces),{a["x"].asFloat(0),a["y"].asFloat(0),a["z"].asFloat(0)}); return done(); }
  if(op=="scale"){ snapshot(); float f=a["factor"].asFloat(1.f); st->mesh.scale(st->mesh.vertsOfFaces(st->faces),selCenter(),{a["x"].asFloat(f),a["y"].asFloat(f),a["z"].asFloat(f)}); return done(); }
  if(op=="flip"){ snapshot(); st->mesh.flipFaces(st->faces); return done(); }
  if(op=="mirror"){ snapshot(); st->mesh.mirror(a["axis"].asInt(0),a["merge"].asBool(true)); st->faces.clear(); return done(); }
  if(op=="merge"){ snapshot(); st->mesh.mergeByDistance(a["eps"].asFloat(1e-3f)); st->faces.clear(); return done(); }
  return fail("unknown modeler op: "+op); }

}
