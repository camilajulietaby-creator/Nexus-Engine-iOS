| Module | Files | Includes (module (#include lines)) | Included by |
|---|---|---|---|
| animation | 19 | assets (2), core (6), physics (1), render (1), world (1) | editor, scripting |
| assets | 16 | core (4), render (1), rhi (1) | animation, editor, modeling, physics, platform/ios, render, terrain, vegetation, world |
| audio | 7 | core (3), world (1) | editor, environment, platform/ios, scripting |
| core | 16 | - | animation, assets, audio, editor, environment, navigation, particles, physics, platform/ios, render, scene, scripting, terrain, vegetation, water, world |
| editor | 42 | animation (5), assets (1), audio (1), core (22), environment (3), modeling (1), navigation (1), particles (1), physics (2), render (2), scripting (2), terrain (1), vegetation (2), water (3), world (4) | platform/ios |
| environment | 5 | audio (1), core (1), particles (2), render (3), terrain (1), vegetation (2), water (1), world (2) | editor, scripting |
| modeling | 2 | assets (1) | editor |
| navigation | 4 | core (1), physics (1), world (1) | editor, scripting, terrain |
| particles | 7 | core (2), render (4), world (3) | editor, environment, scripting |
| physics | 19 | assets (2), core (5), render (1), world (1) | animation, editor, navigation, scripting, terrain, vegetation, water |
| platform/ios | 18 | assets (3), audio (1), core (6), editor (1), render (3), rhi (1), scene (1), world (1) | - |
| render | 25 | assets (4), core (9), rhi (4), scene (1) | animation, assets, editor, environment, particles, physics, platform/ios, terrain, vegetation, water, world |
| rhi | 1 | - | assets, platform/ios, render |
| scene | 2 | core (1) | platform/ios, render |
| scripting | 8 | animation (1), audio (1), core (4), environment (1), navigation (1), particles (1), physics (2), terrain (1), vegetation (1), water (1) | editor |
| terrain | 6 | assets (3), core (5), navigation (1), physics (2), render (1), world (1) | editor, environment, scripting, vegetation, water |
| vegetation | 6 | assets (2), core (1), physics (1), render (1), terrain (1), world (2) | editor, environment, scripting |
| water | 5 | core (1), physics (1), render (1), terrain (1), world (2) | editor, environment, scripting |
| world | 9 | assets (1), core (7), render (1) | animation, audio, editor, environment, navigation, particles, physics, platform/ios, terrain, vegetation, water |

Cycles (strongly connected components): assets <-> render

Scanned 217 files, 408 resolved project includes, 0 unresolved.
