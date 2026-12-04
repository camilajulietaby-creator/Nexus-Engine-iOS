#include "modeling/EditMesh.h"
#include <cstdio>
#include <cmath>
using namespace nx; using namespace nx::modeling;
static int fails=0;
#define CHECK(c) do{ if(!(c)){ std::printf("FAIL %s:%d %s\n",__FILE__,__LINE__,#c); fails++; } }while(0)
static bool near(float a,float b,float e=1e-3f){ return std::fabs(a-b)<=e; }
int main(){
  { EditMesh b=EditMesh::box(1,1,1); auto s=b.stats(); CHECK(s.verts==8&&s.faces==6&&s.edges==12&&s.euler==2&&s.closed); CHECK(near(b.volume(),1.f));
    for(int f=0;f<6;f++) CHECK(dot(b.faceNormal(f),b.faceCenter(f))>0); }
  { EditMesh p=EditMesh::plane(2,2,3,3); CHECK(p.faces.size()==9); CHECK(near(p.faceNormal(0).y,1.f)); auto s=p.stats(); CHECK(s.euler==1&&s.boundaryEdges==12); }
  { EditMesh c=EditMesh::cylinder(1,2,12); auto s=c.stats(); CHECK(s.closed&&s.euler==2); CHECK(c.volume()>0); }
  { EditMesh b=EditMesh::box(1,1,1); int top=-1; for(int f=0;f<6;f++) if(b.faceNormal(f).y>.9f) top=f;
    auto r=b.extrudeFaces({top},1.f); CHECK(r.size()==1); auto s=b.stats(); CHECK(s.closed&&s.euler==2&&s.faces==10); CHECK(near(b.volume(),2.f)); CHECK(near(b.bounds().max.y,1.5f)); }
  { EditMesh b=EditMesh::box(1,1,1); int top=-1; for(int f=0;f<6;f++) if(b.faceNormal(f).y>.9f) top=f;
    auto in=b.insetFaces({top},.2f); CHECK(in.size()==1); CHECK(near(b.faceArea(in[0]),.36f)); CHECK(b.stats().closed); CHECK(near(b.volume(),1.f)); }
  { EditMesh b=EditMesh::box(1,1,1); b.deleteFaces({0}); auto s=b.stats(); CHECK(s.boundaryEdges==4&&!s.closed&&s.faces==5); }
  { EditMesh b=EditMesh::box(1,1,1); b.translate({0,1,2,3,4,5,6,7},{3,0,0}); EditMesh m=b; m.mirror(0,true); CHECK(m.faces.size()==12); CHECK(m.volume()>1.99f); }
  { EditMesh b=EditMesh::box(1,1,1); b.translate({0,1,2,3,4,5,6,7},{.5f,0,0}); for(int f=0;f<6;f++) if(b.faceNormal(f).x<-.9f){ b.deleteFaces({f}); break; } b.mirror(0,true); auto s=b.stats(); CHECK(s.closed); CHECK(near(b.volume(),2.f)); }
  { EditMesh c=EditMesh::cylinder(1,2,10); MeshData m=c.toMeshData(false); float a=0; for(size_t i=0;i+2<m.indices.size();i+=3){ Vec3 p[3]; for(int k=0;k<3;k++){ auto& v=m.vertices[m.indices[i+k]]; p[k]={v.px,v.py,v.pz}; } a+=length(cross(p[1]-p[0],p[2]-p[0]))*.5f; }
    float ex=0; for(int f=0;f<(int)c.faces.size();f++) ex+=c.faceArea(f); CHECK(near(a,ex,1e-2f)); CHECK(m.indices.size()==3*(10*2+8*2)); }
  { EditMesh e=EditMesh::fromMeshData(MeshData::makeCube(1.f)); CHECK(e.stats().verts==8); CHECK(e.stats().closed); }
  { EditMesh b=EditMesh::box(1,1,1); int top=-1; for(int f=0;f<6;f++) if(b.faceNormal(f).y>.9f) top=f; float a0=b.faceArea(top);
    auto r=b.subdivideFaces({top}); CHECK(r.size()==4); float a=0; for(int f:r) a+=b.faceArea(f); CHECK(near(a,a0)); CHECK(near(b.volume(),1.f)); auto s=b.stats(); CHECK(s.closed&&s.euler==2); }
  { EditMesh b=EditMesh::box(1,1,1); b.array(3,{0,1,0}); CHECK(b.faces.size()==18); CHECK(near(b.volume(),3.f)); CHECK(near(b.bounds().max.y,2.5f)); }
  { EditMesh b=EditMesh::building(12,10,4,3.5f,3.4f); auto st=b.stats(); CHECK(st.closed&&st.euler==2); CHECK(b.volume()>0.f); CHECK(b.bounds().max.y>13.9f&&b.bounds().max.y<14.1f);
    CHECK(b.materialsUsed().count(0)&&b.materialsUsed().count(1)&&b.materialsUsed().count(2)&&b.materialsUsed().count(3)); CHECK(b.volume()<12*10*14.f&&b.volume()>12*10*14.f*.9f);   // recessed windows: slightly less than the full box
    for(int f=0;f<(int)b.faces.size();f++) CHECK(dot(b.faceNormal(f),b.faceCenter(f)-Vec3{0,7,0})>-1e-3f||b.faces[f].material==1||b.faces[f].material==2||b.faces[f].material==0); }
  { EditMesh s=EditMesh::slab(45,45,.3f); CHECK(near(s.bounds().max.y,0.f)&&near(s.bounds().min.y,-.3f)&&s.stats().closed); EditMesh b=EditMesh::box(1,1,1); b.setMaterial({0,1},5); CHECK(b.materialsUsed().size()==2); MeshData one=b.toMeshData(false,5); CHECK(one.indices.size()==12); }
  if(fails){ std::printf("%d failures\n",fails); return 1; } std::printf("modeling_tests OK\n"); return 0; }
