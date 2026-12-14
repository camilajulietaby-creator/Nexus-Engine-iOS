# Madero Royale - UI y UX (G06)
Owner: G06. Data: `royale.status` (C++ `editor/EditorRoyaleHud.cpp`), views: `platform/ios/Editor/Royale*.swift` (compile UNVERIFIED until the macOS CI runs). All text is Spanish rioplatense (voseo). Landscape only. All sizes are points.

## Screens and flow
1. **Lobby** (`RoyaleLobbyView`): "MADERO ROYALE", status line, `Jugar` (56 pt high), `Volver` (48 pt). Card width min(360, screen - 40).
2. **Avion** (phase `plane`): banner "Saltá cuando quieras", hint "Tocá SALTAR para tirarte"; minimap shows the plane and its dashed path; only SALTAR (and pausa) controls are visible.
3. **Paracaidas** (me.state `falling`/`gliding`): hint "Planeá hacia tierra"; SALTAR toggles the parachute (`royale.jump`).
4. **Partida** (phase `playing`): full HUD + controls. Zone card turns orange 15 s before a shrink, red when outside ("¡Estás fuera de la zona! -N por segundo").
5. **Caido** (me.state `downed`): "¡Caído!" in the vitals text, hint to wait for a revive.
6. **Resultados** (phase `ended`, `RoyaleResultView`): "¡CAMPEÓN DE MADERO!" (gold) when `result.won`, otherwise "Fin de la partida"; placement `#N`, bajas, XP, monedas, duracion; `Jugar otra vez` (52 pt) and `Salir` (48 pt).
7. **Pausa**: reuses `MaderoPauseMenu` (Reanudar, calidad, editor, salir). Soft pause by default (`RoyaleGameViewController.realPause = false`).

Flow: lobby -> `play.start` -> `royale.match.start {seed,bots:29,difficulty:1,squadSize:1}` -> plane -> playing -> ended -> `Jugar otra vez` (`royale.match.stop` + start) or `Salir` (`royale.match.stop`, `play.stop`, dismiss).

## HUD layout (safe-area aware; x/y from the safe area edges)
| Element | Position | Size |
|---|---|---|
| Minimapa (north up, zone ring cyan, next ring white, plane path dashed, me = gold arrow, loot dots, rare = purple, allies green) | top-left, inset 12 / 8 | 124 x 124 (104 on screens shorter than 400 pt) |
| Vivos / Bajas card | under the minimap | 124 x 40 |
| Zone card (timer + distance) | top centre, y = 8 | min(260, free width) x 42 |
| Kill feed (last 5, newest on top, 12 pt) | top-right under the pause button | 230 x 84 |
| Pause button | top-right, inset 12 / 8 | 44 x 44 |
| Banner (30 pt heavy) + hint (15 pt) | 28 % of the height, centred | free width x 40 / 24 |
| Pickup prompts (max 3 buttons) | centre column above the vitals card | 240 wide, 44 high each, 6 gap |
| Vitals card (hp bar 12, armor + helmet bars 8, text, heal counts) | bottom centre, above the weapon card | max(180, centre column up to 300) x 62 |
| Weapon card (name coloured by rarity, mag / reserve, slot, reload or use progress bar) | bottom centre, bottom inset 16 | same width x 58 |

Rarity colours: common white, uncommon green #34c759, rare blue #4aa3ff, epic purple. Low hp (< 30 %) turns the bar red.

## Touch layout (right-handed default; the cluster is anchored to the FIRE button centre)
- **Stick** (left): 150 x 150 (130 when the screen is shorter than 400 pt), 20 pt above the bottom safe area, 24 pt from the left safe edge. Magnitude < 0.08 = dead zone; full deflection = run.
- **FUEGO**: 88 pt (78 compact), 24 pt from right/bottom safe edges; hold = `royale.fire {down:true}`, release/cancel = `{down:false}`.
- **SALTAR** 62, **APUNTAR** 58 (toggle, `royale.aim {on}`), **RECARGAR** 54, **AGACHAR** 54 (toggle, `royale.crouch {on}`), **CAMBIAR** 48 (`royale.switch {slot}`), **USAR** 52 (`royale.pickup {index}`), **CURAR** 50 (`royale.use {kind:2,ref}`), **GRANADA** 46 (`royale.throw {gadget}`; the first available of frag, humo, flash, barrera).
- **Look**: one-finger drag anywhere on the 3D view that is not a control.
- Every button is >= 44 pt (Apple minimum) except none; GRANADA at 46 is the smallest. Buttons have haptic feedback on touch down.

## Accessibility
- Every control and HUD value has a Spanish `accessibilityLabel`; the results card posts `screenChanged` to the title.
- Haptics mirror audio: baja = success, zone warning = warning, caido = error.
- Colour is never the only signal: the zone state is also text ("¡Estás fuera de la zona!", "A 80 m de la zona"), rarity is in the name, low hp is in the text.
- Text uses semibold/heavy weights over translucent dark cards (contrast >= 4.5:1 for white text); fonts shrink (`adjustsFontSizeToFitWidth`) instead of truncating.
- Dynamic Type is NOT supported in the HUD (fixed-size game layout); the pause menu and alerts use system text.

## Safe areas
Every view lays out from `safeAreaInsets` (notch, Dynamic Island, home indicator). The look area ignores insets (the whole 3D view). On iPad the same layout is used, centred columns cap at 300 pt.

## Known limitations
Left-handed mirror, fire-button position editing and aim-assist are not implemented. Minimap is not rotating. Bots are never drawn on the minimap (no wallhack). Compile of all Swift is UNVERIFIED.
