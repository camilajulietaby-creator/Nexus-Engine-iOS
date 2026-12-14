
## G04 (World/Environment) proposals
1. `editor/RoyaleWorld.h` (new, owned by G04) holds helper declarations that are not in RoyaleTypes.h: `mapPointInWater/mapInBounds/mapPointWalkable/mapZoneCandidates`, `lootRoll/lootWeight/lootZoneOf/lootGroupOf`, `dropPlanePos/dropResolveLanding`, `zoneDebugDamageCalls`. Other agents may use `mapPointWalkable` (bots landing/spawn checks) and `dropResolveLanding`.
2. PlanePath semantics used by dropStart/dropTick: `t` = metres travelled from `start` (0..`length`), `speed` m/s, position = `dropPlanePos(plane)` at `height`. HUD/status code should compute plane x/z from `dropPlanePos`.
3. Zone timing runs ONLY while `m.phase==MatchPhase::Playing` (the core must switch Plane->Playing; the first wait of 60 s starts then). `Zone::phase` = number of shrinks begun; damage/s of phase p = table row min(p,4).
4. Item ids (itemDef): 0-10 weapons (ref = weapon id in contract order, Pistola Costanera 0 ... Ballesta Fragata 10; id 11 is a hole, Remo is never looted), 12-16 ammo, 17-19 heal, 20-22 armor, 23-25 helmet, 26-29 gadgets. G02: the weapon ids must match this order (or tell G04).
5. dropStart sets `m.phase=Plane`; bots' falling target is stored in `Combatant::goal` at jump time (brain scratch field, only used while Falling/Gliding).
6. Scene markers "Zona centro NN" (zone-centre candidates) are created by the builder; zone reads them through `mapZoneCandidates(ed,...)` (MapMarkers has no field for them).
