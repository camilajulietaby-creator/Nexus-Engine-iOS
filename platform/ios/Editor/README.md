Stage 5 iOS editor UI (UNVERIFIED: never compiled). NXEditorBridge.{h,mm} wraps the C++ editor core (JSON in/out + gesture calls);
EditorViewController.swift renders panels from JSON (toolbar, viewport, hierarchy, inspector, assets, materials, scene, physics (Stage 6: play controls, stats, layers, collision matrix; also UNVERIFIED), console);
PropertyForm.swift builds controls from property descriptors. Target `NexusEditor` in ../project.yml. See docs/EDITOR.md.

Madero Express game mode (UNVERIFIED, never compiled): projects with project.json `kind: "madero"` (or the Madero template) open in `MaderoGameViewController` instead of the editor:
title screen (`MaderoTitleView`), scene build/load, straight into Play, native HUD (`GameHudView` + `MaderoStatusView` + `MaderoMarkersView`, data from panel `hudLayout`), touch controls (`MaderoControlsView`), pause menu (`MaderoPauseMenu`, includes "open in editor"). Swipe a game project row for "Editor". Needs C++ follow-up: `Editor::maderoFrame` must not run `abandon()` while Play is paused (see `MaderoGameViewController.realPause`).
