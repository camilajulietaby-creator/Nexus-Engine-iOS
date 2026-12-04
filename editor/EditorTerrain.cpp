#include <set>
// Stage 9.2 editor integration of the terrain: sculpt / paint / generate / import / layers with undo, panel data, navmesh ground source.
#include "Editor.h"
#include <filesystem>
#include "../engine/core/Log.h"
#include <algorithm>
#include <cmath>
namespace nx::editor {
using namespace terrain;
TerrainSystem& Editor::terrainSystem(){ if(!terrain_) terrain_=std::make_unique<TerrainSystem>(w_); return *terrain_; }
void Editor::updateTerrain(const Camera& cam){
  if(!terrain_){ bool any=false; for(ObjectId i:w_.allIds()){ const Object* o=w_.find(i); if(o&&o->terrain){ any=true; break; } } if(!any) return; }
  terrainSystem().update(cam); }
void Editor::bindTerrainNav(nav::NavSystem& n){
  if(!terrain_) return; navGeo_.sources.clear(); navGeo_.sources.push_back(n.physicsSource()); navGeo_.sources.push_back(terrain_->navSource()); n.setSource(&navGeo_); }

namespace {
Vec3 col3(const Json& j,Vec3 d){ if(!j.isArray()||j.size()<3) return d; return {j.at(0).asFloat(d.x),j.at(1).asFloat(d.y),j.at(2).asFloat(d.z)}; }
bool finite(float v){ return std::isfinite(v); }
}
// Conservative texel rectangles touched by an edit of radius r around local (lx,lz).
static Rect hRect(const Terrain& t,float lx,float lz,float r){ int res=t.resolution(); Rect o; o.x0=std::max(0,(int)std::floor((lx-r)/t.cellX())-2); o.x1=std::min(res-1,(int)std::ceil((lx+r)/t.cellX())+2); o.z0=std::max(0,(int)std::floor((lz-r)/t.cellZ())-2); o.z1=std::min(res-1,(int)std::ceil((lz+r)/t.cellZ())+2); return o; }
static Rect sRect(const Terrain& t,float lx,float lz,float r){ int n=t.splatResolution(); float mx=t.sizeX()/n, mz=t.sizeZ()/n; Rect o; o.x0=std::max(0,(int)std::floor((lx-r)/mx)-2); o.x1=std::min(n-1,(int)std::ceil((lx+r)/mx)+2); o.z0=std::max(0,(int)std::floor((lz-r)/mz)-2); o.z1=std::min(n-1,(int)std::ceil((lz+r)/mz)+2); return o; }

void Editor::terrainSnapshotCmd(ObjectId id,const std::string& label,std::shared_ptr<Terrain> before){
  Terrain* t=terrainSystem().terrain(id); if(!t) return; auto after=std::make_shared<Terrain>(*t);
  auto setTo=[this,id](std::shared_ptr<Terrain> s){ return [this,id,s]{ if(Terrain* x=terrainSystem().terrain(id)){ *x=*s; x->markAll(); w_.touch(); } }; };
  push(Cmd{label,setTo(before),setTo(after)}); }

namespace {
// Landscape presets (Terrain phase 1): sensible generator settings; every explicit argument of the action overrides the preset.
bool landscapeParams(GenParams& g,const Json& a,std::string* err){
  const std::string pr=a["preset"].asString("");
  if(!pr.empty()){
    if(pr=="mountains"){ g.octaves=6; g.frequency=2.5f; g.persistence=.5f; g.ridged=true; g.heightRange=120.f; g.warp=.35f; g.curve=1.4f; g.hydraulicDroplets=150000; g.thermalIterations=4; }
    else if(pr=="hills"){ g.octaves=5; g.frequency=2.f; g.persistence=.45f; g.heightRange=35.f; g.warp=.2f; g.curve=1.1f; g.hydraulicDroplets=60000; g.thermalIterations=6; }
    else if(pr=="plains"){ g.octaves=4; g.frequency=1.5f; g.persistence=.4f; g.heightRange=8.f; g.warp=.1f; g.curve=1.5f; g.hydraulicDroplets=20000; }
    else if(pr=="islands"){ g.octaves=5; g.frequency=2.5f; g.heightRange=45.f; g.islandFalloff=1.f; g.warp=.25f; g.curve=1.2f; g.baseHeight=-8.f; g.hydraulicDroplets=60000; g.thermalIterations=4; }
    else if(pr=="canyon"){ g.octaves=5; g.frequency=2.f; g.heightRange=70.f; g.warp=.3f; g.curve=.9f; g.terraces=7.f; g.hydraulicDroplets=120000; }
    else { if(err) *err="unknown preset '"+pr+"' (mountains, hills, plains, islands, canyon)"; return false; } }
  if(a["seed"].isNumber()) g.seed=(uint32_t)a["seed"].asInt(1); else if(pr.empty()) g.seed=1;
  if(a["octaves"].isNumber()) g.octaves=std::max(1,std::min(10,a["octaves"].asInt(5))); if(a["frequency"].isNumber()) g.frequency=a["frequency"].asFloat(3.f); if(a["persistence"].isNumber()) g.persistence=a["persistence"].asFloat(.5f);
  if(a["heightRange"].isNumber()) g.heightRange=a["heightRange"].asFloat(40.f); if(a["baseHeight"].isNumber()) g.baseHeight=a["baseHeight"].asFloat(0.f); if(a["ridged"].isBool()) g.ridged=a["ridged"].asBool(false);
  if(a["islandFalloff"].isNumber()) g.islandFalloff=a["islandFalloff"].asFloat(0.f); if(a["thermal"].isNumber()) g.thermalIterations=std::max(0,std::min(200,a["thermal"].asInt(0)));
  if(a["warp"].isNumber()) g.warp=a["warp"].asFloat(0.f); if(a["curve"].isNumber()) g.curve=a["curve"].asFloat(1.f); if(a["terraces"].isNumber()) g.terraces=a["terraces"].asFloat(0.f);
  if(a["erosion"].isNumber()) g.hydraulicDroplets=std::max(0,std::min(600000,a["erosion"].asInt(0))); if(a["erosionStrength"].isNumber()) g.erosionStrength=a["erosionStrength"].asFloat(1.f);
  return true; }
}
int Editor::nextZoneNumber()const{ std::set<int> used; for(ObjectId i:w_.allIds()){ const Object* q=w_.find(i); if(!q||q->name.rfind("Zona ",0)!=0) continue; int n=std::atoi(q->name.c_str()+5); if(n>0) used.insert(n); } int n=1; while(used.count(n)) n++; return n; }
ObjectId Editor::terrainTarget(ObjectId id){
  const Object* o=w_.find(id);
  if(o&&(o->terrain||!(o->mesh||o->model||o->player||o->animator||o->rigidbody||o->collider||o->camera||o->water||o->light))) return id;     // an existing terrain or a bare empty
  ObjectId n=createEmpty("Zona "+std::to_string(nextZoneNumber())); if(!n) return 0;
  Vec3 at{camera.target.x-128.f,0.f,camera.target.z-128.f}; Transform tr; tr.position=at; w_.setLocal(n,tr); select(n); return n; }
bool Editor::terrainNeighbor(ObjectId id,const std::string& dir,const Json& a,std::string* err){
  auto fail=[&](const std::string& m){ if(err)*err=m; return false; };
  TerrainSystem& ts=terrainSystem(); Terrain* src=ts.terrain(id); if(!src) return fail("select a terrain first");
  int side=dir=="east"?0:dir=="west"?1:dir=="north"?2:dir=="south"?3:-1; if(side<0) return fail("direction: east, west, north or south");
  Transform st=w_.worldTransform(id); Vec3 pos=st.position; if(side==0) pos.x+=src->sizeX(); else if(side==1) pos.x-=src->sizeX(); else if(side==2) pos.z+=src->sizeZ(); else pos.z-=src->sizeZ();
  for(ObjectId i:w_.allIds()){ const Object* q=w_.find(i); if(!q||!q->terrain||i==id) continue; Vec3 p=w_.worldTransform(i).position; if(std::fabs(p.x-pos.x)<.5f&&std::fabs(p.z-pos.z)<.5f) return fail("there is already a terrain tile on that side"); }
  beginGroup("Add terrain zone");
  ObjectId n=createEmpty("Zona "+std::to_string(nextZoneNumber())); bool ok=n!=0; if(!ok){ endGroup(); return fail("could not create the zone"); }
  Transform tr; tr.position=pos; tr.rotation=st.rotation; tr.scale=st.scale; w_.setLocal(n,tr);
  std::string e; ok=addComponent(n,"Terrain",&e);
  Terrain* nt=nullptr;
  if(ok){ GenParams g; Json args=a["preset"].isString()?a:Json::object(); landscapeParams(g,args,&e); g.seed=a["seed"].isNumber()?(uint32_t)a["seed"].asInt(1):(uint32_t)(1000+n*7919); if(!a["preset"].isString()) g.heightRange=std::max(10.f,src->bounds().max.y-src->bounds().min.y);
    ok=ts.create(n,src->resolution(),src->sizeX(),src->sizeZ(),&g,&e); nt=ts.terrain(n); if(ok&&!nt) ok=false; }
  if(ok){ std::vector<TerrainLayer> L=src->layers(); for(size_t i=0;i<L.size();i++){ if(i==0) nt->setLayer(0,L[0]); else nt->addLayer(L[i],nullptr); }
    if(L.size()>1) { Json aa=Json::object(); aa.set("id",Json((double)n)); terrainAction("autoTexture",aa,nullptr); nt=ts.terrain(n); }   // same layers, painted by the same rules
    Terrain::join(*src,side,*nt,side==0?1:side==1?0:side==2?3:2,12,false); nt->markAll();
    if(w_.hasComponent(id,"Collider")){ addComponent(n,"Collider",nullptr); setProperty(n,"Collider","shape",Json("mesh"),nullptr); setProperty(n,"Collider","mesh",Json(""),nullptr); }
    Object* no=w_.find(n); Object* so=w_.find(id); if(no&&no->terrain&&so&&so->terrain){ no->terrain->bakeResolution=so->terrain->bakeResolution; }
    select(n); }
  endGroup(); if(!ok) return fail(e.empty()?"could not create the neighbouring terrain":e); return true; }
bool Editor::terrainJoin(ObjectId id,std::string* err){
  auto fail=[&](const std::string& m){ if(err)*err=m; return false; };
  TerrainSystem& ts=terrainSystem(); Terrain* a=ts.terrain(id); if(!a) return fail("select a terrain first");
  Vec3 pa=w_.worldTransform(id).position; int joined=0; beginGroup("Join terrain zones");
  for(ObjectId i:w_.allIds()){ if(i==id) continue; const Object* q=w_.find(i); if(!q||!q->terrain) continue; Terrain* b=ts.terrain(i); if(!b) continue; Vec3 pb=w_.worldTransform(i).position; const float tol=.75f;
    int sa=-1,sb=-1;
    if(std::fabs(pb.z-pa.z)<tol&&std::fabs(pb.x-(pa.x+a->sizeX()))<tol){ sa=0; sb=1; } else if(std::fabs(pb.z-pa.z)<tol&&std::fabs(pb.x+b->sizeX()-pa.x)<tol){ sa=1; sb=0; }
    else if(std::fabs(pb.x-pa.x)<tol&&std::fabs(pb.z-(pa.z+a->sizeZ()))<tol){ sa=2; sb=3; } else if(std::fabs(pb.x-pa.x)<tol&&std::fabs(pb.z+b->sizeZ()-pa.z)<tol){ sa=3; sb=2; }
    if(sa<0) continue; auto ba=std::make_shared<Terrain>(*a), bb=std::make_shared<Terrain>(*b); Terrain::join(*a,sa,*b,sb,12); terrainSnapshotCmd(id,"Join terrain",ba); terrainSnapshotCmd(i,"Join terrain",bb); joined++; }
  endGroup(); if(!joined) return fail("no terrain tile touches this one (tiles must share an edge; use Add zone to place one)"); return true; }
bool Editor::terrainAction(const std::string& what,const Json& a,std::string* err){
  auto fail=[&](const std::string& m){ if(err)*err=m; return false; };
  if(playing_&&what!="save") return fail("terrain editing is disabled in Play mode");
  ObjectId id=a["id"].isNumber()?a["id"].asU64():primary();
  if(what=="create"&&!a["id"].isNumber()){ if(w_.find(id)||!id) id=terrainTarget(id); }                // creating: the terrain is its own object, never a component of the selected character / prop
  Object* o=w_.find(id); if(!o) return fail("select an object (or pass id)");
  TerrainSystem& ts=terrainSystem();
  if(what=="neighbor") return terrainNeighbor(id,a["dir"].asString("east"),a,err);
  if(what=="join") return terrainJoin(id,err);
  if(what=="collider"){      // physics collider = triangle mesh of the heightfield (static); rebuilt by ScenePhysics when the terrain is sculpted in Play
    if(!o->terrain) return fail("the object has no Terrain component");
    if(o->rigidbody) return fail("a terrain collider must be static: remove the Rigidbody");
    beginGroup("Terrain Collider"); bool ok=true; if(!w_.hasComponent(id,"Collider")) ok=addComponent(id,"Collider",err);
    if(ok) ok=setProperty(id,"Collider","shape",Json("mesh"),err)&&setProperty(id,"Collider","mesh",Json(""),err); endGroup(); return ok; }
  if(what=="create"){
    if(o&&o->name=="Empty"&&!o->terrain) rename(id,"Zona "+std::to_string(nextZoneNumber()));
    int res=a["resolution"].asInt(257); float sx=a["sizeX"].asFloat(256), sz=a["sizeZ"].asFloat(sx); if(!finite(sx)||!finite(sz)) return fail("invalid size");
    GenParams g; bool gen=a["generate"].asBool(true); if(!landscapeParams(g,a,err)) return false;
    beginGroup("Create terrain"); bool ok=true; if(!w_.hasComponent(id,"Terrain")) ok=addComponent(id,"Terrain",err);
    std::shared_ptr<Terrain> before; if(ok&&ts.terrain(id)) before=std::make_shared<Terrain>(*ts.terrain(id));
    if(ok) ok=ts.create(id,res,sx,sz,gen?&g:nullptr,err);
    if(ok){ Terrain* t=ts.terrain(id); auto after=std::make_shared<Terrain>(*t); TerrainSystem* tsp=&ts; push(Cmd{"Create terrain",[this,id,before,tsp]{ if(before){ if(Terrain* x=tsp->terrain(id)){ *x=*before; x->markAll(); } } w_.touch(); },[this,id,after,tsp]{ if(Terrain* x=tsp->terrain(id)){ *x=*after; x->markAll(); } w_.touch(); }}); }
    endGroup(); return ok; }
  Terrain* t=ts.terrain(id); if(!t) return fail("the object has no loaded terrain (use terrain.create or set the asset)");
  Mat4 W=w_.worldMatrix(id); bool inv_ok=false; Mat4 inv=W.inverse(&inv_ok);
  if(what=="brush"||what=="paint"){
    if(!a["x"].isNumber()||!a["z"].isNumber()||!finite(a["x"].asFloat())||!finite(a["z"].asFloat())) return fail("x and z (world) required"); if(!inv_ok) return fail("singular terrain transform");
    Vec3 wp{a["x"].asFloat(),0,a["z"].asFloat()}; Vec3 l=inv.transformPoint(wp); float r=std::max(.1f,std::min(500.f,a["radius"].asFloat(8.f)));
    auto before=std::make_shared<Patch>(t->capture(hRect(*t,l.x,l.z,r),sRect(*t,l.x,l.z,r))); Rect res;
    if(what=="brush"){ Brush b; if(!brushModeFromString(a["mode"].asString("raise"),b.mode)) return fail("unknown brush mode (raise, lower, smooth, flatten, setHeight, noise)"); b.radius=r; b.strength=a["strength"].asFloat(1.f); b.falloff=a["falloff"].asFloat(.5f); if(a["target"].isNumber()&&finite(a["target"].asFloat())) b.target=a["target"].asFloat(); else { float hy=0; ts.heightAt(id,wp.x,wp.z,hy); b.target=hy; }   // flatten / setHeight default: height under the cursor (world Y)
 res=ts.brush(id,wp,b); }
    else { res=ts.paint(id,wp,a["layer"].asInt(0),r,a["strength"].asFloat(1.f),a["falloff"].asFloat(.5f)); }
    if(res.empty()) return fail("nothing changed (outside the terrain, or invalid layer / values)");
    auto after=std::make_shared<Patch>(t->capture(before->hr,before->sr)); TerrainSystem* tsp=&ts;
    // capture() returns the CURRENT content of the rectangles: `before` was taken first (pre edit), `after` now (post edit)
    push(Cmd{what=="brush"?"Sculpt terrain":"Paint terrain",[this,id,before,tsp]{ if(Terrain* x=tsp->terrain(id)){ x->apply(*before); } w_.touch(); },[this,id,after,tsp]{ if(Terrain* x=tsp->terrain(id)){ x->apply(*after); } w_.touch(); }}); return true; }
  // whole-terrain operations: full snapshot undo
  auto before=std::make_shared<Terrain>(*t); std::string label; bool ok=true;
  if(what=="generate"){ GenParams g; if(!landscapeParams(g,a,err)){ *t=*before; return false; } t->generate(g); label="Generate terrain"; }
  else if(what=="erode"){ t->erodeHydraulic(std::max(1000,std::min(600000,a["droplets"].asInt(80000))),(uint32_t)a["seed"].asInt(1),a["strength"].asFloat(1.f)); label="Erode terrain"; }
  else if(what=="import"){ ok=ts.importHeightmap(id,a["path"].asString(),a["min"].asFloat(0.f),a["max"].asFloat(100.f),err); label="Import heightmap"; }
  else if(what=="resample"){ ok=t->resample(a["resolution"].asInt(257),err); label="Resample terrain"; }
  else if(what=="layerAdd"||what=="layerSet"){ TerrainLayer L; int i=a["index"].asInt(-1); if(what=="layerSet"){ if(i<0||i>=(int)t->layers().size()) return fail("invalid layer index"); L=t->layers()[(size_t)i]; }
    L.name=a["name"].asString(L.name); L.texture=a["texture"].asString(L.texture); L.color=col3(a["color"],L.color); L.tileSize=a["tileSize"].asFloat(L.tileSize); L.roughness=a["roughness"].asFloat(L.roughness); L.metallic=a["metallic"].asFloat(L.metallic);
    ok=what=="layerAdd"?t->addLayer(L,err):t->setLayer(i,L); if(!ok&&err&&err->empty()) *err="invalid layer"; label=what=="layerAdd"?"Add terrain layer":"Edit terrain layer"; }
  else if(what=="autoTexture"){                                       // one tap: grass everywhere, rock on slopes, sand near the lowest ground, snow on the highest, from the bundled ground textures
    if(project_.root().empty()) return fail("open a project first"); if(bundledAssetsRoot.empty()) return fail("no bundled ground textures on this device");
    namespace fsx=std::filesystem; std::error_code ec; fsx::create_directories(project_.abs("Assets/Textures/Terrain"),ec);
    struct LT{ const char* name; const char* file; float tile; float rough; Vec3 col; } L4[4]={{"Grass","proc_grass_2k.jpg",6.f,.9f,{.35f,.5f,.2f}},{"Rock","proc_rock_2k.jpg",8.f,.88f,{.45f,.4f,.35f}},{"Sand","proc_sand_2k.jpg",5.f,.95f,{.7f,.6f,.4f}},{"Snow","proc_snow_2k.jpg",6.f,.8f,{.9f,.93f,1.f}}};
    for(auto& l:L4){ std::string src=bundledAssetsRoot+"/textures/terrain/"+l.file; if(!fsx::is_regular_file(src,ec)) return fail(std::string("bundled ground texture not found: ")+l.file); fsx::copy_file(src,project_.abs(std::string("Assets/Textures/Terrain/")+l.file),fsx::copy_options::overwrite_existing,ec); if(ec) return fail("cannot copy "+std::string(l.file)); }
    while(t->layers().size()>1&&t->removeLayer((int)t->layers().size()-1,err)){}
    for(int i=0;i<4;i++){ TerrainLayer T; T.name=L4[i].name; T.texture=std::string("Assets/Textures/Terrain/")+L4[i].file; T.tileSize=L4[i].tile; T.roughness=L4[i].rough; T.color=L4[i].col; if(i==0) ok=t->setLayer(0,T); else ok=t->addLayer(T,err); if(!ok) break; }
    if(ok){ std::vector<float> hs=t->heights(); auto pct=[&](float f){ size_t k=std::min(hs.size()-1,(size_t)(f*(float)hs.size())); std::nth_element(hs.begin(),hs.begin()+(long)k,hs.end()); return hs[k]; };
      const float sandTop=pct(.12f), sandCore=pct(.06f), snowLow=pct(.90f), snowCore=pct(.95f); t->fillLayer(0);                      // percentiles of the height: the same look for a flat plain and for tall mountains
      t->paintByRules(1,28.f,38.f,-1e4f,1e4f,.5f); t->paintByRules(1,38.f,90.f,-1e4f,1e4f,1.f);                      // rock on slopes (soft ramp, then full)
      t->paintByRules(2,0.f,30.f,-1e4f,sandTop,.6f); t->paintByRules(2,0.f,24.f,-1e4f,sandCore,1.f);                  // sand on the lowest flat ground (lowest ~10% of the land)
      t->paintByRules(3,0.f,40.f,snowLow,1e4f,.6f); t->paintByRules(3,0.f,32.f,snowCore,1e4f,1.f); }                 // snow on the highest ground that is not too steep
    label="Auto texture"; }
  else if(what=="layerRemove"){ ok=t->removeLayer(a["index"].asInt(-1),err); label="Remove terrain layer"; }
  else if(what=="rules"){ Rect r=t->paintByRules(a["layer"].asInt(0),a["minSlope"].asFloat(0),a["maxSlope"].asFloat(90),a["minHeight"].asFloat(-1e4f),a["maxHeight"].asFloat(1e4f),a["strength"].asFloat(1.f)); ok=!r.empty(); if(!ok&&err) *err="no texel matched the rules"; label="Paint terrain by rules"; }
  else if(what=="save") return ts.save(id,err);
  else if(what=="reload"){ return ts.reload(id,err); }
  else return fail("unknown terrain action '"+what+"'");
  if(!ok){ *t=*before; t->markAll(); return false; }
  t->markAll(); terrainSnapshotCmd(id,label,before); return true; }

bool Editor::addBundledTerrainLayer(const Json& a,std::string* err){
  auto fail=[&](const std::string& m){ if(err)*err=m; return false; };
  if(project_.root().empty()) return fail("open a project first");
  const std::string file=std::filesystem::path(a["file"].asString("rocky_terrain_03_albedo_2k.jpg")).filename().string();
  if(bundledAssetsRoot.empty()||file.empty()) return fail("no bundled ground textures on this device");
  const std::string src=bundledAssetsRoot+"/textures/terrain/"+file; std::error_code ec; if(!std::filesystem::is_regular_file(src,ec)) return fail("bundled ground texture not found: "+file);
  std::filesystem::create_directories(project_.abs("Assets/Textures/Terrain"),ec); std::filesystem::copy_file(src,project_.abs("Assets/Textures/Terrain/"+file),std::filesystem::copy_options::overwrite_existing,ec); if(ec) return fail("cannot copy the texture into the project: "+ec.message());
  Json args=Json::object(); args.set("texture",std::string("Assets/Textures/Terrain/")+file); args.set("name",a["name"].asString("Rock")); args.set("tileSize",a["tileSize"].asFloat(8.f)); args.set("roughness",a["roughness"].asFloat(.88f));
  if(a["id"].isNumber()) args.set("id",a["id"]);
  return terrainAction("layerAdd",args,err); }
Json Editor::terrainJson(){
  Json j=Json::object(); j.set("playing",playing_); Json arr=Json::array();
  if(terrain_){ const TerrainStats& s=terrain_->stats(); Json st=Json::object(); st.set("terrains",(uint64_t)s.terrains); st.set("chunks",(uint64_t)s.chunksTotal); st.set("resident",(uint64_t)s.chunksResident); st.set("builds",(uint64_t)s.builds); st.set("bakes",(uint64_t)s.bakes); st.set("triangles",(uint64_t)s.triangles); st.set("textureBytes",(uint64_t)s.textureBytes); st.set("dataBytes",(uint64_t)s.dataBytes); st.set("updateMs",s.updateMs);
    Json lods=Json::array(); for(size_t x:s.lod) lods.push((uint64_t)x); st.set("lod",lods); j.set("stats",st);
    for(ObjectId id:w_.allIds()){ const Terrain* t=terrain_->terrain(id); if(!t) continue; Json e=Json::object(); e.set("id",(uint64_t)id); e.set("resolution",t->resolution()); e.set("sizeX",t->sizeX()); e.set("sizeZ",t->sizeZ()); e.set("splat",t->splatResolution());
      Json ls=Json::array(); for(auto& L:t->layers()){ Json l=Json::object(); l.set("name",L.name); l.set("texture",L.texture); l.set("tileSize",L.tileSize); l.set("roughness",L.roughness); l.set("metallic",L.metallic); Json c=Json::array(); c.push(L.color.x); c.push(L.color.y); c.push(L.color.z); l.set("color",c); ls.push(l); } e.set("layers",ls); arr.push(e); }
    Json is=Json::array(); for(auto& x:terrain_->issues()) is.push(x); j.set("issues",is); }
  j.set("terrains",arr); return j; }
}
