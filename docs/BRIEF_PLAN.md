# Project briefs: "work on the project while I am away"
Goal: you write a short brief (for example: *big buildings designed inside and out, windows, streets, a platform up to 2400 x 2400 m, trees, endless ocean around*) and the editor builds it without you.

What is realistic, in order:
1. **Brief file + `brief.run` action (editor, deterministic):** a JSON brief (size, density, building styles, tree density, ocean on/off, seed). The editor builds it in steps (like Auto-build) with Stop and progress, and is testable on the host.
2. **Scale:** 2400 x 2400 m = 53 x 53 city blocks (2809). Placing that many objects is impossible: it needs streaming (only the blocks near the player are loaded), instancing for trees and a far-LOD ring. Interiors multiply the cost, so they come only for the buildings near the player.
3. **Ocean:** a very large water plane that follows the camera (the water system already exists) plus a fog / horizon fade; the platform edge meets the sea.
4. **Claude as the unattended worker:** scheduled tasks can open this repo and continue the brief (build, test, commit, push) while you are away. The app on the phone cannot run an AI by itself (no API key / network service inside the IPA).
