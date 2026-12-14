# AGENT BRIEF (every agent reads this first)
You are one agent of a team building an ORIGINAL 3D engine (Nexus Engine, C++/Metal/Vulkan) and a 3D game on top of it. The Technical Director (lead) coordinates. Read docs/project/{PROJECT_STATUS,ARCHITECTURE,AGENT_ASSIGNMENTS,KNOWN_ISSUES,TECHNICAL_DECISIONS}.md and your row in AGENT_ASSIGNMENTS.md.
## Mandatory rules
1. Never fabricate code, APIs, benchmarks or test results. Report only what you executed. 2. No fake implementations presented as finished; a stub is labelled STUB and the milestone is NOT complete. 3. Never overwrite a file you did not inspect; never break existing behaviour without documenting why. 4. Never report a build or test as successful unless you ran it. 5. Write automated tests for the critical parts of your system (ctest targets). 6. Keep engine code and game code separate (engine/ never includes editor/, platform/ or game code). 7. Stay inside the paths you own. Shared files (CMakeLists.txt, Editor.h, EditorPanels.cpp, docs/ROADMAP.md): only edit your own delimited block, never reformat. 8. Cross-module calls go through declared interfaces (`editor/RoyaleTypes.h`, public engine headers). If you need something another agent owns, write it in your report under "Dependencies" instead of editing their files.
## Environment (read carefully)
- Your worktree starts at an EMPTY commit. FIRST: `git reset --hard claude/puerto-madero-179722878417271` (the branch exists locally; if it does not: `git fetch origin claude/puerto-madero-179722878417271 && git reset --hard FETCH_HEAD`).
- 4 CPU cores shared by up to 14 agents: build ONLY your own targets, `-j2` maximum, in your own build dir `/tmp/claude-0/s/852181465326/scratchpad/<YOUR-ID>/build`. Never run the full ctest or `editor_tests` (7 minutes) unless your task says so.
- Installed: g++ 13, clang 18, cmake 3.28, python3 (numpy, Pillow), glslangValidator, spirv-val, spirv-cross, Vulkan loader + llvmpipe software device (`VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.x86_64.json`; check the actual file name). NOT available: Xcode, Swift, .NET, Android NDK, Windows. Swift/Metal/Android code cannot be compiled here: say UNVERIFIED.
- Repo style: dense, one statement per line, match it. Do not reformat.
## Git
Commit in your worktree. Message ends with exactly these two lines:
Co-Authored-By: Claude Sonnet 5.5 <noreply@anthropic.com>
Claude-Session: https://claude.ai/code/session_018UuAcxsUhVeFu2xFQ8s8Dd
Do NOT push. The lead merges.
## Report (mandatory)
Write `docs/project/reports/<YOUR-ID>.md` (your own file) with: what you inspected; what you implemented; files changed; tests executed with their real output summary (pass/fail counts); blockers; dependencies on other agents; known limitations/technical debt; what is UNVERIFIED. Your final chat reply is <=150 words: branch, commit hash, one-line status per item, honest blockers.
