# Ghoul Ward - game design (original game, inspired by the "ghoul vs investigators" genre / Roblox-style anime RPGs)

Everything here uses ORIGINAL names and assets: it is not a copy of Tokyo Ghoul or Ro-Ghoul (names, characters, kagune names and maps stay out).

## What exists today (project "Ghoul Ward" in the Projects list: + > Ghoul Ward)
* 3 x 3 Tokyo-style city ward (9 blocks, 135 m), playable hero at the centre, five marker objects (hunting zone, investigator base,
  refuge cafe, black market, civilian spawn). Scene: Scenes/GhoulWard.nxscene.
* Nothing of the game rules yet: no hunger, no combat, no factions, no quests (listed below as the roadmap).

## Core loop (from the genre, simplified)
1. Choose a side: **Ghoul** (hunt, hide, grow) or **Investigator** (patrol, capture, protect).
2. Fight enemies and complete jobs for **yen**; yen buys gear and unlocks upgrades.
3. **Hunger** (ghouls): fills over time, forces you to hunt; low hunger weakens you. Refuge cafe = safe place to recover.
4. **Essence** (our name for the "RC cells" idea): a gauge that grows while fighting and decides the strength of your organ weapon.
5. Level up -> stats (health, speed, damage, stamina).

## Weapons (original)
* Ghoul **organ weapons**: Whip (mid range), Claws (fast), Shield (defence), Spikes (ranged). 3 stages each, stage unlocks with level + essence.
  Changing weapon resets essence (rebuild by fighting), like the genre.
* Investigator **tools**: baton, blade, riot shield, net launcher.

## Systems to build (in order)
1. Stats + hunger + essence + yen (C# scripts, HUD tab).
2. Melee combat with Punch / Kick / Hit / Death animations (pack NX_Pack1 already provides them).
3. NPC civilians and enemies (NavAgent + simple AI), spawns at the markers.
4. Factions and two bases; quests board.
5. Save/load of the character; shop; bosses; PvP later.
6. Bigger map (2400 x 2400 m with streaming, see BRIEF_PLAN.md).
