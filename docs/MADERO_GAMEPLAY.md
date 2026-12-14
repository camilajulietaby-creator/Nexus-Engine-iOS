# Madero Express - gameplay rules (editor/EditorMaderoMissions.cpp)

All rules live in C++ (no C# on iOS yet). State is owned by `Editor::MaderoGame` (one `std::shared_ptr`, created with the editor); the Editor only forwards the Play frame (`maderoFrame`), merges HUD values (`maderoMergeHud`, called at the end of `hudLayoutJson`) and registers the `madero.*` actions (`registerMaderoActions`, block `// ---- Madero gameplay actions ----` in EditorPanels.cpp). Deterministic (own SplitMix RNG, no wall clock); tested headless in `tests/madero_tests.cpp` (`// ---- gameplay ----`). **Nothing here was run on a device: everything marked UNVERIFIED needs a device pass.**

## Markers the rules discover (by name prefix, at Play start or on `madero.scan`; no coordinates are hard-coded)
| Name | Meaning |
|---|---|
| `Pedido - <Nombre>` | restaurant pickup point (auto pick-up within 4 m of an accepted order) |
| `Entrega - <Lugar>` | delivery point (auto delivery within 4 m of a carried order) |
| `Taller - Tienda de equipo` | the shop (buying during a shift needs <= 10 m; between shifts it is open from anywhere) |
| `Mate NN` | mate pickup: +45 stamina, 120 s cool-down |
| `Postal - <Lugar>` | collectible postcard (12 expected): +$ 600, +$ 4.000 when complete |
| `Figurita NN` | collectible sticker (30 expected): +$ 150, +$ 6.000 when complete |
The Play start also reads `runSpeed` of the Player component as the reference speed for order timers. Without any `Pedido`/`Entrega` marker the Madero rules stay completely inactive (other projects are not affected).

## Shift
08:00 -> 22:00 (840 game minutes) over `shiftMinutes` real minutes (default 14: 1 s = 1 game minute; `madero.config`, or `minutes` in `madero.shift.start`). Play start loads the save, installs the HUD and auto-starts a shift (`autoStart`). Rush hours (12:00-14:30, 20:00-22:00): base pay x1.2 and offers appear 40 % faster. At 22:00 (or `madero.shift.end`) pending orders are lost (-10 rep each carried one), the goal is evaluated:
* goal reached: bonus 10 % of the goal, +15 reputation, day + 1 (day 5 completes the campaign, play continues with growing goals);
* failed: -10 reputation, same day again (new orders, the pesos earned are kept).
Goals (earnings of the shift, shop spending does not reduce them): 8.000 / 10.000 / 12.000 / 14.500 / 17.500, then +20 % of day 5 per extra day. Grade S/A/B/C/D = earned/goal >= 1.6 / 1.25 / 1 / 0.6 / below. Stopping Play abandons the shift (the wallet is saved, no day change).

## Orders
Board of `2 + tier + 1` offers (max 6), refilled every ~7 s, an unaccepted offer lasts 75 s. `madero.accept {id}` or `{slot}` (n-th offer on the board) reserves a bag slot (capacity 2, +1 per `mochila` level); you then have `45 s + 1.6 * distance / speed` to reach the pickup (else -5 rep). Picking up starts the order timer `20 s + 1.45 * d / (0.85 * runSpeed)` (d = pickup -> drop distance). Expiry: no pay, -20 reputation.
* Tier from stars (reputation / 100, start 100 = 1 star): tier 1 / 2 / 3 / 4 at 0-1 / 2 / 3 / 4-5 stars. Distance bands 40-170 / 80-260 / 140-380 / 200-700 m, fragile chance 0 / .25 / .3 / .35, hot chance .35 / .4 / .45 / .5, pay multiplier 1 / 1.15 / 1.35 / 1.6.
* Base = `(350 + 3.4 d) * tier * (fragile 1.2) * (hot 1.1) * (rush 1.2)`, rounded to $ 10.
* Tip = `0.6 * base * f + 0.25 * base (pedido intacto)`, `f = clamp((timeLeft/limit - 0.2) / 0.7, 0, 1)`; hot food: tip x `(0.4 + 0.6 * heat)` (heat falls to 0 in `1.3 * limit` seconds, slower with a bag, faster in rain); rain without a bag: tip x 0.85. Reputation per delivery +10, +5 intact, up to +5 for speed.
* Intact is lost by: `madero.bump` (collision), a fall faster than 9 m/s, sprinting for more than 8 s with a fragile order, a gull theft; non-fragile orders tolerate 2 bumps.

## Economy (pesos) and gear (`madero.shop.buy {id}`)
| id | levels / price | effect |
|---|---|---|
| `zapatillas` | $ 6.000, $ 16.000 | +10 % speed per level |
| `termo` | $ 5.000, $ 14.000 | stamina regen +35 % per level, 3 / 5 thermos charges per shift (`madero.mate.use`: +60 stamina) |
| `mochila` | $ 9.000, $ 22.000 | +1 simultaneous order per level, order does not get wet |
| `bici` | $ 28.000 | speed x1.6, no stamina, auto-mounted (toggle `madero.bike.toggle`); `madero.interior {on}` forces dismount (docks) |
Balance check (scripted courier, synthetic scene, see the test output): day 1 with the starting gear reaches the goal at ~17:00 game clock (about 9 real minutes); the simple bot reaches goals 1-3 of the campaign and struggles with 4-5 (they are the "stretch" days for a human who plans routes and uses upgrades). UNVERIFIED with real players and the real map (distances there decide everything: tune `kGoals`, `kTierMul`, the 3.4 pesos/m factor).

## Stamina
100, sprint (stick above the walk speed, or `madero.dev.sprint` headless) drains 16/s, regen 12/s (x termo); at 0 you walk until 25 is back (`PlayerRig::setSprintLock`); the rig speed scale is set every frame (`setSpeedScale`). Standing still never drains. The bike has no stamina.

## Reputation
0-500 points, stars = points / 100 (start 100). Delivery +10..20, shift goal +15, failed goal -10, expiry -20, lost/cancelled -5..-10, gull -10.

## Inputs for the ambient / map agents (Editor methods or the same-named actions)
```cpp
ed.maderoGullTheft();            // action madero.gull.theft   : steals the most recently picked order (hot first); 20 s to win the chase
ed.maderoGullReturned();         // action madero.gull.returned: chase won, order is back in the bag (no longer intact)
ed.maderoBridgeWarning(30.f);    // action madero.bridge {warn}: HUD shows "El puente abre en N s", counts down by itself
ed.maderoSetBridgeOpen(true);    // action madero.bridge {open}: flag only; the ambient agent owns the collider/animation
ed.maderoSetRain(true);          // action madero.rain {on}   : tip x0.85 without bag, 5 % slower, food cools faster
ed.maderoBump();                 // action madero.bump        : collisions with NPCs/props damage carried orders
ed.maderoClockHours();           // 8..22 game clock: drive the Environment time of day from this
ed.maderoShiftActive(); ed.maderoBridgeOpen();
```
`madero.status` also exposes what the gull needs: `stillSeconds` (time standing still), `carryingFood`, `bridgeOpen`. The rules never move objects: hiding collected postcards/stickers/mates, the gull, the bridge and the weather are the ambient/map side (use `madero.collection` and `madero.status.markers`).

## Actions (all return JSON with `ok`; errors have Spanish `error` text)
`madero.status`, `madero.scan`, `madero.shift.start {day?,seed?,minutes?}`, `madero.shift.end`, `madero.shift.summary`, `madero.orders`, `madero.accept {id|slot}`, `madero.drop {id}`, `madero.shop.list`, `madero.shop.buy {id}`, `madero.mate.use`, `madero.bike.toggle`, `madero.interior {on}`, `madero.collection`, `madero.events` (drains the event log: offer, accept, pickup, delivered, expired, gull.*, bump, mate, postcard, sticker, purchase, shift.*, bridge.*), `madero.save`, `madero.load`, `madero.reset`, `madero.hud.preset`, `madero.config {shiftMinutes,autoStart,shopNeedsNear,seed,offerEvery,refSpeed}`, panel `madero`. Headless/test helpers: `madero.dev.teleport {x,y,z,jump}`, `madero.dev.walkto`, `madero.dev.tick`, `madero.dev.sprint`, `madero.dev.give`, `madero.dev.set`.

## Save (`<project>/Madero/save.json`, version 1)
pesos, day, reputation, shifts, deliveries, lifetime, campaign flag, upgrade levels, postcard and sticker marker names. Written at shift end, on purchase, when Play stops and by `madero.save`; read at Play start and by `madero.load`. Wrong version / corrupt files are rejected without touching the state; numbers are clamped.

## HUD (`Hud/hud.json`, preset in `tools/madero/hud/hud.json`, generated by `madero.hud.preset`)
Screens `madero.main` (pesos, stars, stamina bar, mate, clock, goal, bridge warning, 4 order lines with distance + arrow glyph + timer, toast, buttons), `madero.board` (offers + "Aceptar"), `madero.shop`, `madero.summary`, `madero.collection`. Buttons use `hud.screen`, `madero.accept`, `madero.shop.buy`, `madero.mate.use`, `madero.bike.toggle`, `madero.shift.start`. Values come from the `hudLayout` panel (`values` + `markers`: projected order targets with `x`,`y` in 0..1, `onScreen`, `distance`, `arrow`). The iOS `GameHudView` does not draw `markers` yet and only shows 2 text lines per widget (UNVERIFIED on device; the arrow glyphs are text). Layouts already saved in a project are kept (`madero.hud.preset` replaces them).

## Not done / UNVERIFIED
No device run (Play on iOS, touch buttons, text sizes). Gull/bridge/weather behaviour is only an input here. Interior "no bike" rule needs the map to call `madero.interior`. Order counts/prices were tuned with a synthetic 400 x 300 m scene, not the real map.
