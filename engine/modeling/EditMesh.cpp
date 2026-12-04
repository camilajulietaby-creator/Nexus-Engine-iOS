#include "EditMesh.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <unordered_map>
namespace nx::modeling {
namespace {
using Edge=std::pair<int,int>;
Edge ek(int a,int b){ return a<b?Edge{a,b}:Edge{b,a}; }
Face quadFace(int a,int b,int c,int d,float l1,float l2){ Face f; f.v={a,b,c,d}; f.uv={{0,0},{l1,0},{l1,l2},{0,l2}}; return f; }
// ear clipping on the polygon's own plane (works for concave faces); returns corner index triples
std::vector<std::array<int,3>> triangulate(const std::vector<Vec3>& P,const std::vector<int>& loop,Vec3 N){
  const int n=(int)loop.size(); std::vector<std::array<int,3>> out; if(n<3) return out; if(n==3){ out.push_back({0,1,2}); return out; }
  std::vector<int> idx(n); for(int i=0;i<n;i++) idx[i]=i; int guard=0;
  auto inside=[&](Vec3 p,Vec3 a,Vec3 b,Vec3 c){ return dot(cross(b-a,p-a),N)>=-1e-9f&&dot(cross(c-b,p-b),N)>=-1e-9f&&dot(cross(a-c,p-c),N)>=-1e-9f; };
  while((int)idx.size()>3&&guard++<n*n){
    bool clipped=false; const int m=(int)idx.size();
    for(int i=0;i<m;i++){ int ia=idx[(i+m-1)%m], ib=idx[i], ic=idx[(i+1)%m]; Vec3 a=P[loop[ia]], b=P[loop[ib]], c=P[loop[ic]];
      if(dot(cross(b-a,c-b),N)<=1e-12f) continue;                                           // reflex or flat corner: not an ear
      bool ear=true; for(int k=0;k<m&&ear;k++){ int ik=idx[k]; if(ik==ia||ik==ib||ik==ic) continue; if(inside(P[loop[ik]],a,b,c)) ear=false; }
      if(!ear) continue; out.push_back({ia,ib,ic}); idx.erase(idx.begin()+i); clipped=true; break; }
    if(!clipped){ out.push_back({idx[0],idx[1],idx[2]}); idx.erase(idx.begin()+1); }          // degenerate input: still make progress
  }
  if(idx.size()==3) out.push_back({idx[0],idx[1],idx[2]}); return out;
}
}

// ---------------------------------------------------------------- primitives
EditMesh EditMesh::box(float w,float h,float d){
  EditMesh m; const float x=w*.5f,y=h*.5f,z=d*.5f;
  for(int i=0;i<8;i++) m.verts.push_back({(i&1)?x:-x,(i&2)?y:-y,(i&4)?z:-z});                 // bit0 = +x, bit1 = +y, bit2 = +z
  auto V=[](int sx,int sy,int sz){ return (sx>0?1:0)|(sy>0?2:0)|(sz>0?4:0); };
  m.faces.push_back(quadFace(V(-1,-1,1),V(1,-1,1),V(1,1,1),V(-1,1,1),w,h));       // +z
  m.faces.push_back(quadFace(V(1,-1,-1),V(-1,-1,-1),V(-1,1,-1),V(1,1,-1),w,h));   // -z
  m.faces.push_back(quadFace(V(1,-1,1),V(1,-1,-1),V(1,1,-1),V(1,1,1),d,h));       // +x
  m.faces.push_back(quadFace(V(-1,-1,-1),V(-1,-1,1),V(-1,1,1),V(-1,1,-1),d,h));   // -x
  m.faces.push_back(quadFace(V(-1,1,1),V(1,1,1),V(1,1,-1),V(-1,1,-1),w,d));       // +y
  m.faces.push_back(quadFace(V(-1,-1,-1),V(1,-1,-1),V(1,-1,1),V(-1,-1,1),w,d));   // -y
  return m; }
EditMesh EditMesh::plane(float w,float d,int nx,int nz){
  EditMesh m; nx=std::max(1,nx); nz=std::max(1,nz);
  for(int j=0;j<=nz;j++) for(int i=0;i<=nx;i++) m.verts.push_back({-w*.5f+w*i/nx,0.f,-d*.5f+d*j/nz});
  auto id=[&](int i,int j){ return j*(nx+1)+i; };
  for(int j=0;j<nz;j++) for(int i=0;i<nx;i++){ Face f; f.v={id(i,j+1),id(i+1,j+1),id(i+1,j),id(i,j)}; const float u0=w*i/nx,u1=w*(i+1)/nx,v0=d*j/nz,v1=d*(j+1)/nz; f.uv={{u0,v1},{u1,v1},{u1,v0},{u0,v0}}; m.faces.push_back(f); }
  return m; }
EditMesh EditMesh::cylinder(float r,float h,int n){
  EditMesh m; n=std::max(3,n); const float k=2.f*3.14159265f/n;
  for(int i=0;i<n;i++) m.verts.push_back({r*std::cos(k*i),-h*.5f,r*std::sin(k*i)});          // bottom ring 0..n-1
  for(int i=0;i<n;i++) m.verts.push_back({r*std::cos(k*i), h*.5f,r*std::sin(k*i)});          // top ring n..2n-1
  const float seg=2.f*r*std::sin(k*.5f);
  for(int i=0;i<n;i++){ int j=(i+1)%n; m.faces.push_back(quadFace(j,i,n+i,n+j,seg,h)); }
  Face top,bot; for(int i=0;i<n;i++){ bot.v.push_back(i); bot.uv.push_back({r*std::cos(k*i),r*std::sin(k*i)}); top.v.push_back(n+(n-1-i)); top.uv.push_back({r*std::cos(k*(n-1-i)),r*std::sin(k*(n-1-i))}); }
  m.faces.push_back(bot); m.faces.push_back(top); return m; }

void EditMesh::setMaterial(const std::set<int>& sel,int mat){ for(int f:sel) if(f>=0&&f<(int)faces.size()) faces[f].material=mat; }
std::set<int> EditMesh::materialsUsed() const { std::set<int> s; for(const Face& F:faces) s.insert(F.material); return s; }
EditMesh EditMesh::slab(float w,float d,float t){ EditMesh m=box(w,t,d); for(Vec3& v:m.verts) v.y-=t*.5f; return m; }
EditMesh EditMesh::building(float w,float d,int floors,float fh,float bay){
  EditMesh m; floors=std::max(1,floors); fh=std::max(2.2f,fh); bay=std::max(1.5f,bay); const float x0=-w*.5f,x1=w*.5f,z0=-d*.5f,z1=d*.5f,top=floors*fh;
  struct Sd{ Vec3 o,u,n; float L; }; const Sd sides[4]={{{x0,0,z1},{1,0,0},{0,0,1},w},{{x1,0,z1},{0,0,-1},{1,0,0},d},{{x1,0,z0},{-1,0,0},{0,0,-1},w},{{x0,0,z0},{0,0,1},{-1,0,0},d}};
  auto add=[&](const Sd& S,std::array<std::array<float,3>,4> c,int mat,bool metricUv=true){ Face f; f.material=mat; for(int i=0;i<4;i++){ f.v.push_back((int)m.verts.size()); m.verts.push_back(S.o+S.u*c[i][0]+Vec3{0,c[i][1],0}+S.n*c[i][2]); f.uv.push_back({c[i][0]*(metricUv?.25f:1.f),c[i][1]*(metricUv?.25f:1.f)}); } m.faces.push_back(f); };
  auto Q=[&](const Sd& S,float c0,float c1,float t0,float t1,float dd,int mat){ add(S,{{{c0,t0,dd},{c1,t0,dd},{c1,t1,dd},{c0,t1,dd}}},mat); };
  int sideNo=0;
  for(const Sd& S:sides){ sideNo++; const int nb=std::max(1,(int)std::lround(S.L/bay)); const float bw=S.L/nb; const float ww=std::min(bw-.5f,bw*.62f), rv=.25f;
    std::vector<float> br{0.f}; for(int i=0;i<nb;i++){ float c0=i*bw+(bw-ww)*.5f; br.push_back(c0); br.push_back(c0+ww); } br.push_back(S.L);       // column breakpoints shared by every band: no T-junctions
    std::vector<std::pair<float,float>> rows; for(int j=0;j<floors;j++){ const bool g=j==0; const float sill=g?.35f:fh*.27f, wh=g?fh*.62f:fh*.5f; rows.push_back({j*fh+sill,j*fh+sill+wh}); }
    std::vector<float> te{0.f}; for(auto& r:rows){ te.push_back(r.first); te.push_back(r.second); } te.push_back(top);
    for(size_t k=0;k+1<te.size();k+=2) if(te[k+1]-te[k]>1e-4f) for(size_t i=0;i+1<br.size();i++) Q(S,br[i],br[i+1],te[k],te[k+1],0,0);          // spandrels / base / parapet
    for(size_t r=0;r<rows.size();r++){ const float t0=rows[r].first, t1=rows[r].second;
      for(int i=0;i<=nb;i++){ float ca=br[(size_t)i*2], cb=br[(size_t)i*2+1]; if(cb-ca>1e-4f) Q(S,ca,cb,t0,t1,0,0); }                                                   // piers
      for(int i=0;i<nb;i++){ const float c0=br[(size_t)i*2+1], c1=br[(size_t)i*2+2]; uint32_t h=(uint32_t)(sideNo*7919+(int)r*104729+i*1299709); h^=h>>13; h*=0x5bd1e995u; h^=h>>15;
        const int gm=(r==0||(h%100)<38)?2:1;
        add(S,{{{c0,t0,0},{c0,t0,-rv},{c0,t1,-rv},{c0,t1,0}}},0); add(S,{{{c1,t0,-rv},{c1,t0,0},{c1,t1,0},{c1,t1,-rv}}},0);
        add(S,{{{c0,t0,0},{c1,t0,0},{c1,t0,-rv},{c0,t0,-rv}}},0); add(S,{{{c0,t1,-rv},{c1,t1,-rv},{c1,t1,0},{c0,t1,0}}},0);
        add(S,{{{c0,t0,-rv},{c1,t0,-rv},{c1,t1,-rv},{c0,t1,-rv}}},gm); } } }
  { std::vector<Vec3> ring; for(const Sd& S:sides){ const int nb=std::max(1,(int)std::lround(S.L/bay)); const float bw=S.L/nb, ww=std::min(bw-.5f,bw*.62f);
      std::vector<float> br{0.f}; for(int i=0;i<nb;i++){ float c0=i*bw+(bw-ww)*.5f; br.push_back(c0); br.push_back(c0+ww); } for(float c:br) ring.push_back(S.o+S.u*c); }         // same breakpoints as the walls: the roof / base edge matches them exactly
    for(int pass=0;pass<2;pass++){ Face f; f.material=3; const int n=(int)ring.size(); for(int i=0;i<n;i++){ Vec3 p=ring[pass==0?i:n-1-i]; p.y=pass==0?top:0.f; f.v.push_back((int)m.verts.size()); m.verts.push_back(p); f.uv.push_back({p.x*.25f,p.z*.25f}); } m.faces.push_back(f); } }
  m.mergeByDistance(1e-4f); return m; }

// ---------------------------------------------------------------- queries
Vec3 EditMesh::faceNormal(int f) const {                                                       // Newell: robust for n-gons
  const Face& F=faces[f]; Vec3 n{}; const int c=(int)F.v.size();
  for(int i=0;i<c;i++){ Vec3 a=verts[F.v[i]], b=verts[F.v[(i+1)%c]]; n.x+=(a.y-b.y)*(a.z+b.z); n.y+=(a.z-b.z)*(a.x+b.x); n.z+=(a.x-b.x)*(a.y+b.y); }
  return normalize(n); }
Vec3 EditMesh::faceCenter(int f) const { Vec3 s{}; for(int i:faces[f].v) s=s+verts[i]; return s*(1.f/std::max<size_t>(1,faces[f].v.size())); }
float EditMesh::faceArea(int f) const { const Face& F=faces[f]; Vec3 s{}; const int c=(int)F.v.size(); for(int i=1;i+1<c;i++) s=s+cross(verts[F.v[i]]-verts[F.v[0]],verts[F.v[i+1]]-verts[F.v[0]]); return length(s)*.5f; }
MeshStats EditMesh::stats() const {
  MeshStats s; std::map<Edge,int> use; std::set<int> used;
  for(const Face& F:faces){ const int c=(int)F.v.size(); for(int i=0;i<c;i++){ used.insert(F.v[i]); use[ek(F.v[i],F.v[(i+1)%c])]++; } }
  s.verts=(int)used.size(); s.faces=(int)faces.size(); s.edges=(int)use.size(); for(auto& kv:use){ if(kv.second==1) s.boundaryEdges++; else if(kv.second>2) s.nonManifoldEdges++; }
  s.euler=s.verts-s.edges+s.faces; s.closed=s.boundaryEdges==0&&s.nonManifoldEdges==0&&s.faces>0; return s; }
float EditMesh::volume() const {
  double v=0; for(const Face& F:faces){ const int c=(int)F.v.size(); for(int i=1;i+1<c;i++) v+=dot(verts[F.v[0]],cross(verts[F.v[i]],verts[F.v[i+1]])); } return (float)(v/6.0); }
AABB EditMesh::bounds() const { AABB b; if(verts.empty()) return b; b.min=b.max=verts[0]; for(Vec3 p:verts){ b.min={std::min(b.min.x,p.x),std::min(b.min.y,p.y),std::min(b.min.z,p.z)}; b.max={std::max(b.max.x,p.x),std::max(b.max.y,p.y),std::max(b.max.z,p.z)}; } return b; }
std::set<int> EditMesh::vertsOfFaces(const std::set<int>& sel) const { std::set<int> s; for(int f:sel) if(f>=0&&f<(int)faces.size()) for(int v:faces[f].v) s.insert(v); return s; }

// ---------------------------------------------------------------- editing
std::vector<int> EditMesh::extrudeFaces(const std::set<int>& sel,float dist){
  std::vector<int> out; if(sel.empty()) return out;
  std::set<std::pair<int,int>> directed; for(int f:sel){ const Face& F=faces[f]; const int c=(int)F.v.size(); for(int i=0;i<c;i++) directed.insert({F.v[i],F.v[(i+1)%c]}); }
  Vec3 dir{}; for(int f:sel) dir=dir+faceNormal(f)*faceArea(f); dir=normalize(dir); const Vec3 move=dir*dist;           // one translation for the whole region: the top keeps its shape
  std::map<int,int> dup; for(int v:vertsOfFaces(sel)){ dup[v]=(int)verts.size(); verts.push_back(verts[v]+move); }
  struct Side{ int a,b; UV ua,ub; }; std::vector<Side> sides;
  for(int f:sel){ Face& F=faces[f]; const int c=(int)F.v.size();
    for(int i=0;i<c;i++){ int a=F.v[i], b=F.v[(i+1)%c]; if(!directed.count({b,a})) sides.push_back({a,b,F.uv[i],F.uv[(i+1)%c]}); }   // boundary of the region (the reverse edge is not selected)
    for(int& v:F.v) v=dup[v]; out.push_back(f); }
  const float h=std::fabs(dist);
  for(const Side& s:sides){ Face q; q.v={s.a,s.b,dup[s.b],dup[s.a]}; const float l=length(verts[s.b]-verts[s.a]); q.uv={{0,0},{l,0},{l,h},{0,h}}; faces.push_back(q); }
  return out; }

std::vector<int> EditMesh::insetFaces(const std::set<int>& sel,float amount){
  std::vector<int> out; std::vector<Face> add;
  for(int f:sel){ if(f<0||f>=(int)faces.size()) continue; Face F=faces[f]; const int c=(int)F.v.size(); if(c<3) continue; const Vec3 N=faceNormal(f);
    float per=0; for(int i=0;i<c;i++) per+=length(verts[F.v[(i+1)%c]]-verts[F.v[i]]); const float lim=per>0?.999f*2.f*faceArea(f)/per:0.f; const float am=std::min(amount,lim); if(am<=0) continue;
    const Vec3 ctr=faceCenter(f); UV uc{}; for(const UV& u:F.uv){ uc.u+=u.u/c; uc.v+=u.v/c; }
    std::vector<int> inner(c); std::vector<UV> iuv(c);
    for(int i=0;i<c;i++){ Vec3 p=verts[F.v[(i+c-1)%c]], q=verts[F.v[i]], r=verts[F.v[(i+1)%c]];
      Vec3 n1=normalize(cross(N,normalize(q-p))), n2=normalize(cross(N,normalize(r-q))); Vec3 off=(n1+n2)*(am/std::max(1e-4f,1.f+dot(n1,n2)));
      inner[i]=(int)verts.size(); verts.push_back(q+off); const float t=std::min(1.f,length(off)/std::max(1e-6f,length(ctr-q))); iuv[i]={F.uv[i].u+(uc.u-F.uv[i].u)*t,F.uv[i].v+(uc.v-F.uv[i].v)*t}; }
    for(int i=0;i<c;i++){ int j=(i+1)%c; Face q; q.v={F.v[i],F.v[j],inner[j],inner[i]}; q.uv={F.uv[i],F.uv[j],iuv[j],iuv[i]}; q.material=F.material; add.push_back(q); }
    faces[f].v=inner; faces[f].uv=iuv; out.push_back(f); }
  for(Face& q:add) faces.push_back(q); return out; }

std::vector<int> EditMesh::subdivideFaces(const std::set<int>& sel){
  std::vector<int> out; std::map<Edge,int> mid; std::map<Edge,UV> midUv;
  auto midOf=[&](int a,int b)->int{ Edge k=ek(a,b); auto it=mid.find(k); if(it!=mid.end()) return it->second; int n=(int)verts.size(); verts.push_back((verts[a]+verts[b])*.5f); mid[k]=n; return n; };
  const int nOld=(int)faces.size(); std::vector<Face> add;
  for(int f:sel){ if(f<0||f>=nOld) continue; Face F=faces[f]; const int c=(int)F.v.size(); if(c<3) continue;
    Vec3 ctr=faceCenter(f); UV uc{}; for(const UV& u:F.uv){ uc.u+=u.u/c; uc.v+=u.v/c; } const int ci=(int)verts.size(); verts.push_back(ctr);
    std::vector<int> m(c); std::vector<UV> mu(c); for(int i=0;i<c;i++){ int j=(i+1)%c; m[i]=midOf(F.v[i],F.v[j]); mu[i]={(F.uv[i].u+F.uv[j].u)*.5f,(F.uv[i].v+F.uv[j].v)*.5f}; }
    for(int i=0;i<c;i++){ int p=(i+c-1)%c; Face q; q.material=F.material; q.v={F.v[i],m[i],ci,m[p]}; q.uv={F.uv[i],mu[i],uc,mu[p]}; add.push_back(q); } faces[f].v.clear(); }
  std::vector<Face> keep; for(Face& F:faces) if(!F.v.empty()) keep.push_back(std::move(F));
  faces=std::move(keep);
  for(Face& F:faces){ std::vector<int> nv; std::vector<UV> nu; const int c=(int)F.v.size();                       // neighbours: insert the midpoint into shared edges
    for(int i=0;i<c;i++){ int j=(i+1)%c; nv.push_back(F.v[i]); nu.push_back(F.uv[i]); auto it=mid.find(ek(F.v[i],F.v[j])); if(it!=mid.end()){ nv.push_back(it->second); nu.push_back({(F.uv[i].u+F.uv[j].u)*.5f,(F.uv[i].v+F.uv[j].v)*.5f}); } }
    F.v=nv; F.uv=nu; }
  for(Face& q:add){ out.push_back((int)faces.size()); faces.push_back(std::move(q)); }
  return out; }
void EditMesh::array(int count,Vec3 offset){ if(count<2) return; EditMesh base=*this; for(int i=1;i<count;i++) append(base,offset*(float)i); }
void EditMesh::compact(){
  std::vector<int> map(verts.size(),-1); std::vector<Vec3> nv; for(Face& F:faces) for(int& v:F.v){ if(map[v]<0){ map[v]=(int)nv.size(); nv.push_back(verts[v]); } v=map[v]; } verts=std::move(nv); }
void EditMesh::deleteFaces(const std::set<int>& sel){
  std::vector<Face> keep; for(int i=0;i<(int)faces.size();i++) if(!sel.count(i)) keep.push_back(std::move(faces[i])); faces=std::move(keep); compact(); }
void EditMesh::translate(const std::set<int>& s,Vec3 d){ for(int v:s) if(v>=0&&v<(int)verts.size()) verts[v]=verts[v]+d; }
void EditMesh::scale(const std::set<int>& s,Vec3 p,Vec3 k){ for(int v:s) if(v>=0&&v<(int)verts.size()){ Vec3 r=verts[v]-p; verts[v]=p+Vec3{r.x*k.x,r.y*k.y,r.z*k.z}; } }
void EditMesh::flipFaces(const std::set<int>& sel){ for(int f:sel) if(f>=0&&f<(int)faces.size()){ std::reverse(faces[f].v.begin(),faces[f].v.end()); std::reverse(faces[f].uv.begin(),faces[f].uv.end()); } }
void EditMesh::append(const EditMesh& o,Vec3 off){ const int base=(int)verts.size(); for(Vec3 p:o.verts) verts.push_back(p+off); for(Face F:o.faces){ for(int& v:F.v) v+=base; faces.push_back(std::move(F)); } }
void EditMesh::mirror(int axis,bool merge){
  EditMesh m=*this; for(Vec3& p:m.verts){ if(axis==0) p.x=-p.x; else if(axis==1) p.y=-p.y; else p.z=-p.z; }
  for(Face& F:m.faces){ std::reverse(F.v.begin(),F.v.end()); std::reverse(F.uv.begin(),F.uv.end()); }                       // mirroring flips the winding: restore outward faces
  append(m,{}); if(merge) mergeByDistance(1e-5f); }
int EditMesh::mergeByDistance(float eps){
  const int n=(int)verts.size(); std::vector<int> rep(n); for(int i=0;i<n;i++) rep[i]=i; int merged=0;
  struct Key{ int x,y,z; bool operator<(const Key& o)const{ return x!=o.x?x<o.x:(y!=o.y?y<o.y:z<o.z); } };
  std::map<Key,std::vector<int>> grid; const float inv=1.f/std::max(eps,1e-9f);
  for(int i=0;i<n;i++){ Key k{(int)std::floor(verts[i].x*inv),(int)std::floor(verts[i].y*inv),(int)std::floor(verts[i].z*inv)}; int found=-1;
    for(int dx=-1;dx<=1&&found<0;dx++) for(int dy=-1;dy<=1&&found<0;dy++) for(int dz=-1;dz<=1&&found<0;dz++){ auto it=grid.find({k.x+dx,k.y+dy,k.z+dz}); if(it==grid.end()) continue; for(int j:it->second) if(length(verts[j]-verts[i])<=eps){ found=j; break; } }
    if(found>=0){ rep[i]=found; merged++; } else grid[k].push_back(i); }
  std::vector<Face> keep;
  for(Face F:faces){ Face G; G.material=F.material; const int c=(int)F.v.size(); for(int i=0;i<c;i++){ int v=rep[F.v[i]]; if(!G.v.empty()&&G.v.back()==v) continue; G.v.push_back(v); G.uv.push_back(F.uv[i]); }
    while(G.v.size()>1&&G.v.front()==G.v.back()){ G.v.pop_back(); G.uv.pop_back(); }                                   // a corner collapsed onto its neighbour
    if(G.v.size()>=3) keep.push_back(std::move(G)); }
  faces=std::move(keep); compact(); return merged; }

// ---------------------------------------------------------------- conversion
EditMesh EditMesh::fromMeshData(const MeshData& m,float weld){
  EditMesh e; for(const Vertex& v:m.vertices) e.verts.push_back({v.px,v.py,v.pz});
  for(size_t i=0;i+2<m.indices.size();i+=3){ Face f; for(int k=0;k<3;k++){ const uint32_t ix=m.indices[i+k]; f.v.push_back((int)ix); f.uv.push_back({m.vertices[ix].u,m.vertices[ix].v}); } e.faces.push_back(std::move(f)); }
  e.mergeByDistance(weld); return e; }
MeshData EditMesh::toMeshData(bool smooth,int onlyMaterial) const {
  MeshData m; std::vector<Vec3> vn(verts.size());
  if(smooth) for(int f=0;f<(int)faces.size();f++){ Vec3 n=faceNormal(f)*faceArea(f); for(int v:faces[f].v) vn[v]=vn[v]+n; }
  for(int f=0;f<(int)faces.size();f++){ const Face& F=faces[f]; if(onlyMaterial>=0&&F.material!=onlyMaterial) continue; const Vec3 fn=faceNormal(f); const int base=(int)m.vertices.size();
    for(size_t i=0;i<F.v.size();i++){ Vertex v{}; const Vec3 p=verts[F.v[i]]; const Vec3 n=smooth?normalize(vn[F.v[i]]):fn; v.px=p.x; v.py=p.y; v.pz=p.z; v.nx=n.x; v.ny=n.y; v.nz=n.z; v.u=F.uv.size()>i?F.uv[i].u:0.f; v.v=F.uv.size()>i?F.uv[i].v:0.f; m.vertices.push_back(v); }
    for(const auto& t:triangulate(verts,F.v,fn)){ m.indices.push_back(base+t[0]); m.indices.push_back(base+t[1]); m.indices.push_back(base+t[2]); } }
  m.computeBounds(); m.computeTangents(); return m; }
}
