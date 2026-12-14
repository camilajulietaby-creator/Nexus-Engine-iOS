# Madero ambient life (editor/EditorMaderoAmbient.cpp, editor/MaderoAmbient.h)
Self-contained `MaderoAmbient` behind `Editor::ambient()` (lazy, Play only, inert if the scene has none of the markers below). `Editor::runFrame` calls `ambientTick`; `Editor::stop` calls `shutdown` (restores glow materials; everything created in Play vanishes with the play snapshot). All seeded (`seed`, xorshift streams per subsystem); tests call `tick(dt)` directly.

## Scene contract (object names)
| Name | Use |
|---|---|
| `Puente de la Mujer - tablero` / `- pivote` | deck rotates about Y around the pivot (max 85 deg, smootherstep over 8 s); kinematic body -> `setKinematicTarget`, else `setLocal` |
| `Puente - bloqueo apertura` | collider-only object; `visible`+`isTrigger` toggled: solid only while the bridge is open |
| `Gaviota nido NN` | gull nest marker: 2 gulls per nest (max 12) circle / land / take off (white squashed-sphere proxy) |
| `Peaton ruta NN`, `Trafico ruta A/B`, `Bote ruta NN` | a chain = parent with >=2 children (waypoints in child order), or several same-key objects. Peds ping-pong (loop if the ends are < 3 m apart), traffic/boats loop/ping-pong |
| `Farola*` | lamp posts (light pool at +4.2 m); `Ventanas*` + lamp materials get emissive at night |
Models (optional, in `assets/models/madero`): `npc_peaton_a..d.glb` (else `Block_Civil*.glb` bundled character, else box), `veh_*.glb` (names with `bus`/`colectivo` = buses, `bote`/`boat` = boats, else box proxies). Models face +Z; vehicle wheel spin is NOT animated.

## Systems
* **Time**: `setTimeOfDay(h)` (shift clock; call every frame or on change) switches the internal clock off (default 18:30 start, 1 h / 150 s); optional `setClockRate(h/s)`, else measured. Writes the Environment component (created "Ambiente Madero" if missing, lat -34.6, day 280, `autoAdvance=false`). `nightFactor()`: ramp 18:30-19:45 on, 05:30-06:45 off.
* **Lamps**: pool of <= `maxLampLights` (10) point lights moved to the nearest lamps (hysteresis, every 0.5 s); emissive glow via `setMaterialAsset` on lamp/window materials (restored at stop).
* **Weather**: `makeWeatherSchedule(seed,horizon)` clear -> overcast -> (65%: rain [30% storm: seeded lightning] -> overcast) -> clear, driven by play seconds. `isRaining()`, `rainIntensity()`, `wetness()`. Own small rain emitter (500 particles) following the player; wind written to the Environment. Wet look = Environment Rain preset only (no wet materials). `setWeather` pins the state, `setWeatherAuto(true)` resumes.
* **Bridge**: opens at every even game hour (period 2 h) for 90 s real time; `Warning` 30 s before (horn + `onBridgeWarning`), bell at open/close. `bridgeOpen()`, `bridgePhase()`, `secondsToNextChange()` (-1 if clock paused/unknown). A clock jump > 0.25 h past a slot skips it.
* **Gulls**: gameplay calls `setCarrying`, `setIndoors`. Standing still > 6 s (speed < 0.4 m/s) while carrying outdoors: each second 50% a gull swoops (<120 m); on contact `onGullTheft` + `gullHasItem()`; it flees (5.5 m/s, then 8.5) for 12 s; the player recovers the item by getting within 2.2 m (horizontal, after 0.6 s) -> `onGullResolved(true)`, else `false` (lost). Cooldown 25-40 s. `onGull(GullEvent)` gets every step.
* **Pedestrians**: pool <= 40 (default 30), active count = pool x density(hour); avoid the player (sidestep, slow), random idles, Walk/Idle triggers + Speed/GroundSpeed floats on the Animator. Waypoint walking only: **NavAgent is NOT used** (no navmesh guaranteed on the promenades). Traffic: kinematic movers, speed-limited by the gap ahead, random stops; 2 boats bobbing.
* **Audio** (`tools/madero/audio/gen_audio.py`, numpy only, deterministic, 4.1 MB, mono 22.05 kHz 16 bit): `amb_lapping/wind/rain/traffic` loops (2D sources, volume follows weather/time), `theme_milonga` (original D-minor milonga, 36.9 s loop), `gull_a/b/c`, `step_{brick,wood,grass}_1..3` (surface from a raycast name: Madera/Muelle/Pasarela/Puente = wood, Pasto/Cesped/Reserva/Tierra/terrain = grass), `bridge_bell`, `bridge_horn`, `pickup`, `success`, `fail`, `ui_click`. Files are copied on demand from `bundledAssetsRoot/audio/madero` to `Assets/Audio/Madero`. `playSound(name)` names: gull, bell, horn, pickup, success, fail, click, step_*, theme, lapping, wind, rain, traffic.

## Actions
`madero.ambient.status`, `madero.weather.set {state:clear|overcast|rain|auto}`, `madero.time.set {hours}`, `madero.bridge.set {state:open|close}`, `madero.gull.steal`, `madero.audio.play {name,volume}` (all JSON).

## Verification / UNVERIFIED
Tested on Linux (mock device, `madero_tests`, section `// ---- ambient ----`): schedule determinism, bridge timing/ease/collider, lamps within the pool, crowd budgets and finite positions, gull theft/recovery, WAV validity, 10 min @ 30 fps (~0.1 s CPU), Play/Stop integration. **UNVERIFIED**: everything visual (sky/sunset look, rain particles, emissive, lights), all audio content (nobody listened: only header, duration, peak, no clipping, RMS, loop seam checked), iOS audio backend, kinematic deck carrying riders, performance of skinned pedestrians on a phone.
