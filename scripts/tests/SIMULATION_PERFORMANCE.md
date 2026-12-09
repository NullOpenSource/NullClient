# Simulation performance audit

Run `./scripts/test_null_aim.ps1 -BuildDirectory build -Probe godmode -SimulationPerformance`.

This uses real client physics, 128 input branches replayed twice, 16 ticks per branch, and 1/16/64 characters. The two passes compare every character's network physics state (62,208 checks). The snapshot initializes sparse switch timers exactly as production does. No runtime instrumentation or gameplay behavior is added.

Observed on the development machine (microseconds; one run, not FPS):

| Characters | Switches | Copy median | Copy p95 | Whole branch median | Whole branch p95 |
| --- | --- | --- | --- | --- | --- |
| 1 | 0 | 0.4 | 1.0 | 41.0 | 77.8 |
| 1 | 255 | 14.2 | 26.9 | 62.7 | 115.3 |
| 16 | 0 | 3.6 | 8.6 | 405.7 | 746.0 |
| 16 | 255 | 20.8 | 39.5 | 437.8 | 765.0 |
| 64 | 0 | 19.8 | 38.9 | 3029.0 | 4912.2 |
| 64 | 255 | 66.7 | 157.4 | 3536.2 | 5447.6 |

Findings:
- Copying switch-heavy worlds remains a measurable cost even after timer scanning was fixed. CopyWorld copies all switch/team states on every rewind; do not skip states without tracking changes correctly.
- At 64 characters, physics dominates this workload. An entity allocation pool alone cannot remove most of the cost.
- CopyDetached preserves prediction links and detaches clone links to avoid stale-pointer writes. Replacing it or reusing entities requires explicit lifecycle and checkpoint tests.
- Next candidates: measure character interaction/collision phases; examine immutable switch snapshots plus per-branch changes, with exact timer, team, checkpoint and reset coverage. Neither is implemented yet.

Limits: synthetic map with a floor, no projectiles or switch tile activation in this workload. Repeatability is not evidence that a decision is optimal. Does not run the full Godmode search, rendering, networking, real PvP or a recorded server replay. Timing includes OS scheduling noise; repeat on the same machine before comparing builds. No timing threshold makes CI pass/fail. Existing separate regression tests cover switch activation and other survival cases.
