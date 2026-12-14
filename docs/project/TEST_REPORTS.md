# TEST REPORTS (aggregated by the lead from docs/project/reports/*.md and executed runs)
## Baseline (executed by the lead)
- ctest (Release, g++ 13): 26/26 pass after merging the Madero modules; total 51.5 s excluding `editor`.
- editor_tests: pass, 7 m 18 s (fuzz 600 steps, 0 violations). Before the O(n^2) fix in `World::worldMatrix` callers it did not finish in 10+ minutes.
- madero_tests: pass (map 618 objects, 0 proxies, gameplay bot 5 shifts, ambient soak).
## Known gaps in testing
- No sanitizer run on the Madero modules yet; no TSan run; no code coverage; the Metal/GPU path has no executed test; scripting is tested against a native stand-in, not C#.
