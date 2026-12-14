# MADERO ROYALE - Game Design Document (G01)
Original offline battle royale: 1 human + 29 bots (up to 63, `kMaxCombatants=64`), solo, arena = Puerto Madero (600 x 450 m). Inspired by the *genre* only (drop, loot, shrinking zone, last one standing). No Free Fire / Garena names, characters, art, UI or sounds. Spanish UI (rioplatense). Winner banner "¡CAMPEÓN DE MADERO!". All numbers here equal or extend `editor/RoyaleTypes.h` and `docs/ROYALE_DESIGN.md`; anything that needs a contract change is in `docs/game/CONTRACT_PROPOSALS.md` (CP-n). Balance numbers are checked by `tools/game/zone_sim.py` and `tools/game/ttk.py` (real output quoted below). No playtest exists yet: every tuning value is a hypothesis until M5.

## 1. Pillars
1. **Five-minute tension**: a full match lasts about 6.5 min (plane+fall ~40 s, zone timeline 325 s, end screen). Phone sessions, one-thumb-friendly pauses.
2. **Readable fights**: TTK 0.5-1.1 s at mid range, clear hit feedback, no hidden randomness beyond seeded spread. Skill = positioning and aim, not stat grind.
3. **Place makes the game**: diques, galpones, towers, the swinging bridge and the ships are landmarks that create loot tension and cover; the zone pushes people through them.
4. **Fair and deterministic**: seeded RNG; same seed + same inputs = same placement (testable). No wall clock.
5. **Friendly meta**: cosmetics-only progression, no real money, no gambling mechanics, no punishing streaks.

## 2. Core loop
Micro (60 s): look for loot -> pick a fight or avoid it -> heal/reload -> move with the zone.
Macro (match): choose the jump point -> land -> gear up (2 weapons, armor, heals) -> survive 5 zone phases -> win or die -> result screen (XP, coins, placement) -> daily missions / cosmetics -> next match.

## 3. Match flow (matches `MatchPhase` / `CState`)
| Stage | Rules |
|---|---|
| Idle/Lobby | `royale.match.start {seed,bots,difficulty,squadSize}`. Lobby shows daily missions, cosmetic preview, difficulty. Config: `MatchConfig` (bots 29, difficulty 0/1/2, zoneSpeed, lootBoost, fastDrop). |
| Plane | `PlanePath` crosses the map (speed 60 m/s, height 180 m, ~12.5 s over the 750 m diagonal). Player presses jump any time (`canJump`); bots jump on a seeded schedule spread over the path (so landings are spread out; `Aterrizaje NN` markers are bot hints). Player who does not jump is ejected at the path end. |
| Falling/Gliding | Dive speed ~35 m/s, steer; auto-open chute at 40 m (`dropChute`), glide ~6 m/s descent, 8 m/s forward. Landing spots near the plane line are crowded: that is the intended risk/reward. |
| Playing | Loot, fight, zone. Players have no downed state in solo: 0 hp = eliminated (`Downed` only in duo, wave 2). |
| Ended | Win when `aliveCount==1` (or human dead -> placement = alive+1, spectate optional later). Result: placement, kills, XP, coins. |
Hard cap (CP-2): match force-ended at 600 s with sudden death (final radius collapses to 2 m) so a test can never deadlock.

## 4. Arena and loot
Bounds `mapMin(0,0,0) .. mapMax(600,0,450)`. Markers per ROYALE_DESIGN: "Loot NN" >=120, "Loot Raro NN" >=20 (landmarks), "Aterrizaje NN" >=12, "Cobertura NN" >=60.
Density target: 120+20 loot points for 30 combatants = about 4.7 points per combatant; each point spawns 1-3 items (G04 sets the table). Normal points: rarity weights Common 60 / Uncommon 25 / Rare 12 / Epic 3. Rare points: 0 / 30 / 50 / 20. `lootBoost` doubles Uncommon+ weight. Corpses drop the victim's full inventory (`lootDropCorpse`). Ground loot never respawns.
Landmark risk map (design intent): Rare points in the museum ships, Puente de la Mujer mast, the twisted tower base, the largest galpón; the bridge opening (MADERO_DESIGN) is NOT used in Royale MVP (cut line).

