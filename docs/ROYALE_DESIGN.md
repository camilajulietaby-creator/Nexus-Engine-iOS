# MADERO ROYALE - technical design contract (offline battle royale vs bots, Puerto Madero)
Original game *inspired by the genre* (drop in, loot, shrinking zone, last one standing). No Free Fire / Garena names, characters, weapons, art or sounds. All names below are original. Spanish UI text (rioplatense). Winner banner: "¡CAMPEÓN DE MADERO!".
Code contract: `editor/RoyaleTypes.h` (types + every cross-module function). Each module lives in `editor/EditorRoyale*.cpp` and is owned by exactly one agent (docs/project/AGENT_ASSIGNMENTS.md). Rules run in C++ inside the editor Play loop (C# does not run on iOS). Deterministic: no wall clock, seeded RNG (`frand(Match&)`).
## Match flow
Lobby (`royale.match.start {seed,bots,difficulty,squadSize}`) -> Plane (flies a path across the arena, player chooses when to jump; bots jump on a schedule) -> Falling/Gliding (parachute: steer, dive speed, auto-open at 40 m) -> Playing (loot, fight, zone) -> Ended (placement, kills, rewards; `royale.match.stop`). 1 human + N bots (default 29). Solo; duo (squadSize 2) is wave 2.
## Zone (5 phases)
Phase table (G04 may tune, documented): wait 60/45/40/30/20 s, shrink 40/30/25/20/15 s, end radius 220/140/80/40/10 m, damage per s 1/2/4/7/10. Next centre is chosen inside the current circle (seeded). Warning event 15 s before each shrink. Outside the zone: damage/s of the current phase.
## Weapons (12, original names; G02 owns the table; ids stable)
Pistols: Pistola Costanera, Revólver Dársena. SMG: Metralleta Dique, Compacta Madero. Rifles: Fusil Puente, Carabina Reserva, Fusil Ladrillo. Shotguns: Escopeta Galpón, Doble Caño. Snipers: Francotirador Faro, Ballesta Fragata (bolt, high damage). Melee: Remo (always available). Rarity Common/Uncommon/Rare/Epic -> colours white/green/blue/purple. Ammo types: pistol, smg, rifle, shotgun, sniper.
## Items (G04 owns the table)
Heal: Venda (+15, 2 s, max 75 hp), Botiquín (+60, 5 s), Mate energético (+25 over 4 s and speed boost). Armor levels 1-3 (absorb 30/50/70 % until its hp is gone), Helmet levels 1-3 (absorb headshot damage). Gadgets: Granada de fragmentación, Humo, Aturdidora (flash), Barrera rápida (deployable cover).
## Scene marker names (map builder G04 creates, `mapCollect` reads; objects are empty marker objects with a position)
"Loot NN" (>=120), "Loot Raro NN" (>=20, in landmarks), "Aterrizaje NN" (>=12 bot landing hints), "Cobertura NN" (>=60), "Spawn jugador" optional, plus everything the Puerto Madero scene already has. The arena = `buildPuertoMadero` scene content (diques, galpones, torres, reserve) without courier markers/ambient pedestrians; bounds 600 x 450 m (`MapMarkers::mapMin/mapMax`).
## Actions (all return JSON `{ok:bool,...}`; registered with `royaleReg`)
`royale.match.start/stop/status` (G02) | `royale.fire {down:bool}`, `royale.aim {on}`, `royale.reload`, `royale.switch {slot}`, `royale.pickup`, `royale.use {kind,ref}`, `royale.drop {slot}`, `royale.throw {gadget}`, `royale.jump` (plane jump / parachute toggle), `royale.crouch {on}` (G02: inventory file) | `royale.hud.*` (G06) | `royale.squad.*`, `royale.meta.*` (wave 2).
Movement/camera use the existing PlayerRig (`Editor::playerMove/look/jump`); aim direction = camera forward (`Editor::playerRig()->camera()`).
## `royale.status` JSON (built by `matchStatus`, HUD part by `hudStatus`; Swift reads it)
```
{ok, phase:"idle|lobby|plane|playing|ended", t, alive, total, kills, placement,
 me:{hp,hpMax,armor,helmet,state,x,y,z,yaw, weapons:[{key,name,rarity,mag,magSize,ammoReserve}], active,
     heal:{venda,botiquin,mate}, gadgets:{frag,humo,flash,barrera}, reloading:0..1, using:0..1},
 zone:{cx,cz,r,nextCx,nextCz,nextR,secsLeft,shrinking,phase,dmg},
 plane:{x,z,dirX,dirZ,active,canJump}, nearby:[{index,key,name,rarity,dist}] (loot within 3 m),
 feed:[{t,text}] (last 5), events:[...drained], compass:{yaw}, minimap:{size,markers:[{x,z,kind}]}, result?:{won,placement,kills,xp,coins}}
```
## Swift contract (G06; UNVERIFIED compile)
`final class RoyaleHudView: UIView { func apply(status: JSONObject); var onAction: ((String, String) -> Void)? }` (action id + json args string, forwarded to `bridge.perform`). `RoyaleControlsView: UIView` (joystick, fire, aim, jump, crouch, reload, switch, pickup, throw). `RoyaleGameViewController` mirrors `MaderoGameViewController`.
## Test criteria (no milestone without them)
Headless 30-combatant simulation to the end without NaN, stuck bots or zone deadlock; determinism (same seed, same placement); every action validates hostile JSON; kill feed/placement consistent; save/meta round trip (wave 2).
