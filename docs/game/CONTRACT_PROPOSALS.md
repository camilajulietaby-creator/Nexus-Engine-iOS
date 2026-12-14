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
