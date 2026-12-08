# Ghoul Ward - game design (original game, inspired by the "ghoul vs investigators" genre / Roblox-style anime RPGs)

Everything here uses ORIGINAL names and assets: it is not a copy of Tokyo Ghoul or Ro-Ghoul (names, characters, kagune names and maps stay out).

## What exists today (project "Ghoul Ward" in the Projects list: + > Ghoul Ward)
* 3 x 3 Tokyo-style city ward (9 blocks, 135 m), playable hero at the centre, five marker objects (hunting zone, investigator base,
  refuge cafe, black market, civilian spawn). Scene: Scenes/GhoulWard.nxscene.
* Nothing of the game rules yet: no hunger, no combat, no factions, no quests (listed below as the roadmap).

## Core loop (from the genre, simplified)
1. Choose a side: **Ghoul** (hunt, hide, grow) or **Investigator** (patrol, capture, protect).
2. Fight enemies and complete jobs for **yen**; yen buys gear and unlocks upgrades.
3. **Hunger** (ghouls): fills over time, forces you to hunt; low hunger weakens you. Refuge cafe = safe place to recover.
4. **Essence** (our name for the "RC cells" idea): a gauge that grows while fighting and decides the strength of your organ weapon.
5. Level up -> stats (health, speed, damage, stamina).

## Weapons (original)
* Ghoul **organ weapons**: Whip (mid range), Claws (fast), Shield (defence), Spikes (ranged). 3 stages each, stage unlocks with level + essence.
  Changing weapon resets essence (rebuild by fighting), like the genre.
* Investigator **tools**: baton, blade, riot shield, net launcher.

