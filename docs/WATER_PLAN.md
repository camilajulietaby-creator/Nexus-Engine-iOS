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
