# Terrain / land plan (phases)

Goal: believable landscapes that run on an iPhone, built from zones that stream in and out around the player (like a large open-world engine).
What already exists (Stage 9.2): chunked heightfield with LOD, brushes, up to 8 texture layers + splat, paint-by-rules, thermal erosion, vegetation scatter, collider.

| # | Phase | What it adds | State |
|---|---|---|---|
| 1 | Relief | domain warp, height curve, terraces, hydraulic (droplet) erosion, landscape presets (mountains, hills, plains, islands, canyon), "Erode" tool | done |
| 2 | Ground look (starts with the supplied rocky_terrain_03) | built-in procedural ground materials (grass, dirt, rock, sand, snow) so no download is needed, auto paint by slope / height / noise, per-pixel splat by default, detail normal | |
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

## Phase 2 first piece (done): supplied ground texture
- `assets/textures/terrain/`: rocky_terrain_03 from Poly Haven (CC0): albedo 2K / 1K (resized from the 4K diffuse), normal (OpenGL, computed from the displacement map because the EXR normal uses DWA compression that cannot be read here), roughness 1K (approximated from the specular map). README.txt in the folder.
- Action `terrain.layerBundled` ({file, name, tileSize, roughness}) copies the bundled file into the project (`Assets/Textures/Terrain/`) and adds it as a terrain layer; button "Add rock layer" in the Terrain tab (2K and 1K). Undo removes the layer.
- Still to do in phase 2: use the normal / roughness maps (the baked-albedo path only uses the albedo; the per-pixel splat shader can take more), procedural grass / dirt / sand / snow, auto paint by slope + height + noise.

## Fixes after the first device test (03:25)
- The character fell through terrain: terrain had no collider unless "Add terrain collider" was pressed. Play now adds a temporary mesh collider to every visible terrain (removed on Stop), like it already did for models / meshes.
- Play start now logs what is under the player ("ground under the start point: 'X' n m below the feet" or a warning "NOTHING SOLID under the start point") so a fall can be diagnosed from the console tab.
- Low-quality ground: the default was the baked albedo path at 64 px per chunk (about 1 px per metre or worse). The per-pixel splat shader is now the default (Terrain tab > render features can switch it off) and the default bake resolution is 128. Metal side UNVERIFIED on device.
- New bundled ground textures (procedural, tileable, own generator, 2K + 1K: grass, dirt, sand, snow, rock; auto texture uses only these) + rocky_terrain_03 as optional extra. Button "Auto texture (grass, rock, sand, snow)": grass everywhere, rock on slopes, sand on the lowest ~10% of the land, snow on the highest ~5-10% (percentiles, so it works for plains and mountains alike). One undo step.

## Zones (numbered from 1) — first piece
- Zones are terrain tiles named **Zona 1, Zona 2, Zona 3…** (first free number). `terrain.create` now always makes its own object ("Zona N") unless a bare empty / terrain is selected — it no longer adds a Terrain to the selected character (which made the terrain follow it).
- `terrain.addZone {dir: east|west|north|south, preset?, seed?}`: a new tile next to the selected one (same size / resolution / layers, new seed), its edge stitched to the neighbour (the neighbour is not modified). `terrain.join`: stitches the selected tile to every tile touching it (average on the shared edge, faded over 12 rows). Tiles can be duplicated as many times as wanted, in any direction.
- Next: zone streaming (only zones near the player are resident), per-zone save assets, cross-zone brushes / water / vegetation.

## Auto-build (first version of the "AI builds terrain step by step" idea)
`terrain.autoBuild {cols, rows, size=45, interval=1.5, preset=flat}` grows a grid of square tiles outwards from the first tile (the selected terrain, or a new Zona 1), ring by ring, one tile per `interval` seconds; each tile is stitched to the ones it touches and appears as its own undo step. `terrain.autoStop` stops it at once (what exists stays). It also stops when Play starts, when a tile it grows from is deleted, or on any error. Tiles that already exist at a grid position are reused. The AI layer (later) only has to produce these parameters (grid, style, order); the builder, Stop and Undo stay the same.

## City blocks (modern Tokyo, first version)
- `tools/city/gen_city_textures.py` (night facades with lit windows, shopfronts, 12 neon signs with real Japanese text in Noto Sans CJK / SIL OFL, wet asphalt street tile with crosswalks and puddles, paving, concrete) and `tools/city/gen_city_blocks.py` (modular geometry, numpy only) write `assets/models/city/block_{a,b,c,d}.glb` (45 x 45 m = one zone: street + sidewalk + 1–4 buildings + lamps + neon signs + rooftop equipment; 200–500 triangles each, PBR textures + emissive).
- Editor: `city.block {variant 0..9, x, z}` (a-d towers/slabs, e stepped glass tower, f row houses with pitched roofs, g konbini + apartments, h industrial yard, i shrine plaza with torii, j car park with a walkable ramp; generated by `tools/city/gen_city_blocks.py` + `gen_city_blocks2.py`; auto-build never puts the same type next to itself) places one block snapped to the 45 m grid, with child point lights (4 street lamps + 3 neon glows; mobile budget). `terrain.autoBuild {kind:"city", cols, rows}` grows a city block by block (ring order) with the same Stop. Night look: Environment tab → time 22:00 + rain.
- Not verified on device: emissive strength, light intensities and the look under the engine's lighting (only a software preview was checked).