## 5. Zone: 5 phases (numbers from ROYALE_DESIGN.md, verified)
| Phase | wait s | shrink s | end radius m | dmg/s | edge speed m/s (from R=300) |
|---|---|---|---|---|---|
| 1 | 60 | 40 | 220 | 1 | 2.00 |
| 2 | 45 | 30 | 140 | 2 | 2.67 |
| 3 | 40 | 25 | 80 | 4 | 2.40 |
| 4 | 30 | 20 | 40 | 7 | 2.00 |
| 5 | 20 | 15 | 10 | 10 | 2.00 |
Total 195 s waiting + 130 s shrinking = 325 s. Initial radius (not in the contract) = 300 m, centre = map centre (CP-1). Next centre chosen (seeded) uniformly inside the current circle with offset <= currentR - nextR. `ZoneWarn` event 15 s before every shrink; the HUD shows next circle. After phase 5 the 10 m circle holds at 10 dps (100 hp in 10 s) until the match ends.
**Simulation** (`python3 tools/game/zone_sim.py --n 600`, seed 1; bots placed uniformly in the circle, walk straight to the next centre, no fighting, 100 hp):
```
table=ROYALE startRadius=300.0 total timeline=325s (waits 195 + shrinks 130)
-- bot speed 4.0 m/s, reacts at shrink start      %die: 0.0 in all 5 phases (meanDmg 0.0, phase 2 5.5, p95 34.0)
-- bot speed 3.0 m/s, reacts at shrink start      phase 5: meanDmg 18.4, p95 91.0, 3.2 % die
-- bot speed 3.0 m/s, reacts at warning (-15s)    %die 0.0 everywhere (max meanDmg 3.6, phase 2)
RESULT: PASS (0 phase(s) with >5% of a competent bot dying to the zone alone)
```
Speed 4.0 m/s = `PlayerC::runSpeed` default in engine/world/World.h; 3.0 models a 1.33x detour around buildings.
Start-radius check (same sim): R0=250 makes phase 1 trivial (edge speed 0.75 m/s, nobody feels the zone); R0=375 (circumscribed) gives 3.88 m/s edge speed in phase 1, above a 3 m/s detouring bot, and 4.5 % deaths in phase 4 at 3.0 m/s. R0=300 is the compromise.
**Verdict: the phase table is not wrong; I keep it unchanged.** Constraints that follow: (a) bots must begin moving toward the next circle at the warning (15 s before shrink), never later (a bot at 3 m/s that waits for shrink start loses 3.2 % in phase 5, 18 hp on average); (b) the player's sprint/mate boost (5 m/s) is the safety margin; (c) the zone itself is not lethal to competent movers, so *encounters* come from the converging area, not from damage: final 10 m circle for 2-4 survivors is deliberately cramped. Risk: if M5 shows the average match ends with >3 survivors at phase 5, shorten phase 4-5 waits (tunable via `zonePhaseDef`, `zoneSpeed`).

