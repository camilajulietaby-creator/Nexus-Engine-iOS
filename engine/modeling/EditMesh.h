#pragma once
// Nexus Modeler, step 1: the mesh kernel. A polygon mesh (n-gons allowed) that models can be built and edited on, independent of rendering and of any UI:
//   primitives, extrude, inset, delete, move / scale, flip, mirror, merge-by-distance, append, validation, and conversion to / from the engine's triangle MeshData.
// Everything here is plain C++ and is tested on the host (tests/modeling_tests.cpp); the touch UI (selection, gizmos, undo) comes on top of it in later steps.
#include "../assets/Mesh.h"
#include <set>
#include <vector>
#include <cstdint>
namespace nx::modeling {
struct UV { float u=0,v=0; };
struct Face { std::vector<int> v; std::vector<UV> uv;   // one UV per corner (so seams are possible)
              int material=0; };
struct MeshStats { int verts=0, faces=0, edges=0, boundaryEdges=0, nonManifoldEdges=0, euler=0; bool closed=false; };
class EditMesh {
public:
  std::vector<Vec3> verts; std::vector<Face> faces;
  // ---- primitives (centered on the origin; faces wind counter-clockwise seen from outside)
  static EditMesh box(float w,float h,float d);
  static EditMesh plane(float w,float d,int nx=1,int nz=1);        // facing +Y
  static EditMesh cylinder(float radius,float height,int segments);  // caps are n-gons
  // Parametric building: `floors` floors of `floorHeight`, bays of ~`bay` metres, recessed windows (wall 0, glass 1 / lit glass 2 chosen from a hash), flat roof and base (3). Closed, water-tight.
  static EditMesh building(float width,float depth,int floors,float floorHeight=3.5f,float bay=3.4f);
  static EditMesh slab(float width,float depth,float thickness);                          // flat slab, top face at y = 0 (platforms, streets)
  void setMaterial(const std::set<int>& faces,int material);
  std::set<int> materialsUsed() const;
  // ---- queries
  Vec3 faceNormal(int f) const;  Vec3 faceCenter(int f) const;  float faceArea(int f) const;
  MeshStats stats() const;                                          // edge counts, boundary / non-manifold edges, Euler characteristic V-E+F
  float volume() const;                                             // signed volume of a closed mesh (positive when faces point outward)
  AABB bounds() const;
  // ---- editing; every operation keeps the index sets valid by returning the new selection
  std::vector<int> extrudeFaces(const std::set<int>& sel,float distance);   // region extrude along the averaged normal; returns the moved (top) faces
  std::vector<int> insetFaces(const std::set<int>& sel,float amount);       // each face individually; returns the inner faces
  std::vector<int> subdivideFaces(const std::set<int>& sel);                // splits each face into corner quads around its centre; neighbours get the edge midpoint too (no T-junction cracks); returns the new faces
  void array(int count,Vec3 offset);                                        // count>=2 copies of the whole mesh, each moved by offset from the previous one
  void deleteFaces(const std::set<int>& sel);                               // removes faces; unused vertices are dropped
  void translate(const std::set<int>& vertSel,Vec3 delta);
  void scale(const std::set<int>& vertSel,Vec3 pivot,Vec3 factor);
  void flipFaces(const std::set<int>& sel);
  void mirror(int axis,bool merge=true);                                    // appends a mirrored copy (axis 0/1/2 = X/Y/Z, about the origin); merge welds the seam
  void append(const EditMesh& o,Vec3 offset);
  int mergeByDistance(float eps);                                           // welds vertices closer than eps; drops degenerate faces; returns merged count
  std::set<int> vertsOfFaces(const std::set<int>& sel) const;
  // ---- conversion
  static EditMesh fromMeshData(const MeshData& m,float weld=1e-5f);         // welds duplicated vertices, keeps one triangle per face
  MeshData toMeshData(bool smooth=false,int onlyMaterial=-1) const;                             // fan-triangulated, flat normals (smooth = averaged per welded vertex), tangents computed
private:
  void compact();
};
}
