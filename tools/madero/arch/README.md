# Puerto Madero architecture assets (tools/madero/arch)

Procedural, deterministic generators (numpy + Pillow only) for the architecture of the Madero Express map.
Real places are only inspiration; no logos, brands or text.

    python3 tools/madero/arch/build_all.py          # textures + 14 GLBs + previews (~30 s)
    python3 tools/madero/arch/validate.py           # Python checks (accessors, bounds, budgets, winding, textures)
    python3 tools/madero/arch/validate.py --importer  # also builds a tiny tool against engine/assets/GltfImporter (g++, one job)

Outputs: `assets/models/madero/arch_*.glb`, `assets/textures/madero/arch_*.{jpg,png}`, `tools/madero/arch/previews/*.png` (orthographic/iso software renders for eyeballing).

## Files
| Model | Notes |
|---|---|
| `arch_galpon_a/b/c/d.glb` | red-brick docks, 20 m deep; a 40 m flat roof + chimney/tank, b 48 m gabled, c 32 m flat-arch windows + sawtooth skylights, d 40 m gabled + lantern. 4-5 storeys. Front (restaurants, awnings, wide arches) = **+Z**, long axis = X. Origin = footprint centre at ground. |
| `arch_torre_vidrio_a/b/c.glb` | 25 x 25 m towers with real curtain-wall geometry (recessed glass, protruding mullions/transoms), glazed double-height arcade + colonnade podium, set-backs, penthouse with louvres, antennas, window-washing rig. a = residential, rounded corners, balcony pods, terraces (~121 m); b = office slab, concrete fins, sun-shelves, sky terrace, stepped crown (~143 m); c = chamfered, diagrid bracing, leaning colonnade, tapering glass crown (~147 m). Textures `arch_tglass_*` / `arch_tpanel_*` (torre_tex.py). |
| `arch_torre_icono.glb` | slim twisting tower, ~217 m with spire (135 deg of smooth twist, tapering squircle plates, sloped spandrel chevrons, helical ribs, lit crown). |
| `arch_puente_mujer_mastil.glb` | white inclined mast (40 m, leans to -X), two V-shaped cable-stay planes to the deck edges, back-stays + anchor blocks. Origin = mast base = pivot. |
| `arch_puente_mujer_tablero.glb` | swing deck, 100 m (x = -30 .. +70), 10 m wide, railings, pivot pier going down to y = -7. **Origin = pivot**, walking surface y = 0. Rotate about Y at the origin. |
| `arch_nave_fragata.glb` | three-masted frigate (hull 66 m + bowsprit, ~80 m), masts/yards/furled sails/rigging, 2 x 13 gun barrels. Origin = hull centre on the waterline (y = 0 = water), bow = +X. |
| `arch_nave_corbeta.glb` | steel corvette ~61 m, deckhouse with lit bridge windows, funnel, mast, guns, rails. Same conventions. |
| `arch_grua_portuaria.glb` | red portal crane on a 17 m rail track (rails along X, jib to +Z). |
| `arch_pasarela.glb` | 30 m steel bow-string footbridge along X, deck top y = 0, abutment blocks below. |

Mast + deck of the bridge: the real bridge turns mast and deck together about the pivot. The cables in the mast model end at the closed-position deck anchors, so rotate **both** nodes together by the same angle.

## Shared textures (all <= 1024 px) and materials
`arch_brick_albedo.jpg/_normal.png` (2 m tile), `arch_glass_albedo.jpg / _emissive.png / _mr.png` (atlas: rows 0-5 = 24 curtain-wall strips of 256x128 with 4 bays, bottom 256 px = 8 framed window cells 128x256, 4 unlit + 4 lit), `arch_white_albedo.jpg`, `arch_steel_albedo.jpg/_normal.png`, `arch_wood_albedo.jpg/_normal.png`, `arch_hull_frigate.jpg`, `arch_hull_corvette.jpg` (hull skins, u along the ship, v from gunwale to keel).
Tinted variants (red crane, awnings, grey deckhouses, ...) reuse the same images through `baseColorFactor`, so a model has 3-9 materials and every image is a shared GPU texture.
Images are referenced by relative URI (`../../textures/madero/...`) and are NOT embedded: keep the `assets/models/madero` and `assets/textures/madero` folders side by side (as in the repo / app bundle).
Night: the glass material has `emissiveTexture` + `KHR_materials_emissive_strength` 1.6; drive `EmissiveIntensity` of the material instance with the time of day (0 = day, 1 = night).

## Conventions
Y-up, metres, CCW front faces, vertices with POSITION, NORMAL, TANGENT (w = +-1, glTF convention as in docs/ASSETS.md) and TEXCOORD_0 (the importer builds the 56-byte engine vertex), one primitive per material, uint16 indices, one mesh / one node. Normal maps are OpenGL (+Y up). All meshes are < 15k triangles and < 1.5 MB.
Geometry is flat/zero-thickness walls with recessed windows: good for visual meshes; for physics prefer boxes (the facades have T-junction seams, so edge-welded "open edge" counts reported by validate.py are high on the galpones).

## Layout of the code
`common.py` mesh builder + tangents + GLB writer, `textures.py`, `galpon.py`, `torre.py`, `puente.py`, `naves.py`, `grua.py`, `pasarela.py`, `build_all.py`, `validate.py`, `preview.py`, `glbload.py`.