## 6. Weapons (12, ids stable, order = ROYALE_DESIGN; table = `tools/game/ttk.py`)
Slots: `kWeaponSlots=2` firearms + Remo always available (CP-6). Ammo: Pistol, Smg, Rifle, Shotgun, Sniper (`kAmmoTypes=5`; Remo uses none). Damage model (hitscan): linear falloff 100 % at `falloffStart` to 50 % at `range`, 0 beyond; head = damage x headMult; pellets each apply `damage`.
| id | Name | Class | Rarity | dmg | head | rps | auto | mag | reload | range / falloff m | spread hip/aim deg | recoil | moveMult | pellets |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 0 | Pistola Costanera | Pistol | Common | 22 | 2.0 | 5.0 | no | 12 | 1.4 | 60/20 | 2.2/0.8 | 1.2 | 1.5 | 1 |
| 1 | Revólver Dársena | Pistol | Uncommon | 48 | 2.0 | 1.8 | no | 6 | 2.6 | 75/28 | 2.6/0.7 | 3.2 | 1.6 | 1 |
| 2 | Metralleta Dique | SMG | Common | 13 | 1.5 | 12 | yes | 35 | 2.3 | 50/16 | 3.4/1.9 | 1.1 | 1.6 | 1 |
| 3 | Compacta Madero | SMG | Uncommon | 9 | 1.5 | 17 | yes | 20 | 1.5 | 38/12 | 3.8/2.4 | 0.8 | 1.3 | 1 |
| 4 | Fusil Puente | Rifle | Common | 19 | 1.8 | 8.5 | yes | 30 | 2.3 | 120/40 | 2.8/0.9 | 1.6 | 1.7 | 1 |
| 5 | Carabina Reserva | Rifle | Rare | 34 | 2.0 | 3.2 | no | 15 | 2.2 | 160/60 | 2.4/0.5 | 2.4 | 1.8 | 1 |
| 6 | Fusil Ladrillo | Rifle | Epic | 26 | 1.8 | 6.5 | yes | 20 | 2.9 | 130/45 | 3.2/1.0 | 2.4 | 1.9 | 1 |
| 7 | Escopeta Galpón | Shotgun | Common | 12 | 1.5 | 1.1 | no | 6 | 3.2 | 32/9 | 5.5/4.2 | 6.0 | 1.3 | 8 |
| 8 | Doble Caño | Shotgun | Rare | 12 | 1.5 | 1.0 | no | 2 | 2.8 | 22/6 | 6.5/5.0 | 8.0 | 1.2 | 10 |
| 9 | Francotirador Faro | Sniper | Rare | 85 | 2.5 | 0.9 | no | 5 | 3.4 | 320/150 | 4.5/0.12 | 5.0 | 3.0 | 1 |
| 10 | Ballesta Fragata | Sniper (bolt) | Epic | 120 | 2.0 | 0.6 | no | 1 | 2.4 | 220/100 | 3.5/0.2 | 4.0 | 2.5 | 1 |
| 11 | Remo | Melee | Common | 30 | 1.0 | 1.6 | no | - | - | 2.2 | - | - | 1.0 | 1 |
`python3 tools/game/ttk.py --emit-cpp` prints the same table as `WeaponDef` initialisers for R04.
**TTK output (real, 100 hp target, ideal hits unless stated)**
```
weapon              ideal@8m  @mid   @edge  acc55%@mid | head@8m | armor3@8m | sust.DPS
Pistola Costanera     0.80    1.20   1.60     2.35     |   0.40   |   1.80   |  69.5
Revólver Dársena      1.11    1.11   1.67     2.47     |   0.56   |   2.22   |  48.5
Metralleta Dique      0.58    0.83   1.17     1.58     |   0.42   |   1.25   |  87.2
Compacta Madero       0.65    0.82   2.68     3.05     |   0.41   |   2.79   |  67.3
Fusil Puente          0.59    0.82   1.06     1.59     |   0.24   |   1.18   |  97.8
Carabina Reserva      0.62    0.94   1.56     1.96     |   0.31   |   1.56   |  74.0
Fusil Ladrillo        0.46    0.77   1.08     1.52     |   0.31   |   1.08   |  87.0
Escopeta Galpón       0.91    2.73   9.56     8.90     |   0.00   |   1.82   |  66.6
Doble Caño            1.00    4.80  15.40    10.05     |   0.00   |   4.80   |  50.0
Francotirador Faro    1.11    1.11   2.22     2.93     |   0.00   |   2.22   |  47.5
Ballesta Fragata      0.00    4.07   4.07     9.19     |   0.00   |   4.07   |  29.5
Remo                  1.88    1.88   1.88     3.92     |   1.88   |   3.75   |  48.0
median ideal TTK @8m = 0.72 s;  RESULT: PASS (no unexpected outliers)
```
Flagged outliers and decision: **Ballesta Fragata** one-shots unarmored body (designed: Epic, mag 1, 0.6 rps; armor 3 forces 2 shots = 4.07 s incl. reload). **Revólver Dársena** (+54 % TTK, but 2-shot headkill 0.56 s) and **Francotirador Faro** (+54 %, 2 body shots, useless <10 m) are skill/role weapons, accepted. **Doble Caño** one-shots only at <=6 m with all pellets (mag 2, 22 m range, 4.8 s at mid range). **Fusil Ladrillo** is the fastest sustained rifle (0.46 s), gated by Epic rarity (3 % normal / 20 % rare points). The script's pellet hit fractions (0.7 close, 0.5 mid, 0.3 edge) are assumptions, not measurements; verify with real spread in M3. Compacta Madero collapses at range (2.68 s @edge) on purpose. Sniper vs armor uses the rules in s8.

## 7. Item rarity
Common (white) / Uncommon (green) / Rare (blue) / Epic (purple) = `Rarity`. Weapon rarity is fixed per weapon (table above). Ammo, heals, gadgets: Common unless noted. Colour is never the only cue (s14). Rarity weights: s4. Attachments (`ItemKind::Attachment`) are cut from MVP (CP-7).

