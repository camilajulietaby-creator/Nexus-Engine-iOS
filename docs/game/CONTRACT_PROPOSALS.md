
## G06 (HUD) proposals / assumptions
1. `PlanePath::t`: G06 assumes metres flown (progress = t / length). If R02 uses seconds or a 0..1 fraction, tell G06 (one function `planeProgress` in EditorRoyaleHud.cpp) or add a doc line to RoyaleTypes.h.
2. `Zone::phase` / `phaseT`: G06 computes `zone.secsLeft` as (shrinking ? shrinkSec of def(phase-1) : waitSec of def(phase)) - phaseT, clamped at 0, 0 on `finalPhase`. Proposal: R03 documents the exact phase indexing, or adds `float secsLeft` to `Zone`.
3. `royale.match.status` (R01) should return `hudStatus(ed,m)` unchanged (it is already the complete schema incl. `ok`), optionally adding keys. Extra keys by G06: me.{armorLevel,helmetLevel,fwdX,fwdZ,ammo,crouching,aiming}, zone.{clock,playerDist,inside,warn,finalPhase,distToNext}, plane.{startX..progress}, minimap.{u,v per marker, zone, nextZone, plane, bounds}, texts.{banner,hint,zone,alive,kills}, result.{title,duration}.
4. `result.xp` / `result.coins`: read from `metaStatus(ed)` key `lastResult.{xp,coins}` (or top level `xp`/`coins`); R13 please provide it, otherwise they show 0.
5. Actions the Swift controls call with arguments not in ROYALE_DESIGN.md: `royale.pickup {index}` (optional; index into Match::items), `royale.throw {gadget:0..3}` (index frag, humo, flash, barrera), `royale.use {kind:2,ref:0..2}`. R10/R06 please accept these.
6. `events` in the status is the last 1.5 s of `Match::events` (hudStatus is const and cannot drain); Swift de-duplicates by type/t/a/b.
