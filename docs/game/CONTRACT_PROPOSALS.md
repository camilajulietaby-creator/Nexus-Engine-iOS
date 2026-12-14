# Contract proposals from G01 (RoyaleTypes.h was NOT edited; the lead decides)
| # | Proposal | Reason |
|---|---|---|
| CP-1 | Add `constexpr float kZoneStartRadius=300.f;` (centre = map centre) and document that phase 0 has no table row | Table only has end radii; zone_sim shows 300 m is the best start (250 trivial, 375 too harsh) |
| CP-2 | `MatchConfig::maxSeconds=600.f`; after it the zone collapses to 2 m (sudden death) | Prevents test deadlocks and endless matches |
| CP-3 | Constants `kFalloffMin=0.5f` (damage multiplier at `range`), zero beyond range | WeaponDef has falloffStart/range but no end multiplier |
| CP-4 | Constants for armor: absorb {0,.30,.50,.70}, armor hp {0,50,75,100}; helmet absorb {0,.30,.50,.70}, hp {0,30,50,70}; Heal caps (Venda max 75 hp) in ItemDef.amount/ref | Used by ttk.py; R05/R09 must agree |
| CP-5 | Weapon table: use `python3 tools/game/ttk.py --emit-cpp` output as WeaponDef initialisers (ids 0..11, model/sound strings empty) | Single source of truth |
| CP-6 | Melee Remo is implicit: `Inventory.active==2` means Remo (never stored in slots); or AmmoType::None for Remo | kWeaponSlots=2 but Remo is "always available" |
| CP-7 | `ItemKind::Attachment` has no def/use: mark unused in MVP | Cut line |
| CP-8 | Add `float speedBoostLeft=0.f` to Combatant (Mate energético +15 % speed 8 s) | No buff field exists |
| CP-9 | Per-bot tier mix is derived from `MatchConfig::difficulty` (60/35/5, 30/50/20, 10/40/50) and stored in `Combatant::difficulty`; no new field | GDD s9 |
| CP-10 | GadgetDef values: frag 2.5 s/6 m/90; smoke 1 s/7 m/12 s; flash 1.5 s/12 m/3 s; barrier 20 s, 150 hp (needs `hp` field or use `damage`) | GDD s8 |
| CP-11 | Solo: `Downed` unused; damage to 0 hp eliminates directly | Duo is wave 2 |

---

# Proposals from G06 (UI/UX)


## G06 (HUD) proposals / assumptions
1. `PlanePath::t`: G06 assumes metres flown (progress = t / length). If R02 uses seconds or a 0..1 fraction, tell G06 (one function `planeProgress` in EditorRoyaleHud.cpp) or add a doc line to RoyaleTypes.h.
2. `Zone::phase` / `phaseT`: G06 computes `zone.secsLeft` as (shrinking ? shrinkSec of def(phase-1) : waitSec of def(phase)) - phaseT, clamped at 0, 0 on `finalPhase`. Proposal: R03 documents the exact phase indexing, or adds `float secsLeft` to `Zone`.
3. `royale.match.status` (R01) should return `hudStatus(ed,m)` unchanged (it is already the complete schema incl. `ok`), optionally adding keys. Extra keys by G06: me.{armorLevel,helmetLevel,fwdX,fwdZ,ammo,crouching,aiming}, zone.{clock,playerDist,inside,warn,finalPhase,distToNext}, plane.{startX..progress}, minimap.{u,v per marker, zone, nextZone, plane, bounds}, texts.{banner,hint,zone,alive,kills}, result.{title,duration}.
4. `result.xp` / `result.coins`: read from `metaStatus(ed)` key `lastResult.{xp,coins}` (or top level `xp`/`coins`); R13 please provide it, otherwise they show 0.
5. Actions the Swift controls call with arguments not in ROYALE_DESIGN.md: `royale.pickup {index}` (optional; index into Match::items), `royale.throw {gadget:0..3}` (index frag, humo, flash, barrera), `royale.use {kind:2,ref:0..2}`. R10/R06 please accept these.
6. `events` in the status is the last 1.5 s of `Match::events` (hudStatus is const and cannot drain); Swift de-duplicates by type/t/a/b.