## 8. Healing, armor, gadgets
| Item | Effect | Use time | Limit |
|---|---|---|---|
| Venda (bandage) | +15 hp, up to max 75 hp | 2 s | stack 5 |
| Botiquín (medkit) | +60 hp (up to hpMax 100) | 5 s | stack 2 |
| Mate energético | +25 hp over 4 s and +15 % move speed for 8 s (CP-8) | 4 s | stack 3 |
Using slows the player to walk speed; the action is cancelled by taking damage (design: heals are risky mid-fight). Armor 1/2/3: absorbs 30/50/70 % of body damage until armor hp 50/75/100 is gone (the absorbed part is subtracted from armor hp). Helmet 1/2/3: absorbs 30/50/70 % of headshot damage until helmet hp 30/50/70 is gone. Equipping a higher level replaces; same level swaps hp. Values live in `ttk.py` (ARMOR_*/HELMET_*) and are used for the armor3 column above.
Gadgets (`GadgetDef`, stack 3 each, proposed values, G06 may tune): **Granada de fragmentación** fuse 2.5 s, radius 6 m, damage 90 at centre falling to 20 at edge (no wall penetration), cooldown 1 s. **Humo** fuse 1 s, radius 7 m, 12 s, blocks bot line of sight. **Aturdidora** fuse 1.5 s, radius 12 m, 3 s blind/deafen (photosensitivity option: white flash becomes a soft grey fade). **Barrera rápida** deployable wall 3 x 2 m, 150 hp, 20 s.

