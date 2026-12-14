#include "assets/Model.h"
#include "assets/GltfImporter.h"
#include <cstdio>
#include <cmath>
#include <cstring>
using namespace nx;
int main(int argc,char**argv){ int bad=0;
  for(int i=1;i<argc;i++){ ModelData m; std::string e; bool ok=importModel(argv[i],m,&e); size_t tris=0, verts=0; bool fin=true, tang=true;
    for(auto&mesh:m.meshes) for(auto&p:mesh.primitives){ tris+=p.mesh.indices.size()/3; verts+=p.mesh.vertices.size(); for(uint32_t ix:p.mesh.indices) if(ix>=p.mesh.vertices.size()) fin=false; for(auto&v:p.mesh.vertices){ if(!std::isfinite(v.px)||!std::isfinite(v.nx)||!std::isfinite(v.tx)) fin=false; } }
    int imgsFail=0; for(auto&im:m.images){ bool exists=!im.path.empty(); if(exists){ FILE*f=fopen(im.path.c_str(),"rb"); if(!f) imgsFail++; else fclose(f);} } if(imgsFail){ std::printf("  MISSING IMAGE FILES %d\n",imgsFail); fin=false; }
    std::printf("%-60s ok=%d tris=%zu verts=%zu mats=%zu images=%zu nodes=%zu skins=%zu bounds=(%.2f %.2f %.2f)-(%.2f %.2f %.2f) warn=%zu%s%s\n",argv[i]+strlen(argv[i])-(strlen(argv[i])>42?42:strlen(argv[i])),ok,tris,verts,m.materials.size(),m.images.size(),m.nodes.size(),m.skins.size(),m.bounds.min.x,m.bounds.min.y,m.bounds.min.z,m.bounds.max.x,m.bounds.max.y,m.bounds.max.z,m.warnings.size(),fin?"":" BADGEOM",ok?"":(" ERR "+e).c_str());
    for(auto&w:m.warnings) std::printf("    warn: %s\n",w.c_str()); if(!ok||!fin) bad++; }
  return bad; }
