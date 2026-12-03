Stage 5 iOS editor UI (UNVERIFIED: never compiled). NXEditorBridge.{h,mm} wraps the C++ editor core (JSON in/out + gesture calls);
EditorViewController.swift renders panels from JSON (toolbar, viewport, hierarchy, inspector, assets, materials, scene, physics (Stage 6: play controls, stats, layers, collision matrix; also UNVERIFIED), console);
PropertyForm.swift builds controls from property descriptors. Target `NexusEditor` in ../project.yml. See docs/EDITOR.md.
