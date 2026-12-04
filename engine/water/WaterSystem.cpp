#include "WaterSystem.h"
#include "../core/Log.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
namespace nx::water {
namespace {
float sm(float a,float b,float x){ float t=std::max(0.f,std::min(1.f,(x-a)/(b-a))); return t*t*(3-2*t); }
uint32_t h32(uint32_t x){ x^=x>>16; x*=0x7feb352dU; x^=x>>15; x*=0x846ca68bU; x^=x>>16; return x; }
float vn(float x,float z){ int ix=(int)std::floor(x), iz=(int)std::floor(z); float fx=x-ix, fz=z-iz; fx=fx*fx*(3-2*fx); fz=fz*fz*(3-2*fz); auto r=[&](int a,int b){ return (h32((uint32_t)a*73856093u^(uint32_t)b*19349663u)>>8)*(1.f/16777216.f); };
  return (r(ix,iz)+(r(ix+1,iz)-r(ix,iz))*fx)*(1-fz)+(r(ix,iz+1)+(r(ix+1,iz+1)-r(ix,iz+1))*fx)*fz; }
bool parsePath(const std::string& t,std::vector<std::pair<float,float>>& out){
  out.clear(); std::vector<float> v; const char* c=t.c_str(); char* e=nullptr; while(*c){ while(*c==','||*c==';'||*c==' '||*c=='\n') c++; if(!*c) break; float f=std::strtof(c,&e); if(e==c) break; v.push_back(f); c=e; if(v.size()>2000) break; }
  for(size_t i=0;i+1<v.size();i+=2) if(std::isfinite(v[i])&&std::isfinite(v[i+1])) out.push_back({v[i],v[i+1]}); return out.size()>=2; }
uint8_t b8(float v){ return (uint8_t)std::lround(std::max(0.f,std::min(1.f,v))*255.f); }
}
bool WaterSystem::Body::riverNear(float x,float z,float& y,float& dist)const{
  if(!river||rs.size()<2) return false; float best=1e30f, by=0; for(size_t i=0;i+1<rs.size();i++){ const RS& a=rs[i]; const RS& b=rs[i+1]; float dx=b.x-a.x, dz=b.z-a.z, l2=dx*dx+dz*dz; float t=l2>1e-9f?((x-a.x)*dx+(z-a.z)*dz)/l2:0.f; t=std::max(0.f,std::min(1.f,t));
    float px=a.x+dx*t-x, pz=a.z+dz*t-z, d2=px*px+pz*pz; if(d2<best){ best=d2; by=a.y+(b.y-a.y)*t; } }
  y=by; dist=std::sqrt(best); return true; }
bool WaterSystem::Body::riverAt(float x,float z,float& y)const{ float d; if(!riverNear(x,z,y,d)) return false; return d<=hw; }
WaterSystem::WaterSystem(World& w,terrain::TerrainSystem* t):w_(w),terrain_(t){}
WaterSystem::~WaterSystem(){ reset(); }
void WaterSystem::unload(Body& b){
  Renderer& R=w_.renderer(); if(b.ent.valid()&&w_.scene().alive(b.ent)){ R.removeDrawablesFor(b.ent); w_.scene().destroy(b.ent); }
  if(b.dyn!=0xFFFFFFFFu) R.destroyDynamicMesh(b.dyn); if(b.mesh.vb.valid()) R.releaseMesh(b.mesh); if(b.mat.valid()) R.materials().destroy(b.mat); if(b.tex.valid()) R.textures().release(b.tex); gc_=true;
  b.ent=Entity{}; b.mesh=GpuMesh{}; b.mat={}; b.tex={}; b.dyn=0xFFFFFFFFu; b.built=false; b.baked=false; b.verts.clear(); b.haveTime=false; }
void WaterSystem::reset(){ for(auto& r:rip_) r=Rip{}; actors_.clear(); splashes_.clear(); bubbles_.clear(); if(fogSaved_){ w_.renderer().settings.fog=fogSaved_v; fogSaved_=false; } camUnder_=false; lastTime_=-1; for(auto& kv:bodies_) unload(kv.second); bodies_.clear(); w_.renderer().textures().collectGarbage(); stats_=WaterStats{}; }
void WaterSystem::build(ObjectId id,Body& b,const WaterC& c,Vec3 centre){
  Renderer& R=w_.renderer(); int N=c.gridCells; b.N=N; b.centre=centre; b.waves=WaveSet::from(c); b.level=centre.y; b.river=false; b.rs.clear(); MeshData m; b.builtTver=terrain_?terrain_->versionSum():0;
  std::vector<std::pair<float,float>> pts; 
  if(c.shape==1&&parsePath(c.path,pts)){                                  // ---- river ribbon along the path (Catmull-Rom smoothed, ~0.6 half-widths per sample)
    b.river=true; b.hw=std::max(.25f,c.riverWidth*.5f); const int M=7; b.across=M; std::vector<Vec3> ctl; for(auto& q:pts) ctl.push_back({centre.x+q.first,0.f,centre.z+q.second});
    float len=0; for(size_t i=0;i+1<ctl.size();i++) len+=length(ctl[i+1]-ctl[i]); const int want=(int)std::max(2.f,std::min(400.f,len/std::max(1.f,b.hw*.6f))); std::vector<Body::RS> sm;
    for(int k=0;k<=want;k++){ float u=(float)k/want*(float)(ctl.size()-1); int i=std::min((int)u,(int)ctl.size()-2); float t=u-i; Vec3 p0=ctl[i>0?i-1:0], p1=ctl[i], p2=ctl[i+1], p3=ctl[i+2<(int)ctl.size()?i+2:i+1];
      float t2=t*t,t3=t2*t; auto cr=[&](float a,float bb,float cc,float d){ return .5f*((2*bb)+(-a+cc)*t+(2*a-5*bb+4*cc-d)*t2+(-a+3*bb-3*cc+d)*t3); };
      Body::RS r; r.x=cr(p0.x,p1.x,p2.x,p3.x); r.z=cr(p0.z,p1.z,p2.z,p3.z); r.y=centre.y; sm.push_back(r); }
    if(c.followTerrain&&terrain_){ float run=1e30f; for(auto& r:sm){ float gy; float y=centre.y; if(terrain_->sampleAny(r.x,r.z,gy)) y=gy+c.riverDepth; run=std::min(run,y); r.y=run; }   // never uphill: the water runs down the slope
      for(int it=0;it<2;it++) for(size_t i=1;i+1<sm.size();i++) sm[i].y=std::min(sm[i].y,(sm[i-1].y+sm[i].y+sm[i+1].y)/3.f+1e-4f); }
    for(size_t i=0;i<sm.size();i++){ const Body::RS& a=sm[i>0?i-1:0]; const Body::RS& d=sm[i+1<sm.size()?i+1:i]; float dx=d.x-a.x, dz=d.z-a.z, l=std::sqrt(dx*dx+dz*dz); if(l>1e-6f){ dx/=l; dz/=l; } else { dx=1; dz=0; } sm[i].fx=dx*c.flowSpeed; sm[i].fz=dz*c.flowSpeed; }
    b.rs=sm; b.along=(int)sm.size(); const size_t V=(size_t)b.along*M; b.rx.resize(V); b.rz.resize(V); b.rl.resize(V); b.rfx.resize(V); b.rfz.resize(V); float minx=1e30f,minz=1e30f,maxx=-1e30f,maxz=-1e30f;
    for(int j=0;j<b.along;j++){ const Body::RS& r=sm[j]; float fl=std::sqrt(r.fx*r.fx+r.fz*r.fz); float nx=0,nz=1; if(fl>1e-6f){ nx=-r.fz/fl; nz=r.fx/fl; } else { const Body::RS& a=sm[j>0?j-1:0]; const Body::RS& d=sm[j+1<b.along?j+1:j]; float dx=d.x-a.x,dz=d.z-a.z,l=std::sqrt(dx*dx+dz*dz); if(l>1e-6f){ nx=-dz/l; nz=dx/l; } }
      for(int i=0;i<M;i++){ float t=((float)i/(M-1))*2.f-1.f; size_t k=(size_t)j*M+i; b.rx[k]=r.x+nx*t*b.hw; b.rz[k]=r.z+nz*t*b.hw; b.rl[k]=r.y; b.rfx[k]=r.fx; b.rfz[k]=r.fz; minx=std::min(minx,b.rx[k]); maxx=std::max(maxx,b.rx[k]); minz=std::min(minz,b.rz[k]); maxz=std::max(maxz,b.rz[k]); } }
    b.bx0=minx; b.bz0=minz; b.bsx=std::max(1.f,maxx-minx); b.bsz=std::max(1.f,maxz-minz); m.vertices.resize(V);
    for(size_t k=0;k<V;k++){ Vertex& v=m.vertices[k]; v=Vertex{}; v.px=b.rx[k]; v.py=b.rl[k]; v.pz=b.rz[k]; v.ny=1; v.u=(b.rx[k]-b.bx0)/b.bsx; v.v=(b.rz[k]-b.bz0)/b.bsz; v.tx=b.rfx[k]; v.tz=b.rfz[k]; v.tw=1; }
    for(int j=0;j+1<b.along;j++) for(int i=0;i+1<M;i++){ uint32_t a=j*M+i, bq=a+1, cq=a+M, d=cq+1; m.indices.insert(m.indices.end(),{a,cq,bq,bq,cq,d}); }
    b.level=sm.empty()?centre.y:sm.front().y; }
  else {
    m.vertices.resize((size_t)(N+1)*(N+1)); b.bx0=centre.x-c.sizeX*.5f; b.bz0=centre.z-c.sizeZ*.5f; b.bsx=c.sizeX; b.bsz=c.sizeZ;
    const float x0=centre.x-c.sizeX*.5f, z0=centre.z-c.sizeZ*.5f;
    for(int j=0;j<=N;j++) for(int i=0;i<=N;i++){ Vertex& v=m.vertices[(size_t)j*(N+1)+i]; v=Vertex{}; v.px=x0+c.sizeX*i/N; v.py=centre.y; v.pz=z0+c.sizeZ*j/N; v.ny=1; v.u=(float)i/N; v.v=(float)j/N; v.tx=0; v.tw=1; }
    for(int j=0;j<N;j++) for(int i=0;i<N;i++){ uint32_t a=j*(N+1)+i, bq=a+1, cq=a+(N+1), d=cq+1; m.indices.insert(m.indices.end(),{a,cq,bq,bq,cq,d}); } }
  m.computeBounds(); b.mesh=R.uploadMesh(m); b.verts=m.vertices; b.dyn=R.createDynamicMesh(m.vertices.size()); b.ent=w_.scene().create("water_"+std::to_string(id));
  b.mat=R.materials().createMaterial("Water_"+std::to_string(id),BlendMode::Translucent,true,kSwitchWater);
  Drawable d; d.mesh=b.mesh; d.entity=b.ent; d.material=b.mat; d.castShadows=c.castShadows; d.dyn=b.dyn; R.add(d); b.built=true; b.applied=c; stats_.rebuilds++; b.haveTime=false; }
void WaterSystem::fillVertices(Body& b,const WaterC& c,double t){
  const int N=b.N; const float x0=b.centre.x-c.sizeX*.5f, z0=b.centre.z-c.sizeZ*.5f; AABB bb; bb.min={1e30f,1e30f,1e30f}; bb.max={-1e30f,-1e30f,-1e30f};
  for(size_t k=0;k<b.verts.size();k++){ Vertex& v=b.verts[k]; float rx,rz,lv; if(b.river){ rx=b.rx[k]; rz=b.rz[k]; lv=b.rl[k]; } else { int j=(int)(k/(size_t)(N+1)), i=(int)(k%(size_t)(N+1)); rx=x0+c.sizeX*i/N; rz=z0+c.sizeZ*j/N; lv=b.centre.y; }
    Vec3 d,n; b.waves.eval(rx,rz,t,d,&n); v.px=rx+d.x; v.py=lv+d.y; v.pz=rz+d.z; v.nx=n.x; v.ny=n.y; v.nz=n.z; v.tx=b.river?b.rfx[k]:0.f; v.ty=0; v.tz=b.river?b.rfz[k]:0.f; v.tw=1;
    bb.min={std::min(bb.min.x,v.px),std::min(bb.min.y,v.py),std::min(bb.min.z,v.pz)}; bb.max={std::max(bb.max.x,v.px),std::max(bb.max.y,v.py),std::max(bb.max.z,v.pz)}; }
  b.bounds=bb; b.simTime=t; b.haveTime=true; }
void WaterSystem::bake(ObjectId id,Body& b,const WaterC& c,Vec3 centre){
  Renderer& R=w_.renderer(); const int N=c.bakeResolution; Image im; im.width=im.height=(uint32_t)N; im.pixels.resize((size_t)N*N*4); terrain::GroundSampler gs; if(terrain_) gs=terrain_->sampler();
  const float x0=b.bx0, z0=b.bz0, sx=b.bsx, sz=b.bsz;
  for(int j=0;j<N;j++) for(int i=0;i<N;i++){
    float x=x0+(i+.5f)/N*sx, z=z0+(j+.5f)/N*sz, gy; float depth=c.depthFade*2.f; float lvl=centre.y; float edge=1.f; if(b.river){ float d; b.riverNear(x,z,lvl,d); edge=1.f-sm(.72f,1.f,d/b.hw); if(d>b.hw*1.001f) edge=0.f; }
    if(!gs.empty()&&gs.sample(x,z,gy)) depth=lvl-gy;
    float r=0,g=0,bl=0,a=0;
    if(depth>0){ float t=sm(0.f,c.depthFade,depth); r=c.shallowColor.x+(c.deepColor.x-c.shallowColor.x)*t; g=c.shallowColor.y+(c.deepColor.y-c.shallowColor.y)*t; bl=c.shallowColor.z+(c.deepColor.z-c.shallowColor.z)*t; a=c.shallowOpacity+(c.deepOpacity-c.shallowOpacity)*t;
      if(c.foamWidth>0&&c.foamAmount>0){ float f=(1.f-sm(0.f,c.foamWidth,depth))*c.foamAmount; f*=.55f+.45f*vn(x*.8f,z*.8f); f=sm(.12f,.6f,f); r+=(c.foamColor.x-r)*f; g+=(c.foamColor.y-g)*f; bl+=(c.foamColor.z-bl)*f; a=std::max(a,f*.95f); } }
    a*=edge; uint8_t* q=&im.pixels[((size_t)j*N+i)*4]; q[0]=b8(r); q[1]=b8(g); q[2]=b8(bl); q[3]=b8(a); }
  TextureId nt=R.textures().create("water/"+std::to_string(id)+"/"+std::to_string(stats_.bakes)+"#"+std::to_string(b.bakeTver),im,TextureUsage::BaseColor);
  if(b.mat.valid()&&nt.valid()){ R.materials().setTexture(b.mat,TextureSlot::BaseColor,nt); R.materials().setColor(b.mat,"BaseColor",1.f,1.f,1.f); R.materials().setScalar(b.mat,"Opacity",1.f); R.materials().setScalar(b.mat,"Roughness",c.roughness); R.materials().setScalar(b.mat,"Specular",c.specular); }
  if(b.tex.valid()) R.textures().release(b.tex); b.tex=nt; b.baked=true; b.bakeC=c; b.bakeCentre=centre; gc_=true; stats_.bakes++; }

void WaterSystem::ripple(Vec3 pos,float amp){
  if(!std::isfinite(pos.x)||!std::isfinite(pos.z)||!(amp>.001f)) return; amp=std::min(amp,2.f); Rip* slot=&rip_[0];
  for(Rip& r:rip_){ if(r.amp<=.001f){ slot=&r; break; } if(r.amp*std::exp(-r.age*.8f)<slot->amp*std::exp(-slot->age*.8f)) slot=&r; }
  *slot=Rip{pos.x,pos.z,0.f,amp}; }
void WaterSystem::actor(ObjectId id,Vec3 base,Vec3 vel,float dt){
  if(!std::isfinite(base.x)||!std::isfinite(base.y)||!std::isfinite(base.z)||!(dt>0.f)) return;
  ActorState& a=actors_[id]; float y; const bool over=surfaceAny(base.x,base.z,y); const bool in=over&&base.y<y; const float hs=std::sqrt(vel.x*vel.x+vel.z*vel.z);
  const Vec3 at{base.x,over?y:base.y,base.z};
  if(in&&!a.in){ bubbles_.push_back(Splash{Vec3{at.x,at.y-.5f,at.z},.8f}); const float s=std::max(.2f,std::min(1.5f,(std::max(0.f,-vel.y)+hs*.5f)/6.f+.2f)); ripple(at,s*1.3f); splashes_.push_back(Splash{at,s}); a.wade=0.f; }
  else if(!in&&a.in){ ripple(at,.35f); }
  else if(in&&hs>.4f){ a.wade-=dt; if(a.wade<=0.f){ a.wade=.2f; ripple(at,.18f+.12f*std::min(1.f,hs/4.f)); if(hs>2.5f) splashes_.push_back(Splash{at,.2f}); } }
  if(in&&y-base.y>1.2f&&(hs>.3f||std::fabs(vel.y)>.5f)){ a.bub-=dt; if(a.bub<=0.f){ a.bub=.45f; bubbles_.push_back(Splash{Vec3{base.x,base.y+.4f,base.z},.35f}); } }
  a.in=in; }
void WaterSystem::update(const Camera& cam,double time){
  { const float dt=lastTime_<0?0.f:(float)std::max(0.0,std::min(.25,time-lastTime_)); lastTime_=time; for(Rip& r:rip_){ if(r.amp<=.001f) continue; r.age+=dt; if(r.age>6.f||r.amp*std::exp(-r.age*.8f)<.01f) r=Rip{}; } }
  auto t0=std::chrono::steady_clock::now(); stats_.bodies=stats_.animated=stats_.frozen=stats_.vertices=stats_.bakes=stats_.rebuilds=0; Renderer& R=w_.renderer();
  for(auto it=bodies_.begin();it!=bodies_.end();){ const Object* o=w_.find(it->first); if(!o||!o->water){ unload(it->second); it=bodies_.erase(it); } else ++it; }
  w_.refreshTransforms(); const uint64_t tver=terrain_?terrain_->versionSum():0;
  for(ObjectId id:w_.allIds()){
    Object* o=w_.find(id); if(!o||!o->water) continue; const WaterC c=*o->water; Body& b=bodies_[id]; stats_.bodies++; const Vec3 centre=w_.worldTransform(id).position; const bool vis=w_.effectiveVisible(id);
    // topology / draw settings change -> rebuild (sizes, grid, shadows, centre)
    if(b.built&&(b.applied.shape!=c.shape||b.applied.path!=c.path||b.applied.riverWidth!=c.riverWidth||b.applied.riverDepth!=c.riverDepth||b.applied.flowSpeed!=c.flowSpeed||b.applied.followTerrain!=c.followTerrain||(b.river&&c.followTerrain&&tver!=b.builtTver)||b.applied.sizeX!=c.sizeX||b.applied.sizeZ!=c.sizeZ||b.applied.gridCells!=c.gridCells||b.applied.castShadows!=c.castShadows||b.centre.x!=centre.x||b.centre.y!=centre.y||b.centre.z!=centre.z)){ unload(b); }
    if(!b.built){ build(id,b,c,centre); }
    b.applied=c; b.waves=WaveSet::from(c);
    // bake (debounced after the first one)
    const bool bakeChanged=!b.baked||tver!=b.bakeTver||b.bakeC.sizeX!=c.sizeX||b.bakeC.sizeZ!=c.sizeZ||b.bakeC.bakeResolution!=c.bakeResolution||b.bakeC.depthFade!=c.depthFade||b.bakeC.shallowOpacity!=c.shallowOpacity||b.bakeC.deepOpacity!=c.deepOpacity||b.bakeC.foamWidth!=c.foamWidth||b.bakeC.foamAmount!=c.foamAmount||
      b.bakeC.shallowColor.x!=c.shallowColor.x||b.bakeC.shallowColor.y!=c.shallowColor.y||b.bakeC.shallowColor.z!=c.shallowColor.z||b.bakeC.deepColor.x!=c.deepColor.x||b.bakeC.deepColor.y!=c.deepColor.y||b.bakeC.deepColor.z!=c.deepColor.z||b.bakeC.foamColor.x!=c.foamColor.x||b.bakeC.foamColor.y!=c.foamColor.y||b.bakeC.foamColor.z!=c.foamColor.z||b.bakeC.roughness!=c.roughness||b.bakeC.specular!=c.specular||b.bakeCentre.x!=centre.x||b.bakeCentre.y!=centre.y||b.bakeCentre.z!=centre.z;
    if(bakeChanged){ if(!b.baked){ b.bakeTver=tver; bake(id,b,c,centre); b.pendingSet=false; } else { if(!b.pendingSet){ b.pendingSet=true; b.pendingSince=time; } if(time-b.pendingSince>=.3){ b.bakeTver=tver; bake(id,b,c,centre); b.pendingSet=false; } } } else b.pendingSet=false;
    // wave animation (frozen beyond animDistance / when disabled)
    const float dx=std::max(std::max(b.bx0-cam.position.x,0.f),cam.position.x-(b.bx0+b.bsx)), dz=std::max(std::max(b.bz0-cam.position.z,0.f),cam.position.z-(b.bz0+b.bsz)); const float dist=std::sqrt(dx*dx+dz*dz);
    const bool anim=c.animate&&dist<=c.animDistance*std::max(.05f,distanceScale); const bool first=!b.haveTime;
    if(anim||first){ fillVertices(b,c,c.animate?time:0.0); R.updateDynamicMesh(b.dyn,b.verts.data(),b.verts.size()); stats_.animated+=anim?1:0; } else stats_.frozen++;
    if(!anim&&!first&&b.frozen==false){ b.frozen=true; } if(anim) b.frozen=false;
    stats_.vertices+=b.verts.size();
    R.forEachDrawable([&](Drawable& d){ if(d.entity.index==b.ent.index&&d.entity.gen==b.ent.gen){ d.visible=vis; d.mesh.bounds=b.bounds; if(b.mat.valid()) d.material=b.mat; } }); }
  { WaterRenderSettings& W=R.settings.water; bool any=false; float lvl=0.f;
    for(auto& kv:bodies_){ const Object* o=w_.find(kv.first); if(o&&o->water&&kv.second.built&&w_.effectiveVisible(kv.first)){ any=true; lvl=kv.second.level; break; } }
    const int q=(int)R.settings.quality; W.planarReflection=any&&reflections&&q>=(int)QualityLevel::Medium; W.refraction=any&&refraction&&q>=(int)QualityLevel::High; W.reflectionHeight=lvl; W.reflectionScale=reflectionScale;
    W.caustics=any&&caustics&&q>=(int)QualityLevel::Medium; W.causticLevel=lvl;
    for(int i=0;i<8;i++){ W.ripples[i][0]=rip_[i].x; W.ripples[i][1]=rip_[i].z; W.ripples[i][2]=rip_[i].age; W.ripples[i][3]=any?rip_[i].amp:0.f; } }
  { // camera under a body: dense blue-green fog (the previous fog settings come back when it surfaces)
    float sy; ObjectId which=0; bool under=underwaterFx&&surfaceAny(cam.position.x,cam.position.z,sy,&which)&&cam.position.y<sy-.03f; FogSettings& fg=R.settings.fog;
    if(under){ if(!fogSaved_){ fogSaved_v=fg; fogSaved_=true; } const Object* wo=w_.find(which); Vec3 c{.05f,.28f,.34f}; if(wo&&wo->water){ const WaterC& wc=*wo->water; c=(wc.shallowColor+wc.deepColor)*.5f*.55f; }
      const float depth=sy-cam.position.y; fg.enabled=true; fg.tintFromSky=false; fg.color=c; fg.density=std::min(.3f,.07f+depth*.012f); fg.heightFalloff=0.f; fg.heightOffset=0.f; fg.startDistance=0.f; fg.maxOpacity=.97f; }
    else if(fogSaved_){ fg=fogSaved_v; fogSaved_=false; }
    camUnder_=under; }
  if(gc_){ R.textures().collectGarbage(); gc_=false; }
  stats_.updateMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t0).count(); }

