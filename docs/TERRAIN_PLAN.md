# Terrain / land plan (phases)

Goal: believable landscapes that run on an iPhone, built from zones that stream in and out around the player (like a large open-world engine).
What already exists (Stage 9.2): chunked heightfield with LOD, brushes, up to 8 texture layers + splat, paint-by-rules, thermal erosion, vegetation scatter, collider.

| # | Phase | What it adds | State |
|---|---|---|---|
| 1 | Relief | domain warp, height curve, terraces, hydraulic (droplet) erosion, landscape presets (mountains, hills, plains, islands, canyon), "Erode" tool | done |
| 2 | Ground look | built-in procedural ground materials (grass, dirt, rock, sand, snow) so no download is needed, auto paint by slope / height / noise, per-pixel splat by default, detail normal | |
| 3 | Scatter | biomes: trees, bushes, grass, rocks placed by the same rules (slope, height, near water, density maps), procedural rocks | |
| 4 | Zones | world divided into cells saved separately, load / unload around the player in the background (no hitches), objects and water belong to a zone | |
| 5 | Paths and building | roads / trails that flatten and paint the terrain, snap objects to the ground, flatten pads for buildings | |
| 6 | Far view | distant terrain with fewer triangles, fog / haze blending, impostors for far trees, per-zone performance budget | |
| 7 | Optional | caves / overhangs (voxel patches), terrain deformation in game | |

## Phase 1 status (done)
- `GenParams`: `warp` (0..1), `curve` (>1 = flat lowlands + sharper peaks), `terraces` (soft steps), `hydraulicDroplets` + `erosionStrength`.
- `Terrain::erodeHydraulic(droplets, seed, strength)`: droplet erosion (inertia, capacity, deposit), deterministic, up to 600k droplets. Host timing: 513x513, 150k droplets = ~0.35 s.
- Actions: `terrain.create` / `terrain.generate` accept `preset` (mountains, hills, plains, islands, canyon); every other argument overrides the preset. `terrain.erode` (droplets, strength) works on the current heights; both are one undo step.
- iPhone buttons in the Terrain tab: five landscape presets, "Erode terrain".
