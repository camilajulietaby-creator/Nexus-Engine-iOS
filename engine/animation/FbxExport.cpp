#include "FbxExport.h"
#include <array>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <sstream>
namespace nx::anim {
namespace {
struct W {
  std::ostringstream o; int depth=0;
  void line(const std::string& s){ for(int i=0;i<depth;i++) o<<'\t'; o<<s<<'\n'; }
  void open(const std::string& s){ line(s+" {"); depth++; } void close(){ depth--; line("}"); }
};
std::string num(double v){ char b[40]; std::snprintf(b,sizeof b,"%.9g",std::isfinite(v)?v:0.0); return b; }
std::string esc(std::string s){ for(char& c:s) if(c=='"'||c=='\\'||c=='\n') c='_'; return s; }
std::string nm(const std::string& n,const char* cls){ return "\""+std::string(cls)+"::"+esc(n)+"\""; }   // ASCII FBX spells object names "Class::Name" (binary FBX uses Name\\x00\\x01Class)
template<class T> void arr(W& w,const char* key,const std::vector<T>& v,bool isInt){
  std::string s; s.reserve(v.size()*8); for(size_t i=0;i<v.size();i++){ if(i) s+=','; if(isInt) s+=std::to_string((long long)v[i]); else s+=num((double)v[i]); }
  w.line(std::string(key)+": *"+std::to_string(v.size())+" {"); w.line("\ta: "+s); w.line("}"); }
void euler(const Quat& qin,double& ax,double& ay,double& az){        // XYZ order: R = Rz*Ry*Rx
  Quat q=qin.normalized(); const double x=q.x,y=q.y,z=q.z,w=q.w;
  const double r20=2*(x*z-y*w), r21=2*(y*z+x*w), r22=1-2*(x*x+y*y), r10=2*(x*y+z*w), r00=1-2*(y*y+z*z);
  const double b=-std::asin(std::fmax(-1.0,std::fmin(1.0,r20))); ay=b; ax=std::atan2(r21,r22); az=std::atan2(r10,r00); ax*=180/M_PI; ay*=180/M_PI; az*=180/M_PI; }
double unwrap(double v,double prev){ while(v-prev>180) v-=360; while(v-prev<-180) v+=360; return v; }
const double kTime=46186158000.0;
}
bool exportFBX(const ModelData& m,const ModelRig& rig,const std::string& path,const FbxExportOptions& opt,std::string* err){
  auto bad=[&](const std::string& s){ if(err)*err=s; return false; };
  if(m.nodes.empty()) return bad("the model has no nodes");
  int64_t nextId=1000000; auto id=[&]{ return nextId++; };
  std::vector<int64_t> nodeId(m.nodes.size(),0); for(auto& i:nodeId) i=id();
  std::vector<bool> isJoint(m.nodes.size(),false); for(const ModelSkin& s:m.skins) for(int j:s.joints) if(j>=0&&j<(int)m.nodes.size()) isJoint[(size_t)j]=true;
  std::vector<bool> inScene(m.nodes.size(),false); std::vector<int> stack(m.roots.begin(),m.roots.end()); while(!stack.empty()){ int n=stack.back(); stack.pop_back(); if(n<0||n>=(int)m.nodes.size()||inScene[(size_t)n]) continue; inScene[(size_t)n]=true; for(int c:m.nodes[(size_t)n].children) stack.push_back(c); }
  std::ostringstream conn; auto C=[&](const char* t,int64_t a,int64_t b,const char* prop=nullptr){ conn<<"\tC: \""<<t<<"\","<<a<<","<<b; if(prop) conn<<",\""<<prop<<"\""; conn<<"\n"; };
  W obj; obj.depth=1; size_t nModel=0,nGeom=0,nDef=0,nAttr=0,nStack=0,nLayer=0,nCN=0,nCurve=0;
  auto props=[&](W& w,const ModelNode& n){ w.open("Properties70");
    Vec3 t=n.translation; Quat r=n.rotation; Vec3 s=n.scale; double ex,ey,ez; euler(r,ex,ey,ez);
    w.line("P: \"Lcl Translation\", \"Lcl Translation\", \"\", \"A\","+num(t.x)+","+num(t.y)+","+num(t.z)); w.line("P: \"Lcl Rotation\", \"Lcl Rotation\", \"\", \"A\","+num(ex)+","+num(ey)+","+num(ez));
    w.line("P: \"Lcl Scaling\", \"Lcl Scaling\", \"\", \"A\","+num(s.x)+","+num(s.y)+","+num(s.z)); w.close(); };
  // ---- bone / null models (every node of the scene except mesh-only nodes, which get a Mesh model below)
  std::vector<int64_t> boneNodeAttr;
  for(size_t i=0;i<m.nodes.size();i++){ if(!inScene[i]) continue; const ModelNode& n=m.nodes[i];
    const bool limb=isJoint[i], meshNode=n.mesh>=0; const char* cls=limb?"LimbNode":(meshNode?"Null":"Null");
    obj.open("Model: "+std::to_string(nodeId[i])+", "+nm(n.name.empty()?"Node"+std::to_string(i):n.name,"Model")+", \""+cls+"\""); obj.line("Version: 232"); props(obj,n); obj.line("Shading: Y"); obj.line("Culling: \"CullingOff\""); obj.close(); nModel++;
    if(limb){ int64_t a=id(); obj.open("NodeAttribute: "+std::to_string(a)+", "+nm(n.name,"NodeAttribute")+", \"LimbNode\""); obj.line("TypeFlags: \"Skeleton\""); obj.close(); nAttr++; C("OO",a,nodeId[i]); }
    C("OO",nodeId[i],n.parent>=0&&inScene[(size_t)n.parent]?nodeId[(size_t)n.parent]:0); }
  // ---- meshes (one Mesh model + Geometry per primitive, under the node that owns the mesh; skinned meshes sit at the origin like in glTF)
  for(size_t i=0;i<m.nodes.size();i++){ if(!inScene[i]) continue; const ModelNode& n=m.nodes[i]; if(n.mesh<0||n.mesh>=(int)m.meshes.size()) continue;
    const ModelSkin* skin=(n.skin>=0&&n.skin<(int)m.skins.size())?&m.skins[(size_t)n.skin]:nullptr; int pi=0;
    for(const ModelPrimitive& pr:m.meshes[(size_t)n.mesh].primitives){ const MeshData& md=pr.mesh; if(md.vertices.empty()||md.indices.size()<3){ pi++; continue; }
      const std::string name=(n.name.empty()?"Mesh":n.name)+(m.meshes[(size_t)n.mesh].primitives.size()>1?"_"+std::to_string(pi):""); const int64_t mid=id(), gid=id();
      obj.open("Model: "+std::to_string(mid)+", "+nm(name,"Model")+", \"Mesh\""); obj.line("Version: 232"); obj.open("Properties70"); obj.close(); obj.line("Shading: Y"); obj.line("Culling: \"CullingOff\""); obj.close(); nModel++;
      C("OO",mid,skin?0:nodeId[i]);
      obj.open("Geometry: "+std::to_string(gid)+", "+nm(name,"Geometry")+", \"Mesh\"");
      std::vector<double> vs; vs.reserve(md.vertices.size()*3); for(const Vertex& v:md.vertices){ vs.push_back(v.px); vs.push_back(v.py); vs.push_back(v.pz); } arr(obj,"Vertices",vs,false);
      std::vector<long long> pv; pv.reserve(md.indices.size()); for(size_t k=0;k+2<md.indices.size();k+=3){ pv.push_back(md.indices[k]); pv.push_back(md.indices[k+1]); pv.push_back(-(long long)md.indices[k+2]-1); } arr(obj,"PolygonVertexIndex",pv,true);
      obj.line("GeometryVersion: 124");
      obj.open("LayerElementNormal: 0"); obj.line("Version: 101"); obj.line("Name: \"\""); obj.line("MappingInformationType: \"ByVertice\""); obj.line("ReferenceInformationType: \"Direct\"");
      std::vector<double> ns; ns.reserve(md.vertices.size()*3); for(const Vertex& v:md.vertices){ ns.push_back(v.nx); ns.push_back(v.ny); ns.push_back(v.nz); } arr(obj,"Normals",ns,false); obj.close();
      if(md.uvSetCount>0){ obj.open("LayerElementUV: 0"); obj.line("Version: 101"); obj.line("Name: \"UVMap\""); obj.line("MappingInformationType: \"ByVertice\""); obj.line("ReferenceInformationType: \"Direct\"");
        std::vector<double> us; us.reserve(md.vertices.size()*2); for(const Vertex& v:md.vertices){ us.push_back(v.u); us.push_back(1.0-v.v); } arr(obj,"UV",us,false); obj.close(); }   // FBX V runs bottom-up
      obj.open("Layer: 0"); obj.line("Version: 100"); obj.open("LayerElement"); obj.line("Type: \"LayerElementNormal\""); obj.line("TypedIndex: 0"); obj.close();
      if(md.uvSetCount>0){ obj.open("LayerElement"); obj.line("Type: \"LayerElementUV\""); obj.line("TypedIndex: 0"); obj.close(); } obj.close(); obj.close(); nGeom++;
      C("OO",gid,mid);
      if(skin&&!md.skin.empty()){ const int64_t sk=id(); obj.open("Deformer: "+std::to_string(sk)+", "+nm(name+"_Skin","Deformer")+", \"Skin\""); obj.line("Version: 101"); obj.line("Link_DeformAcuracy: 50"); obj.close(); nDef++; C("OO",sk,gid);
        for(size_t j=0;j<skin->joints.size();j++){ const int jn=skin->joints[j]; if(jn<0||jn>=(int)m.nodes.size()||!inScene[(size_t)jn]) continue;
          std::vector<long long> ix; std::vector<double> wt; for(size_t v=0;v<md.skin.size();v++) for(int k=0;k<4;k++) if(md.skin[v].joints[k]==j&&md.skin[v].weights[k]>1e-5f){ ix.push_back((long long)v); wt.push_back(md.skin[v].weights[k]); }
          if(ix.empty()) continue; const int64_t cl=id(); obj.open("Deformer: "+std::to_string(cl)+", "+nm(m.nodes[(size_t)jn].name,"SubDeformer")+", \"Cluster\""); obj.line("Version: 100"); obj.line("UserData: \"\", \"\"");
          arr(obj,"Indexes",ix,true); arr(obj,"Weights",wt,false); Mat4 I; std::vector<double> tm,tl; for(int k=0;k<16;k++) tm.push_back(I.m[k]);
          Mat4 bind=j<skin->inverseBindMatrices.size()?skin->inverseBindMatrices[j].inverse():m.nodeWorld(jn); for(int k=0;k<16;k++) tl.push_back(bind.m[k]);
          arr(obj,"Transform",tm,false); arr(obj,"TransformLink",tl,false); obj.close(); nDef++; C("OO",cl,sk); C("OO",nodeId[(size_t)jn],cl); } }
      pi++; } }
  // ---- animation: one stack/layer per clip
  std::vector<std::string> clipNames=opt.clips.empty()?rig.clips->names():opt.clips; std::map<std::string,int> boneNode; for(size_t i=0;i<m.nodes.size();i++) if(inScene[i]) boneNode[m.nodes[i].name]=(int)i;
  if(opt.animations) for(const std::string& cn:clipNames){ auto clip=rig.clips->find(cn); if(!clip) continue; bool any=false; const int64_t st=id(), ly=id();
    std::ostringstream body; W cw; cw.depth=1; std::ostringstream cconn;
    for(const BoneTrack& t:clip->tracks){ auto it=boneNode.find(t.bone); if(it==boneNode.end()) continue; const int64_t bid=nodeId[(size_t)it->second];
      auto addCurves=[&](const char* label,const char* prop,const std::vector<float>& times,const std::vector<std::array<double,3>>& vals,double defX,double defY,double defZ){
        if(times.empty()) return; any=true; const int64_t cnid=id(); obj.open("AnimationCurveNode: "+std::to_string(cnid)+", "+nm(label,"AnimCurveNode")+", \"\"");
        obj.open("Properties70"); obj.line("P: \"d|X\", \"Number\", \"\", \"A\","+num(defX)); obj.line("P: \"d|Y\", \"Number\", \"\", \"A\","+num(defY)); obj.line("P: \"d|Z\", \"Number\", \"\", \"A\","+num(defZ)); obj.close(); obj.close(); nCN++;
        C("OO",cnid,ly); C("OP",cnid,bid,prop);
        const char* ax[3]={"d|X","d|Y","d|Z"}; for(int a=0;a<3;a++){ const int64_t cv=id(); obj.open("AnimationCurve: "+std::to_string(cv)+", "+nm("","AnimCurve")+", \"\""); obj.line("Default: 0"); obj.line("KeyVer: 4008");
          std::vector<long long> kt; std::vector<double> kv; for(size_t k=0;k<times.size();k++){ kt.push_back((long long)std::llround((double)times[k]*kTime)); kv.push_back(vals[k][(size_t)a]); }
          arr(obj,"KeyTime",kt,true); arr(obj,"KeyValueFloat",kv,false); obj.line("KeyAttrFlags: *1 {"); obj.line("\ta: 8456"); obj.line("}"); obj.line("KeyAttrDataFloat: *4 {"); obj.line("\ta: 0,0,218434821,0"); obj.line("}");
          obj.line("KeyAttrRefCount: *1 {"); obj.line("\ta: "+std::to_string(times.size())); obj.line("}"); obj.close(); nCurve++; C("OP",cv,cnid,ax[a]); } };
      if(!t.translation.empty()){ std::vector<std::array<double,3>> v; for(const Vec3& p:t.translation.values) v.push_back({p.x,p.y,p.z}); addCurves("T","Lcl Translation",t.translation.times,v,v[0][0],v[0][1],v[0][2]); }
      if(!t.rotation.empty()){ std::vector<std::array<double,3>> v; double px=0,py=0,pz=0; bool first=true; for(const Quat& q:t.rotation.values){ double ex,ey,ez; euler(q,ex,ey,ez); if(!first){ ex=unwrap(ex,px); ey=unwrap(ey,py); ez=unwrap(ez,pz); } first=false; px=ex; py=ey; pz=ez; v.push_back({ex,ey,ez}); }
        addCurves("R","Lcl Rotation",t.rotation.times,v,v[0][0],v[0][1],v[0][2]); } }
    obj.open("AnimationStack: "+std::to_string(st)+", "+nm(cn,"AnimStack")+", \"\""); obj.open("Properties70"); obj.line("P: \"LocalStart\", \"KTime\", \"Time\", \"\",0"); obj.line("P: \"LocalStop\", \"KTime\", \"Time\", \"\","+std::to_string((long long)std::llround((double)clip->duration*kTime)));
    obj.line("P: \"ReferenceStart\", \"KTime\", \"Time\", \"\",0"); obj.line("P: \"ReferenceStop\", \"KTime\", \"Time\", \"\","+std::to_string((long long)std::llround((double)clip->duration*kTime))); obj.close(); obj.close(); nStack++;
    obj.open("AnimationLayer: "+std::to_string(ly)+", "+nm("BaseLayer","AnimLayer")+", \"\""); obj.close(); nLayer++; C("OO",ly,st); (void)any; }
  // ---- assemble
  W f; f.line("; FBX 7.4.0 project file"); f.line("; Created by NEXUS ENGINE"); f.line("FBXHeaderExtension:  {"); f.depth++; f.line("FBXHeaderVersion: 1003"); f.line("FBXVersion: 7400"); f.line("Creator: \"NEXUS ENGINE\""); f.close();
  f.open("GlobalSettings"); f.line("Version: 1000"); f.open("Properties70"); f.line("P: \"UpAxis\", \"int\", \"Integer\", \"\",1"); f.line("P: \"UpAxisSign\", \"int\", \"Integer\", \"\",1"); f.line("P: \"FrontAxis\", \"int\", \"Integer\", \"\",2");
  f.line("P: \"FrontAxisSign\", \"int\", \"Integer\", \"\",1"); f.line("P: \"CoordAxis\", \"int\", \"Integer\", \"\",0"); f.line("P: \"CoordAxisSign\", \"int\", \"Integer\", \"\",1");
  f.line("P: \"UnitScaleFactor\", \"double\", \"Number\", \"\",100"); f.line("P: \"OriginalUnitScaleFactor\", \"double\", \"Number\", \"\",100"); f.close(); f.close();
  f.open("Documents"); f.line("Count: 1"); f.open("Document: 1000000000, \"Scene\", \"Scene\""); f.open("Properties70"); f.close(); f.line("RootNode: 0"); f.close(); f.close();
  f.line("References:  {"); f.line("}");
  const size_t total=nModel+nGeom+nDef+nAttr+nStack+nLayer+nCN+nCurve;
  f.open("Definitions"); f.line("Version: 100"); f.line("Count: "+std::to_string(total+1)); f.open("ObjectType: \"GlobalSettings\""); f.line("Count: 1"); f.close();
  auto ot=[&](const char* n,size_t c){ if(!c) return; f.open(std::string("ObjectType: \"")+n+"\""); f.line("Count: "+std::to_string(c)); f.close(); };
  ot("Model",nModel); ot("Geometry",nGeom); ot("Deformer",nDef); ot("NodeAttribute",nAttr); ot("AnimationStack",nStack); ot("AnimationLayer",nLayer); ot("AnimationCurveNode",nCN); ot("AnimationCurve",nCurve); f.close();
  f.line("Objects:  {"); f.o<<obj.o.str(); f.line("}"); f.line("Connections:  {"); f.o<<conn.str(); f.line("}");
  std::ofstream out(path,std::ios::binary|std::ios::trunc); if(!out) return bad("cannot write "+path); const std::string text=f.o.str(); out.write(text.data(),(std::streamsize)text.size()); out.flush(); return out.good()?true:bad("write failed");
}
}