---

# Proposals from G04


## G04 (World/Environment) proposals
1. `editor/RoyaleWorld.h` (new, owned by G04) holds helper declarations that are not in RoyaleTypes.h: `mapPointInWater/mapInBounds/mapPointWalkable/mapZoneCandidates`, `lootRoll/lootWeight/lootZoneOf/lootGroupOf`, `dropPlanePos/dropResolveLanding`, `zoneDebugDamageCalls`. Other agents may use `mapPointWalkable` (bots landing/spawn checks) and `dropResolveLanding`.
2. PlanePath semantics used by dropStart/dropTick: `t` = metres travelled from `start` (0..`length`), `speed` m/s, position = `dropPlanePos(plane)` at `height`. HUD/status code should compute plane x/z from `dropPlanePos`.
3. Zone timing runs ONLY while `m.phase==MatchPhase::Playing` (the core must switch Plane->Playing; the first wait of 60 s starts then). `Zone::phase` = number of shrinks begun; damage/s of phase p = table row min(p,4).
4. Item ids (itemDef): 0-10 weapons (ref = weapon id in contract order, Pistola Costanera 0 ... Ballesta Fragata 10; id 11 is a hole, Remo is never looted), 12-16 ammo, 17-19 heal, 20-22 armor, 23-25 helmet, 26-29 gadgets. G02: the weapon ids must match this order (or tell G04).
5. dropStart sets `m.phase=Plane`; bots' falling target is stored in `Combatant::goal` at jump time (brain scratch field, only used while Falling/Gliding).
6. Scene markers "Zona centro NN" (zone-centre candidates) are created by the builder; zone reads them through `mapZoneCandidates(ed,...)` (MapMarkers has no field for them).

---

# Proposals from G02

# Royale contract proposals (G02)
Work-arounds are in place; none of these block the merge.
1. **Gadget/projectile storage in `Match`.** Add `std::vector<GadgetInst> gadgets;` (live grenades, smoke volumes, barriers) and `std::vector<Projectile> projectiles;` to `Match`. Today `EditorRoyaleGadgets.cpp` keeps a registry keyed by the `Match` address (reset when `m.time` goes backwards) and the Ballesta bolt is resolved instantly with gravity drop (5 m segments), not as a flying object.
2. **Smoke query.** Bots need `bool smokeBlocks(const Match&,Vec3 a,Vec3 b)` so `botSees` respects smoke. Gadgets owns the data (`State::smokes`), no accessor is declared.
3. **Barrier collision.** Barriers block bullets (via `gadgetRayBlock`, an unexported helper shared by Weapons.cpp/Gadgets.cpp) but have no physics collider, so bodies walk through. A world object + collider needs a `Editor` API to add a collider while playing.
4. **Weapon ids for damage().** `damage(...,weaponId)`: `>=0` weapon table, `-1` zone, `-2` fall, `-3` bleed-out (true damage), `<=-100` gadget (`-100-gadgetId`). Zone (G04) should pass -1. `damage()` applies the weapon `headMult` itself, callers pass the falloff-scaled base damage.
5. **Ground weapon `amount` encoding.** `<=1` fresh weapon (full magazine); otherwise rounds in magazine + 2. Loot (G04) spawning weapons with amount 1 and corpse drops are compatible. `invPickup` takes a weapon whole (no stack).
6. **Events.** `royale.status` drains `Match::events` (clears after building the JSON). `fxTick` must read events without clearing them.
7. **Revive.** `combatTick` advances `reviveProgress` (5 s) when `Combatant::reviver` is an alive teammate within 3 m; `reviveStart` (squad) only has to set `reviver`.
8. **Zone status.** `secsLeft` uses `zonePhaseDef(zone.phase)` (`waitSec` while waiting, `shrinkSec` while shrinking) minus `zone.phaseT`; G04 should confirm this indexing.
9. **Mate speed boost** is only applied while drinking (PlayerRig speed scale 1.25); a lasting boost needs a timer field on `Combatant`.
