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
