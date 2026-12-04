# Nexus Modeler (beta) – plan
Goal: a Blender-like modeling section inside the Nexus editor, built from scratch and grown in steps.

1. **Kernel (done, host-tested)** – `engine/modeling/EditMesh`: n-gon polygon mesh with per-corner UVs; box/plane/cylinder; extrude, inset, delete, translate/scale, flip, mirror, merge-by-distance, append; stats (Euler, boundary/non-manifold edges), volume; conversion to/from `MeshData` (ear-clipping triangulation, tangents).
2. **Editor integration (done, host-tested; UI unverified on device)** – "Modeler" tab: new box/plane/cylinder, tap-to-select faces (face mode), extrude, inset, delete, move, scale, flip, mirror, merge, own undo/redo. Each edit rewrites Assets/Models/Modeler/<name>_<rev>.obj. Face drag with a move gizmo (model file rewritten on release). Still missing: vertex/edge select, numeric entry, bevel, loop cut.
3. More tools: bevel, loop cut, knife, subdivide, boolean-lite, array/mirror modifiers (non-destructive).
4. UV and materials: per-face material slots, box/planar unwrap, UV viewer.
5. Import/export GLB/OBJ; **Building constructor** (floors, bays, windows, balconies from the facade rules) as the first productive tool.
