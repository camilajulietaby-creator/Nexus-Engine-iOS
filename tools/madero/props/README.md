# Madero props, vehicles and pedestrians (tools/madero/props)

Procedural generators (numpy + Pillow only, deterministic) for the Puerto Madero world props.
`python3 tools/madero/props/build_all.py [--previews] [--no-validate]` rewrites everything below.

| Output | Files |
|---|---|
| `assets/models/madero/` | `prop_farol prop_banco prop_bolardo prop_ecobici prop_carrito_choripan prop_arbol_sauce prop_arbol_ceibo prop_palo_borracho prop_cesto prop_cartel_calle prop_kiosco prop_mate_pickup prop_figurita prop_postal prop_pedido_bolsa veh_colectivo veh_auto_a veh_auto_b veh_auto_c veh_bici veh_bote npc_peaton_a..d` (.glb) |
| `assets/textures/madero/` | `prop_atlas.png` (albedo, 512, 16x16 cells of 32 px), `prop_atlas_mr.png` (G rough, B metal), `prop_atlas_e.png` (emissive), `prop_foliage.png` (RGBA 512, alpha-tested leaf/flower cards) |
| `tools/madero/props/previews/` | 4-view software-rendered contact sheets (front / side / top / 3-4) |

## Conventions (for the map builder)
* Y up, metres, CCW front faces, **origin = centre of the footprint on the ground** (vehicles: on the ground between the wheels; trees may sink ~8 cm into the ground on purpose).
* **Front = +Z** (NOT -Z). The engine's existing characters face +Z (see the comment in `editor/PlayerRig.cpp`: "the model faces +Z (glTF)") and the pedestrians reuse that rig, so everything uses +Z so one yaw convention fits all. Vehicle right-hand side (doors of the bus) is -X.
* Props (bench seat, kiosk window, cart counter, ecobici docks) face +Z. `prop_ecobici` is 8.1 m long along X (6 docks, 5 bikes, info totem on the -X end).
* `veh_*` wheels are separate child nodes `wheel_fl/fr/rl/rr` (bike: `wheel_f`, `wheel_r`) that share one mesh; axle along X, origin at the axle, so they can be spun about X. `veh_bote` hull bottom is y=0, resting waterline about y=0.25.
* Materials: all props share ONE material `madero_props` (3 shared textures, referenced by relative URI `../../textures/madero/prop_*.png`, so the engine uploads each image once) and trees add `madero_foliage` (alphaMode MASK 0.5, doubleSided). Glowing parts (farol lantern, mate, figurita, postal marker) use the emissive atlas plus `KHR_materials_emissive_strength` (2-3). Because the images are external the `.glb` files must stay in `assets/models/madero/` next to `../../textures/madero/`.
* Vertex data: POSITION, NORMAL, TANGENT (vec4, glTF handedness), TEXCOORD_0, uint16 indices. No vertex colours (colours come from atlas cells; see `atlas.py` `_C`).
* Budgets (see `validate.py` output): every file < 600 KB (people < 1 MB), props < 6k triangles, cars/bus < 8k, total models ~1.9 MB + textures ~0.23 MB.

## Pedestrians (npc_peaton_a..d): rig and animation
They are NOT a new rig. `people.py` calls the existing `tools/char/gen_blocky.py` (the Roblox-style blocky characters Block_Civil etc.) which copies the **Mixamo skeleton of `assets/models/Ixa.glb`** (67 bones, same rest pose) and rigidly skins one box per bone. Therefore every clip in `assets/animations/Mixamo_Library.glb` / `NX_Pack1.glb` (Idle, Walk, Run...) retargets by bone name exactly as for the player and Block_* characters (`nx::anim` `buildModelRig`, `makeHumanoidController`). Variation: skin / shirt / pants / shoes / hair colours, hair style (short, long, tuft), legs (full / shorts / skirt) and extra rigidly skinned pieces (cap on `Head`, skirt + shoulder bag on `Hips`/`Spine2`, backpack on `Spine2`, briefcase on `RightHand`). Bind pose is a T-pose, ~1.8 m tall, ~230-250 triangles, ~85 KB each (embedded 32 px textures). Faces are the procedural friendly face of gen_blocky (no real people).

## Files
`mlib.py` (primitives: box / lathe / tube / loft / quads, builder, tangents, GLB writer) · `atlas.py` (textures) · `kit.py` (helpers) · `street.py` (farol, banco, bolardo, cesto, cartel, kiosco) · `bikes.py` (bike, ecobici, carrito) · `nature.py` (3 trees) · `items.py` (mate, figurita, postal, bolsa) · `vehicles.py` (bus, 3 cars, boat) · `people.py` · `validate.py` · `preview.py` · `glbread.py` · `loader_check.cpp`.

## Verification
* `validate.py`: parses every GLB (accessor bounds, index range, finite / unit normals, tangent w, orthogonality, UV range, winding vs normals for opaque materials, texture files exist, size / triangle / material budgets, ground contact).
* `loader_check.cpp`: loads every file with the engine's own `importModel` (GltfImporter + cgltf). Build outside the tree, e.g. `g++ -std=c++17 -w -Iengine -Ithird_party loader_check.cpp engine/assets/{Model,GltfImporter,Mesh,Image,ObjLoader,TextureCodec,MeshOptimizer}.cpp -o loader_check -lpthread && ./loader_check assets/models/madero/*.glb` (all 25 files import with 0 warnings).
* NOT verified: the look in the Metal renderer (no GPU here); previews are a crude orthographic software rasteriser with Lambert shading. Foliage cards use hand-set soft normals (outward + up).
