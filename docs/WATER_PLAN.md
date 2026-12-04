# Water roadmap (phases)
Each phase ends with host tests + a CI-built IPA to check on the device. Metal code is compiled in CI but never run on Linux: every shader phase needs a look on the iPhone.

| Phase | Content | Status |
|---|---|---|
| 1 Base | one-tap presets (lake / sea / pool / pond) in the Water tab, tuned for mobile grids; stats visible in the panel | done (`water.preset`) |
| 2 Look (shader) | two-layer scrolling normals, Fresnel + sun glint, per-pixel depth fade, wave-crest foam, shore foam animation | next |
| 3 Interaction | ripples where objects/characters enter or move, splash particles (existing particle system), wake of floating objects | |
| 4 Underwater | tint + fog when the camera is below the surface, fake caustics on the bed, bubbles | |
| 5 Shapes | lakes / rivers as polygons following the terrain, river flow direction | |
| 6 Swimming | swim state in the Player controller (+ clips from the shared animation library), buoyancy for characters | |
| 7 Ocean (optional) | large-scale ocean, only if phase 2-4 leave GPU budget on the iPhone | |

## Phase 3 status (done, Metal part unverified on device)
- Ripples: `WaterSystem::ripple/actor` (max 8 rings), sent to the shader through `FrameUniforms.waterRipples` (x, z, age, amplitude); rings perturb the surface normal.
- Triggers (Play): the player's feet and every dynamic Rigidbody with a Collider; entering = big ring + splash, wading = small rings every 0.2 s, leaving = small ring.
- Splash droplets: one shared `__WaterSplash` emitter created at Play start when water exists, removed by Stop.
- Water presets / Add water body on a character or scenery now create a SEPARATE Water object below everything (before, the Water component was added to the selected object and followed it).

## Phase 4 status (done, Metal part unverified on device)
- Underwater: when the camera is below a body the fog becomes dense blue-green (colour from the body's shallow/deep colours, denser with depth); the previous fog comes back on surfacing (`WaterSystem::underwaterFx`).
- Caustics: moving light patterns on lit surfaces below the first water level, fading with depth, only with the sun above the horizon (`WaterSystem::caustics`, Medium quality and up; uniform `waterCaustics`).
- Bubbles: a shared `__WaterBubbles` emitter; bursts on entering and while moving more than 1.2 m under the surface.

## Phase 5 status (done, Metal part unverified on device)
- River: `Water.shape = river`, `path` (object-local "x,z,x,z,..."), `riverWidth`, `flowSpeed`, `riverDepth`, `followTerrain`. Ribbon mesh along a Catmull-Rom smoothed path; with a terrain the surface runs `riverDepth` above the ground and never uphill. Soft banks (baked alpha), flow in the vertex tangent (m/s) -> two-phase flow-map ripples in the shader.
- No water on dry land: `surfaceHeight` returns false where the terrain is above the surface (rivers, lakes, wading ripples, buoyancy).
- Tools: "River: add point at view centre" (starts a new river on first tap), "River: remove last point", "Fill basin as lake (2 m / 5 m)" (flood fill of the terrain basin under the view centre; refuses when the basin is open).
- Limits: object rotation / scale are ignored for rivers (path is offset by the object position only); one level per river (no waterfalls).

## Phase 6 status (done)
- Swimming: `Player.canSwim` / `swimSpeed` (2.2 m/s). In when the water reaches 65% of the capsule height, out at 45% (hysteresis); gravity is off (`CharacterController::setSwimming`), the body floats with the head above the surface, swims slower than walking, dives when the camera looks down (pitch < -0.6) and rises when it looks up; jump = swim up; pushing against a ledge/bank climbs out. While swimming forward the body tilts (about the capsule centre).
- Animation: no swim clip exists in the Meshy library, so the locomotion clips play (Grounded stays true while swimming). A clip with "swim" / "tread" in its name gets its own Swim state (`Swimming` bool) automatically.
- With the water phases 1-6 done, phase 7 (open ocean) stays optional.