## 9. Bot difficulty tiers (proposal, owners R07/R08)
`Combatant::difficulty` 0/1/2. Mix of the 29 bots per match setting (deterministic from seed): Easy match 60/35/5 %, Normal 30/50/20, Hard 10/40/50 (easy/normal/hard bots).
| Parameter | Easy | Normal | Hard |
|---|---|---|---|
| reaction to seeing enemy | 0.90 s | 0.55 s | 0.30 s |
| aim error at 30 m (deg, 1 sigma) | 6.0 | 3.5 | 1.8 |
| tracking speed | slow, no lead | lead for walking targets | full lead |
| engage range | <= 50 m | <= 90 m | <= weapon range x 0.8 |
| reacts to zone | at shrink start (may take damage) | at warning | warning + 5 s early |
| uses heals | below 30 hp, in cover only | below 50 hp | below 60 hp, retreats first |
| uses gadgets | never | frag only | frag/smoke/flash |
| looting | nearest item | by rarity | by rarity + armor first |
| strafe/cover | none | cover when hit | peek, cover, flank |
Rules for all tiers: they see only through `botSees` (no wallhack, no knowledge of the player's position outside line of sight/hearing 40 m for shots), move at <= 4.0 m/s (sprint 5.0 with stamina-free cap of 6 s), never exceed human damage output. A hard bot must not feel unfair: reaction floor 0.30 s.

## 10. Progression / meta (wave 2, owner R13)
XP per match: `20 + 15 x kills + 2 x (30 - placement) + (won ? 100 : 0)`; coins = floor(xp / 2). Level n -> n+1 costs `100 + 25n` XP. Level and coins unlock **cosmetics only**: parachute colours, plane trails, outfits (colour variants), emotes, victory poses. Prices fixed and visible; **no real-money purchases, no ads, no loot boxes, no random-reward purchases, no timers pushing return, no login-streak penalties**. Daily missions (3 per day, e.g. "Conseguí 2 bajas", "Quedá entre los 10 primeros", "Curate 100 hp") give coins; skipping a day costs nothing. Everything stays on-device; save round trip tested (M6). No power items exist in meta: weapons, armor and heals are found only in the match.

## 11. Controls (touch, `RoyaleControlsView`, owner G06)
Left thumb: virtual joystick (move, push-to-sprint). Right thumb: drag anywhere = look; Fire button (large, bottom right), Aim toggle (hold or toggle option), Jump (also plane jump/chute), Crouch, Reload, Weapon switch (2 slots + Remo), Heal quick-use (cycles available: Venda -> Botiquín -> Mate), Gadget throw (button cycles type), Pickup (auto-pickup radius 1.2 m for ammo; weapons/armor need tap on the nearby list, <=3 m), map/minimap. Aim = camera forward. Optional light aim assist (angle snap <= 3 deg, off by default for hard). Layout: size and opacity sliders, left-hand mode, buttons draggable. Minimum touch target 48 pt; 60 fps target; any action reachable by two thumbs without leaving the look area.

## 12. Accessibility
Rarity also encoded by shape/icon letter (C/U/R/E), not only colour; colour-blind palettes (deuteranopia/tritanopia). Text scale 100-150 %. Directional damage and footstep indicators on screen (visual substitute for audio) and optional subtitles for key events. Reduce motion (no screen shake, softer flash), photosensitivity mode for the Aturdidora and explosions. Haptics toggle. Auto-fire option (fires when the reticle is on an enemy), toggle-aim, one-handed layout, high-contrast HUD. Spanish text, short sentences.

## 13. Scope cut lines
**MVP (must ship, M1-M5)**: solo vs 29 bots, plane + parachute, 5 zone phases, 12 weapons, ammo, 3 heals, armor+helmet, 4 gadgets (frag and smoke may slip to M6 if schedule demands), 3 bot tiers, HUD + touch controls, kill feed, result screen, determinism and headless tests.
**Wave 2**: duo/squad (downed, revive, pings), XP/coins/cosmetics/missions, spectate after death.
**Cut / later**: attachments, vehicles, bridge-opening hazard, weather, multiple maps, online play, replays, bot voice lines, prone, ladders/ziplines.
Cut order under time pressure: gadgets (barrier first) -> Epic weapons' special loot spots -> tiers collapse to 2 -> mate boost.

## 14. Risks
| Risk | Impact | Mitigation |
|---|---|---|
| Bot AI too weak/strong or stuck on geometry | no fun / test fails | stuck detector + timeout teleport-to-zone in headless test; tier table tunable; M5 win-rate check |
| 30 combatants raycasting on iPhone | frame time | hitscan only, bot think at 5-10 Hz, LOD far bots, budget in M4 test (<2 ms CPU per tick headless average, to be measured) |
| Touch aiming difficult | frustration | aim assist, auto-fire, sensitivity sliders, low TTK variance |
| Map (G04) scene not ready/object cap 1500 | blocked | mapCollect fallback grid markers for tests |
| Contract drift between 14 agents | integration bugs | CP list, only lead edits RoyaleTypes.h |
| Metal/Swift not verifiable here | UNVERIFIED | state it in every report; logic tested on Linux mock |
| Balance numbers untested | wrong TTK | scripts + headless sims, flagged as hypothesis |
| Match too short/long | pacing | `zoneSpeed`, table in one place |

## 15. Milestones and automated test criteria
Test names are proposals for the `royale_tests` ctest target (headless, mock device, Linux).
| M | Content | Automated criterion |
|---|---|---|
| M1 Skeleton | match lifecycle, map markers, plane/drop, zone, actions registered | `royale_m1`: start with seed 1 + 29 bots, tick 60 s at dt 1/30: no NaN in any pos/hp, 30 combatants spawned, zone radius monotonic non-increasing, every `royale.*` action returns `{ok:...}` for hostile JSON (missing/NaN/huge/wrong-type fields) without crash. |
| M2 Loot + inventory | loot build, pickup, weapons table, reload, heals, armor | `royale_m2`: >=120 normal + >=20 rare loot items built; `weaponDef` ids 0..11 match this GDD table (keys, damage, mag); pickup/drop/switch conserve item counts; armor absorption unit test matches s8 numbers (armor3 + 100 raw -> 30 hp loss, armor hp 100 -> 30). |
| M3 Combat | hitscan, damage, falloff, kill feed, down/eliminate | `royale_m3`: scripted shooter vs target at 8 m reproduces `ttk.py` shot counts for all 12 weapons (e.g. Fusil Puente 6 shots, Ballesta 1 shot); kill feed entry per elimination; placement values unique 1..N. |
| M4 Bots | brain + skills, tiers, zone awareness | `royale_m4`: 30-combatant sim runs until `Ended` within 600 s of match time, no stuck bot (no bot moves <1 m in 20 s while alive and outside combat), no zone deadlock, bots alive outside zone never exceed damage ticks of table; zone_sim PASS logic mirrored. |
| M5 Full match + HUD data | end-to-end, determinism, tiers | `royale_m5`: same seed run twice -> identical placement list and kill counts; 3 different seeds finish; hard-vs-easy bot 1v1 sim (200 duels): hard wins >=65 %; status JSON has all fields of ROYALE_DESIGN. |
| M6 Meta + polish | XP/coins/cosmetics save, accessibility options, perf | `royale_m6`: meta save/load round trip byte-identical; XP formula test; no purchase API exists that takes currency other than coins (grep test); headless average tick cost recorded and below the M4 budget. |
Swift HUD/controls and visuals: UNVERIFIED on Linux (no Xcode); verified only through the JSON contract.

## 16. Open questions for the lead
See CONTRACT_PROPOSALS.md. Playtest feedback is required before locking any number in s5-s9.
