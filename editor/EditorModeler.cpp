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
  MeshData m=st.mesh.toMeshData(false);
  std::string txt="# Nexus Modeler\no "+st.name+"\n"; char b[160];
  for(const Vertex& v:m.vertices){ std::snprintf(b,sizeof b,"v %.6f %.6f %.6f\n",v.px,v.py,v.pz); txt+=b; }
  for(const Vertex& v:m.vertices){ std::snprintf(b,sizeof b,"vt %.6f %.6f\n",v.u,v.v); txt+=b; }
  for(const Vertex& v:m.vertices){ std::snprintf(b,sizeof b,"vn %.6f %.6f %.6f\n",v.nx,v.ny,v.nz); txt+=b; }
  for(size_t i=0;i+2<m.indices.size();i+=3){ std::snprintf(b,sizeof b,"f %u/%u/%u %u/%u/%u %u/%u/%u\n",m.indices[i]+1,m.indices[i]+1,m.indices[i]+1,m.indices[i+1]+1,m.indices[i+1]+1,m.indices[i+1]+1,m.indices[i+2]+1,m.indices[i+2]+1,m.indices[i+2]+1); txt+=b; }
  std::error_code ec; fs::create_directories(project_.abs("Assets/Models/Modeler"),ec);
  const std::string old=w_.find(id)&&w_.find(id)->model?w_.find(id)->model->path:std::string();
  const std::string rel="Assets/Models/Modeler/"+st.name+"_"+std::to_string(++st.rev)+".obj";
  { std::ofstream o(project_.abs(rel),std::ios::binary); if(!o){ if(err)*err="could not write "+rel; return false; } o<<txt; }
  w_.setProperty(id,"Model","path",Json(rel));
  if(!old.empty()&&old!=rel&&old.find("Assets/Models/Modeler/")==0) fs::remove(project_.abs(old),ec);
  w_.touch(); return true; }

Editor::ModelerState* Editor::modelerFor(ObjectId id,std::string* err){
  auto it=modeler_.find(id); if(it!=modeler_.end()) return &it->second;
  const Object* o=w_.find(id); if(!o||!o->model){ if(err)*err="select a model object first"; return nullptr; }
  const std::string& p=o->model->path; if(p.size()<4||p.substr(p.size()-4)!=".obj"){ if(err)*err="only objects made in the Modeler (or .obj models) can be edited"; return nullptr; }
  MeshData md; std::string le; if(!loadObjFromFile(w_.resolve(p),md,&le)){ if(err)*err=le; return nullptr; }
  ModelerState st; st.mesh=EditMesh::fromMeshData(md); st.name=fs::path(p).stem().string(); auto u=st.name.rfind('_'); if(u!=std::string::npos) st.name=st.name.substr(0,u);
  return &(modeler_[id]=std::move(st)); }

ObjectId Editor::modelerNew(const std::string& kind,std::string* err){
  if(project_.root().empty()){ if(err)*err="open a project first"; return 0; }
  ModelerState st; if(kind=="plane") st.mesh=EditMesh::plane(2,2,2,2); else if(kind=="cylinder") st.mesh=EditMesh::cylinder(.5f,1.f,16); else st.mesh=EditMesh::box(1,1,1);
  for(Vec3& v:st.mesh.verts) v.y+=0.f;
  st.name="Model"+std::to_string(nextModelNumber_++);
  beginGroup("New model "+kind);
  ObjectId n=0; { // create the object first with a placeholder path, then write the real file
    n=w_.create(st.name,0); if(!n){ endGroup(); if(err)*err="could not create object"; return 0; }
    w_.addComponent(n,"Model"); Transform tr; tr.position={camera.target.x,.5f,camera.target.z}; w_.setLocal(n,tr); }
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
  const bool needSel=op=="subdivide"||op=="extrude"||op=="inset"||op=="delete"||op=="move"||op=="scale"||op=="flip";
  if(needSel&&st->faces.empty()) return fail("select a face first");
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