bool WaterSystem::surfaceHeight(ObjectId id,float wx,float wz,float& y)const{
  auto it=bodies_.find(id); if(it==bodies_.end()||!it->second.built||!std::isfinite(wx)||!std::isfinite(wz)) return false; const Body& b=it->second; const WaterC& c=b.applied; float rest;
  if(b.river){ if(!b.riverAt(wx,wz,rest)) return false; }
  else { if(wx<b.centre.x-c.sizeX*.5f||wx>b.centre.x+c.sizeX*.5f||wz<b.centre.z-c.sizeZ*.5f||wz>b.centre.z+c.sizeZ*.5f) return false; rest=b.level; }
  if(terrain_){ float gy; if(terrain_->sampleAny(wx,wz,gy)&&gy>rest) return false; }              // no water on dry land: lakes filled into a basin / rivers only exist where the ground is below the surface
  y=rest+b.waves.height(wx,wz,b.simTime); return true; }
bool WaterSystem::surfaceAny(float wx,float wz,float& y,ObjectId* which)const{ bool any=false; float best=-1e30f; for(auto& kv:bodies_){ float h; if(surfaceHeight(kv.first,wx,wz,h)&&h>best){ best=h; any=true; if(which) *which=kv.first; } } if(any) y=best; return any; }
float WaterSystem::depthAt(float wx,float wy,float wz)const{ float y; if(!std::isfinite(wy)||!surfaceAny(wx,wz,y)) return 0.f; return y>wy?y-wy:0.f; }
bool WaterSystem::terrainDepth(ObjectId id,float wx,float wz,float& d)const{ auto it=bodies_.find(id); if(it==bodies_.end()||!terrain_) return false; const Body& b=it->second; float gy; if(!terrain_->sampleAny(wx,wz,gy)) return false; d=b.level-gy; return true; }
}