## Systems to build (in order)
1. Stats + hunger + essence + yen (C# scripts, HUD tab).
2. Melee combat with Punch / Kick / Hit / Death animations (pack NX_Pack1 already provides them).
3. NPC civilians and enemies (NavAgent + simple AI), spawns at the markers.
4. Factions and two bases; quests board.
5. Save/load of the character; shop; bosses; PvP later.
6. Bigger map (2400 x 2400 m with streaming, see BRIEF_PLAN.md).

## Implemented: HUD tab + character rules (editor/EditorHud.cpp)
* **HUD tab** (editor): stats read-out + test buttons (eat, hit, damage, yen, exp, focus, faction, time of day) + show/hide screens and widgets. Every HUD we build lives here.
* **Saved in the project**: `Hud/hud.json` = list of *screens* (`main` HUD principal, `menu` Stats/Focus) each with widgets (`bar`, `text` with `{placeholders}`, `button` calling an editor action). Drawn in Play by `GameHudView.swift` (UNVERIFIED on device).
* **Rules** (host-tested): Hunger (ghoul only) 100 -> 0 in ~12 min, x1.5 sprinting, x2 fighting, x0.25 inside a "zona segura" marker (refuge cafe, 22 m). Tiers: >60 Saciado, 30-60 Normal, 10-30 Hambriento (dmg x0.85, speed x0.92, stamina regen x0.7), <10 Famelico (dmg x0.6, speed x0.78, no stamina regen, health drains to 10 %).
  Essence +4 per hit, decays after 10 s out of combat, up to +50 % damage. Level/EXP (100*level^1.35), 3 focus points per level (Vida, Velocidad, Dano, Resistencia). Death: half health, essence lost, -10 % yen. Investigators never starve.
* Not wired yet: real combat events (hits/kills should call hud.hit / hud.damage / hud.exp), eating civilians, yen jobs, applying speed/damage multipliers to the PlayerRig, save/load of the character, shops.
* Ghoul Ward starts at night (Environment object "Ambiente (hora del dia)", time 21.5, frozen); change it in the HUD tab.

## Implemented: combat v1 (editor/EditorCombat.cpp)
* Foes are scene objects named `Enemigo ...` (hostile investigators: 40 hp, chase within 14 m, hit 8 every 1.6 s at 1.9 m) and `Civil ...` (25 hp, flee). Found by name when Play starts. Ghoul Ward spawns 3 + 3.
* Attack (`combat.attack`, button "⚔ Atacar"): 0.55 s cooldown, 12 dmg x HUD damage multiplier, 2.4 m reach, ±75° cone; +4 essence per hit; Attack/Hit/Death animation triggers; kill = EXP (30 / 10), yen (40 / 15), reputation (+1 vs investigator as ghoul, -2 for a civilian).
* Eat (`combat.eat`, "🍖 Comer"): ghoul only, corpse within 2.5 m, +35 hunger (+45 civilian), corpse disappears. Hunger/focus now scale the player's speed (PlayerRig::setSpeedScale).
* Health bars over foes come from panel `hudLayout`.targets (projected by the core), drawn by GameHudView (UNVERIFIED on device).
* Still missing: real ranged/organ weapons (Whip/Claws/...), dodge/block, enemy variety/levels, respawn of foes, boss, nav-mesh pathing (foes walk straight), kill/death animations quality on the real mesh.

## Implemented: weapons (editor/EditorCombat.cpp, tools/fx/gen_weapon_fx.py)
* **Ghoul kagune** (genre category names): Rinkaku (tentacle whip, reach 4.5, up to 3 targets), Bikaku (tail sweeps, fast, 2.2 m), Koukaku (armour: each hit gives 1.5 s of -70 % damage), Ukaku (shards, ranged 12 m). Ids stay latigo/garras/escudo/puas.
* **Investigator gear** (Quinque): Quinque Hoja, Quinque Lanza (3.8 m, narrow), Quinque Pistola (18 m, 12 rounds, 1.5 s reload), Quinque Martillo (slow, 20 dmg, up to 3). The exact Ro-Ghoul roster/stats are NOT verified: waiting for the user's screenshots of the kagune/weapon menus to match names and numbers.
* **Stages** 1/2/3 at level 1/5/10: damage x1/1.35/1.8, reach x1/1.1/1.25. **Special burst** when the essence/energy gauge is 100: hits up to 6 foes all around, x3 damage, empties the gauge. Changing kagune resets essence.
* Effects: 8 glowing meshes `assets/models/fx/fx_*.glb` shown ~0.25 s per attack as hidden scene objects "FX ..." (created by the Ghoul Ward template).
* HUD: weapon name/stage/ammo text, "🔁 Arma" and "✨ Especial" buttons. HUD tab: equip buttons for all 8.
* Not done: weapons are effects only (no model in the hand), no shop/unlock by yen, no per-stage visuals, no dodge/block for investigators, no organ-specific skills beyond the burst.

## Implemented: bigger map + reference-style HUD
* Ghoul Ward template is now **6 x 6 blocks (270 x 270 m)**: glass towers + investigator HQ north, market / fountain plaza / stadium centre, cafe + car park, warehouses + radio tower + shrine south. Hero spawns on the plaza; 3 enemies + 3 civilians around it. (The 2400 x 2400 m map still needs streaming: see BRIEF_PLAN.md.)
* HUD restyled to the reference layout (own art): name tag, bars top-left, round purple buttons: MENU / EQUIP left, BLOQ. / ESQ. right, bottom row FUERTE / BARRIDA / FURIA / ESPECIAL / COMER + big ATK; cooldown overlay on abilities.
* Abilities (`combat.ability {slot}`): 1 heavy hit (x2.2, 3.5 s, 20 stamina), 2 sweep (all around, 5 s), 3 fury (+30 % damage 6 s, 14 s cd), 4 dodge (0.6 s invulnerable), 5 block (2 s, -70 %).
* box() now draws undersides of elevated boxes (ceilings, roofs, awnings): fixes missing ceilings.

## Layout v2 (8 x 5 blocks, 360 x 225 m)
- West (left) = CCG side: HQ (r0c1), Laboratorio CCG (block v), Tienda de Quinques (block w), Quinx Machine marker.
- Column 3 = Vias de Tren (block s) running north-south through the whole map, with a parked train and a platform.
- East (right) = ghoul side: Anteiku (zona segura, hero spawn nearby), Heart Exchange, Mercado negro, Arena de Duelo, Construction Site (block t), Garaje - Jefe, Estacion de servicio (block u), Mask Studio, Cirujano Kakuhou, Radio tower.
- New blocks: s Vias de Tren, t Obra en Construccion, u Estacion de Servicio, v Laboratorio CCG, w Tienda de Quinques (tools/city/gen_city_blocks4.py). Place names are own labels; Ro-Ghoul's exact layout is not verified.

## RC and Ken stages (from the player's description of Ro-Ghoul)
- RC is the currency (not "essence"). Killing a ghoul/investigator drops 500, 800 or 1400 RC (civilians drop none). The old special gauge is now just "Carga". Dying costs nothing (no RC, yen or gauge lost).
- Ken1 = base kagune (3 tentacles), free from the start. Ken2 = 4 tentacles, 30000 RC (player's figure). Once unlocked you switch freely. Each weapon/kagune keeps its own unlocks. Ken3+ / KenK / PKKen are other kagunes, planned later.
- CCG weapons use the same two stages ("Evo 1" / "Evo 2").
- Yen (both sides): ghoul buys kagunes and masks; CCG buys Quinques and masks. The shop UI is not built yet.
- Actions: ken.set {stage}, hud.setrc {value}. Visual: tools/fx/gen_weapon_fx.py kagune(n) -> fx_ken1/fx_ken2.glb, shown on the hero's back while equipped.

## Starter Quinque (CCG)
- "Quinque Sable Curvo" (id `sable`) is the first investigator weapon: the curved saber supplied by the project owner (Meshy AI model), optimised by tools/weapons/opt_saber.py (30 MB -> 3 MB: textures 1024/512, 63k tris, grip centre at the origin, blade +Y, 1.25 m).
- In Play it is attached to the right hand bone every frame (object "Arma sable", hidden for ghouls). The grip orientation/offset is a first guess: NOT verified on device.

## Quinque shop (yen, CCG)
- Priced Quinques (player's prices): Reaper 300,000,000 yen, Bone Blade 500,000,000, Lance 450,000,000. The starter Sable Curvo is free. Models: Meshy AI assets supplied by the owner, optimised by tools/weapons/opt_quinque.py (60k tris, 1024 textures, ~2.7-3 MB each).
- Rules so far: `shop.buy {id}` spends yen and unlocks the weapon; `weapon.set` / the equip button only accept owned weapons; the model of the equipped Quinque is shown in the right hand. There is no shop UI yet. Yen is a double now (hundreds of millions).
- Open: kills give 15-40 yen, so these prices are unreachable at the current drop rate - yen income must be rebalanced. Old placeholder weapons (hoja, pistola, martillo) are still free until the owner decides.

## Briefcase + equip flow (CCG), NPC yen, ground snapping
- Investigators carry a briefcase (Meshy model optimised to ~50k tris, tools/weapons/opt_quinque.py `case`) in the left hand and start with the Quinque stowed. EQUIPAR (`weapon.equip`) plays a grey aura rising from the case (0.9 s), then the Quinque appears in the right hand (0.45 s); pressing again stows it. Ghouls start with the kagune out. Attacks/abilities need the weapon drawn. CAMBIAR (`weapon.next`) cycles owned weapons. Hand/briefcase grips are guesses, NOT verified on device.
- Every NPC kill (enemy or civilian) drops 6500 or 9000 yen; ghouls/investigators also drop RC. At ~7750 yen per kill the 300M-500M Quinque prices need ~40-65k kills: prices or drops must be rebalanced.
- NPCs and the hero spawned too high (0.25 / 0.5 m) and NPCs have no gravity, so they floated. Spawn height is now 0.06 and NPCs snap to the surface under them every frame.

## Bug found on device (screenshots): the player was the last NPC
- `importCharacter` makes every imported character the Player. buildGhoulWard imported the hero first and the NPCs after, so the controlled character was the last civilian (blue shirt, brown hair). `spawnFoe` now gives the Player component back, and a test checks that the only Player is "Jugador".
## Animation polish (first pass)
- tools/anim/tune_library.py abducts both upper arms by 11 deg (idle), 7 deg (walks), 5 deg (run) in the shared Mixamo clips (pristine copy in tools/anim/Mixamo_Library.orig.glb), because the blocky torso is wider than a Mixamo body. Planned next: carry poses (briefcase hand, sword hand), better walk with items, physics / skeleton for the Quinques. HUD polish waits for the GitHub release.

## Faces supplied by the owner
- `tools/char/faces/face{1_ghoul,2_ccg,3_civil,4_civil2}.jpg` are the owner's reference art. `gen_blocky.face_img` turns the white border into transparency (eye whites stay), crops, fits and composites on the skin colour; the result is the face texture of the head's front quad.
- Face 1 -> Block_Ghoul, face 2 -> Block_CCG (eyes and brows only, NO mouth by owner's request), faces 3/4 -> Block_Civil/Block_Civil2 (include their own mouth).
- Hair will later come from Meshy as a separate piece attached to `mixamorig:Head`; the painted/geometry hair stays until then. Framing of each face is an estimate, to be tuned with device screenshots.

## Walk-in Meshy landmarks (construction site + boss garage)
- The owner's Meshy models (`Meshy_AI_Urban_Construction_Site`, `Meshy_AI_Urban_Backlot_Garage`) are single solid shells (847k / 337k tris): windows and doors are painted recesses and there is no interior (checked with ray/crossing tests). They cannot be entered as delivered.
- `tools/city/opt_landmark.py <site|garage> <src.glb>`: metres, origin at footprint centre / ground, UV-aware decimation (~140k / ~100k tris), textures 2048/1024/1024, cuts a doorway (removes the triangles in a box) and builds a real room behind it (floor, ceiling, walls and a tunnel with a lintel, two tiling textures, double-sided) + `.lights.json` with interior lamps. Ray test from outside through the door reaches the far wall of the room (garage door +x, site door -z).
- Block variants `x` (Obra entrable) and `y` (Garaje entrable) = road + sidewalk tile; `placeCityBlock` adds the landmark as a child at (22.5, .12, 22.5) with a mesh collider and the interior lights. Auto-build only uses a..w (`kCityRandomVariants`). Ghoul Ward uses `x` at (col 5,row 0) and `y` at (col 5,row 4).
- Unverified on device: door edges are ragged (cut by triangle centroids), upper floors/fire escape are not walkable, interior is generic. The site's door position was estimated from the model.

## Planned for Sunday night (owner's idea)
- A small table with a transparent square neon aura. Tapping it opens a menu with the kagunes available to use (Ken1/Ken2 now, later Ken3+/KenK/PKKen). Not started.

## Device feedback on the walk-in landmarks
- Owner confirmed on device: interiors look good; the exteriors show some holes (ragged doorway edges from the centroid cut). Fix tomorrow night (clip triangles against the door box instead of dropping them, or patch the rim), then continue with the main buildings and polish.

### Doorway fix (exterior holes)
`opt_landmark.py` now CLIPS wall triangles against the door rectangle (Sutherland-Hodgman, attributes interpolated) instead of dropping whole triangles by centroid. Lateral ray sweep across both doors: wall continuous up to the rectangle's edge, free passage inside it. Still unverified on device.

## Wooden table (garage)
`tools/furniture/gen_table.py` -> `assets/models/Mesa_Madera.glb` (1.6 x 0.8 m, top at 0.75 m, 4 legs + apron, 800 KB): procedural wood PBR (albedo with planks/rings/knots, metallic-roughness, normal map). `placeCityBlock` places it inside the garage at the far end from the door (landmark local x = -9.6, rotated 90 deg) with a mesh collider. Procedural wood is a first pass; a Meshy/scanned table can replace it later.

## CCG eagle + better streets
- CCG emblem is now a neon-white heraldic eagle (own design): `tools/city/gen_ccg_eagle.py` -> `tex/eagle_albedo.png` (RGBA, alpha = strokes, glTF alphaMode MASK) + `tex/eagle_emissive.png`. Placed in `build_n` (Cuartel de Investigadores): lobby back wall (2.6 m), plinth in front of the entrance (2.8 m) and a giant 8 m eagle on the tower front, plus one extra white light. Writer: `mask=True` materials -> `alphaMode MASK`.
- Streets: `gen_city_textures.road()` rewritten: asphalt aggregate grain, polished tyre tracks, gutters, patches, cracks, manholes, oil stains, puddles, worn paint, + a normal map (`road_normal.jpg`, 1024 px) wired into `base_tile` ('nrm'). All blocks regenerated (each ~4.4 MB now); Ghoul Ward GPU textures 396 MB (< 520 MB test limit).
- Unverified on device: eagle size/brightness, normal-map strength on the road (may need tuning), performance.

## Anteiku (block k) inspection with the real character controller
Test `testAnteikuStairs` places the hero in the Ghoul Ward Anteiku block and drives it with `playerMove` (so it uses the real capsule controller, step offset 0.35 m; steps are 0.25 m).
- BUG found: the stairs reached only y = 2.67 m of 4.7 m. The upper-room floor slab covered the stairwell, so the head hit its underside. Fixed: the slab now has the stairwell cut out.
- BUG found: the counter arm left only a 0.8 m strip to the back-room door. Moved 0.8 m south (strip 1.6 m).
- The upper floor had no light: one added (block now has the maximum 10 lights).
- Checks now in the test: front door -> inside, stairs -> upper floor (4.7 m), back-room door reachable, upper floor walkable.
- Not checked on device: visuals of the interior, stair feel with the real run/walk animations, tables blocking the straight path from the door (a table stands 2.5 m inside it).

## Pelo de Meshy/Rodin en el héroe (2026-12-07)
- Fuente: pelo "flequillo + rodete" generado en Hyper3D Rodin (1.000.000 triángulos, 1,3 m de ancho). `tools/models/glb_optimize.py` lo bajó a ~19.000 triángulos y textura 1024 (guardado en `tools/char/hair/hair_meshy_20k.glb`, <1 MB).
- `gen_blocky.py`: `hair_style='scanned'` (héroe) escala el pelo a ~0,33, apoya el borde 0,15 m sobre el hueso Head y lo skinea rígido al joint Head (se mueve con la cabeza, sin código de motor). Los pelos de bloque quedan para CCG/civiles.
- Sin verificar en el iPhone: ubicación/tamaño (parámetros `scale`, `up`, `back` en `add_scanned_hair`), color (la textura trae brillos horneados), doble cara para mechones finos.

## Análisis profundo del mapa (2026-12-07)
Método: `tools/city/analysis/` (vox.py voxeliza las 40 manzanas a 0,25 m × 0,1 m, nav.py busca suelos con 1,9 m de altura libre y hace un BFS con escalón máx. .3 m desde el spawn) + sondas con el controlador real en `testMapFixes` (tests/editor_tests.cpp).
- BUG grave: la valla de las vías (x=3 de cada manzana `s`) tenía el travesaño a 1,95 m: la cápsula de 1,8 m no pasaba y el mapa quedaba partido en dos (CCG al oeste / Ghoul al este). El análisis estático no lo vio (usaba 1,7 m de altura libre); lo encontró la sonda dinámica. Travesaño subido a 2,45 m.
- BUG: la Arena de Duelo (`q`) era inalcanzable: gradas con escalones de 0,6 m (límite .35) y las puertas daban contra la grada más alta. Pasillos de 6 m en cada puerta.
- BUG: la plataforma de la estación (0,95 m) no tenía escaleras: 4 escalones en cada extremo (los escalones necesitan `top=` en `box()`, si no solo hay laterales y no se camina).
- BUG: el mapa no tenía borde (se podía caminar al vacío): 4 muros invisibles de 40 m ("Limite ...") en `buildGhoulWard`.
- DATO: marcador "Torre de Radio" estaba sobre un patio industrial; la torre (`p`) está en (292,22). Marcador movido y "Patio Industrial" agregado.
- Pendiente (diseño, no bug): "Quinx Machine" (67,202) cae en una torre sin interior; muchas manzanas son torres cerradas sin entrada (a,b,c,d,e,l,f); hay 5 manzanas de vías idénticas (`s`) y torres repetidas (l ×3, a/c/d ×3).
- Pendiente: ~1 M de triángulos entre las 40 manzanas (landmarks Meshy 140k y 97k); revisar LOD/culling en el iPhone.

## Análisis 2–5 del mapa (2026-12-07)
- **Análisis 2 (alcanzabilidad/trampas):** grafo dirigido (caídas ≤3 m) → 0 trampas. Hallado: la estación de servicio (u) no tenía puerta en el local → puerta añadida. Sondas con el controlador real: depósito (puerta frontal y este), gasolinera.
- **Análisis 3 (geometría):** los GLB de Meshy (Obra/Garaje) tenían triángulos invertidos/duplicados (huecos visibles): `orient_and_dedupe` en `write_glb` + `tools/city/fix_landmark.py` (caras hacia dentro 9724→2119 en el vóxel-test). Z-fights corregidos (suelos de Anteiku/laboratorio, franjas de vagón, toldos). Auditoría `tools/city/analysis/audit3.py`.
- **Análisis 4 (escena):** `testSceneAudit` — 452 objetos: 0 no finitos, 0 bajo el suelo, 0 fuera del mapa; los 7 spawns (héroe, 3 investigadores, 3 civiles) se asientan en el piso (y≈0.05–0.07).
- **Análisis 5 (final):** `editor_tests` completo en verde tras regenerar todos los bloques.
- No verificado en dispositivo: todo lo visual (cabello, cartel/ventanas de Anteiku, hueco de landmarks, gradas).

## Análisis 6 (2026-12-07)
- Voxelización regenerada con los bloques actuales: 0 trampas; alcanzabilidad con salto (≤1,2 m) idéntica a la de caminar → no hay atajos a techos; lo único elevado >2,5 m accesible es el piso alto de Anteiku (514 m²).
- **Bug de IA corregido:** investigadores y civiles se movían en línea recta atravesando paredes y los civiles huían fuera del mapa. Ahora el paso se valida con rayos (rodilla/pecho/cabeza), se desliza por la pared y se limita al rectángulo de la ciudad (`stepAround` en EditorCombat.cpp). Tests en `testSceneAudit`.
- Análisis 7: los golpes ya no atraviesan paredes (`Editor::lineOfSight`, rayos a 0,5 y 1,1 m) y el retroceso por golpe no empuja al enemigo a través de una pared. Probado contra la pared del depósito (con línea libre sí pega).

## Auditoría de personaje: CCG / Ghoul (2026-12-07)
Medido con el controlador real y los huesos del animador (`testWeaponDump`, `NX_WDUMP=1` imprime datos crudos).
- **Personaje flotando 0,5 m:** si el modelo del héroe aún no estaba cargado al pulsar Play, `autoFit` veía la caja de 1 m por defecto (cápsula de 1 m, modelo 0,5 m sobre el suelo). `PlayerRig::start` ahora hace `sync()` + `waitIdle()` antes de medir.
- **Quinque (CCG):** salía de la palma (eje Z de la mano de Mixamo) y cruzaba el cuerpo (a 3 cm del eje del cuerpo al caminar). Ahora va por el eje del agarre (lado del pulgar, inclinado 18° hacia los dedos), a ≥0,34 m del cuerpo y a la derecha.
- **Kagune (Ghoul):** el origen estaba 16 cm DELANTE de la cadera (signo invertido) y asomaba por el vientre. Ahora nace 17–25 cm detrás (zona lumbar).
- **Deformidad:** el personaje es de bloques rígidos (1 hueso por vértice, sin estiramientos: 0 triángulos deformados). Al moverse se abren huecos de hasta 8 cm en codos/rodillas; es propio del estilo bloque, no se tocó. Pendiente en dispositivo: ver el resultado visual.

## Auditoría de personaje 2 (2026-12-07)
- **Maletín (CCG):** iba pegado al hueso de la mano y apuntaba hacia arriba/adelante al mover el brazo; ahora cuelga por gravedad (siempre vertical).
- **Quinques:** los 4 modelos (sable, reaper, bone blade, lanza) medidos en idle/caminar/ataque: a ≥0,34 m del cuerpo y a la derecha.
- **IA de NPC:** los modelos miran a +Z pero los investigadores se orientaban 180° al revés (de espaldas al jugador al perseguir/atacar) y los civiles huían mirando al jugador. Corregido.
- **Animación de NPC:** no tienen CharacterController, así que `Speed`/`Grounded` del animator nunca se alimentaban: se deslizaban en pose idle. Ahora `Speed`= velocidad real (3,2 / 2,4 m/s).
- Todo cubierto por `testWeaponDump` (`NX_WDUMP=1` imprime medidas).

## El golpe sale de los tentáculos (2026-12-07)
- Los efectos de ataque del Ghoul (látigo, garras, púas) ya no nacen en el pecho: `Editor::strikeOrigin` los saca de la raíz del kagune (espalda; el látigo por encima del hombro derecho). El escudo sigue en el pecho.
- Al atacar, el kagune dibujado reproduce su clip `Flare` (0,5 s) y vuelve a `Sway` (`Editor::kagFlare`).
- Test: el látigo arranca ≥0,1 m detrás de la cadera y por encima de ella, y el kagune está en `Flare`.

## Guardia del kagune: bollito en la espalda (2026-12-07)
- Al protegerse (`guardT_>0`: Koukaku al atacar, o el bloqueo) el kagune se encoge a un bulto en la espalda (escala 0,12 × 0,15 × 0,06 con suavizado): ≈0,45 m de ancho (el ancho del cuerpo), 0,39 de alto y 0,11 de fondo, a 0,17 m detrás de la cadera: no atraviesa el torso ni sobresale de la silueta. Al terminar la guardia vuelve a escala 1.
- El efecto del escudo también sale de la espalda (`strikeOrigin`).

## Botón de guardia (mantener) y auditoría del HUD (2026-12-07)
- **Guardia manteniendo pulsado:** nuevo botón `btnGuard` (🛡 GUARDIA, `combat.guard {down}`) reemplaza al temporizado BLOQ. Pulsado: el kagune se junta en el bollito (y sale el escudo); soltado/cancelado/arrastrado fuera: se abre. Cuesta 6 de aguante/s (regeneración pausada) y se suelta solo al llegar a 0; reduce el daño recibido al 30 %. iOS: `GameHudView` envía `down=true` en touchDown y `down=false` en touchUp/Cancel/DragExit para botones con `"hold":true`. Los `Hud/hud.json` guardados se migran (btnBlock → btnGuard).
- **Bug de HUD:** `btnKen2` estaba en y=352 (fuera de pantalla en móviles de 375/390 pt de alto: no se podía cambiar al Ken2). Ahora junto a Ken1 (x=64, y=300); migración para layouts guardados. Test: todos los widgets de la pantalla principal caben en 667×375 y ningún botón se solapa.

## Reglas de supervivencia (2026-12-07)
- **Bug:** `PlayerRig::setSpeedScale` no se llamaba nunca: el hambre (×0,92 / ×0,78) y los puntos de enfoque de velocidad (+3 % c/u) no cambiaban la velocidad real, y el aguante no limitaba correr. Ahora `hudTick` aplica la escala cada frame; sin aguante (≤0,5) solo se camina hasta recuperar 20; el umbral de "sprint" es relativo a la velocidad de carrera escalada.
- Medido (m/s): normal 3,98 · sin aguante 2,35 · hambriento 3,66 · famélico 3,11 · +5 puntos de velocidad 4,60. `testSurvivalRules`. Nueva acción de prueba `hud.setstat`.

## Fuzz + coste de frame + memoria (2026-12-07)
- `testFuzz`: 600 acciones aleatorias reproducibles (ataques, habilidades, especial, comer, armas, kenes, daño, exp, compras, cambio de facción, guardia, movimiento, Play/Stop): 0 violaciones (NaN, medidores fuera de rango, NPC fuera de la ciudad). `NX_COST=1` mide el coste de frame: ~7 ms edición / ~10 ms jugando (CPU, sin render) y `play()` ≈ 0,3 s.
- **Memoria (sin cambiar, para decidir):** los 25 bloques embeben las mismas imágenes (46 únicas de ~560 embebidas): ~264 MB de GPU sin comprimir si se cargan todas (4 de 2048², 23 de 1024²) y 151 MB de GLB en el IPA. Se podría bajar con texturas externas compartidas / 2048→1024 / compresión ASTC. Pendiente de decidir (no verificable sin ver el resultado en el iPhone).
- La muerte no tiene penalización ni reaparición (diseño actual: "morir no cuesta nada").

## Sol y "Súper XDR" (renderer)
- `sunLayer()` (ShaderCommon.h): disco solar con oscurecimiento de borde (limb darkening), borde antialiasado por `fwidth`, resplandor en dos escalas y halo; el disco no entra en la captura de la sonda de cielo (`withSun=false`). Tamaño = `sky.sunDiskSize` (1 = radio angular ≈0,27°).
- Reflejo especular del sol sobre superficies (punto representativo del disco, Shaders.metal) → reflejos largos y brillantes en charcos/vidrio/metal en vez de un punto.
- `QualityLevel::SuperXDR` (5º nivel, 3 toques cicla Low→…→Ultra→Super XDR): Ultra + sol ×4, bloom fuerte (0,16, 6 niveles), SSR 1,4 con 40 pasos, niebla volumétrica, contraste/saturación y viñeta cinematográficos.
- Ghoul Ward arranca de noche (21:30): para ver el sol, cambiar la hora con `environment.time` (p. ej. 17–19).
- NO verificado en dispositivo: el aspecto. Se verifica con el workflow `metal-tests` (imágenes `nexus_sun_*.ppm`, `nexus_superxdr.ppm`).

## Casas en Hilera / techos (análisis 8)
- Bug: `gable()` extendía el techo `over` m en TODAS las direcciones: los triángulos de los hastiales quedaban flotando 35 cm delante de la pared (techo "desconectado") y, como las casas están separadas 0,4 m, los aleros de dos casas vecinas (2×0,35 m) se cruzaban y sobresalían. Además cada cara era de un solo lado: desde abajo (bajo el alero) el techo se descartaba y se veía el cielo.
- Arreglo: `over_end` (voladizo en los extremos del hastial; 0 = triángulos al ras de la pared), alero de las casas 0,15 m (2×0,15 < 0,4), y cada cara del techo se emite también al revés (`soffit=True`) para que la parte de abajo no sea transparente. También aplica al santuario (block_i).
- `tools/city/analysis/roofgap.py`: lanza rayos hacia arriba desde celdas interiores para detectar huecos en techos. Resultado: ningún interior entrable de las manzanas tiene hueco, salvo `Landmark_Obra` (obra en construcción, abierta por diseño) y las manzanas abiertas (plaza, mercado, estadio, vías).
- Asfalto: la textura de calle es un tile de 45 m (2048 px) con manchas y cruces peatonales ya horneados; cada manzana repite las mismas manchas. No se encontró un bug de geometría; pendiente de captura del usuario.
