# 17 — Sprint 1.5 Completion Report (`m02_rules_engine` + `m03_ball_physics` 2D Lite)

**Sprint:** **1.5 — Layer A Foundation Completion (`m02_rules_engine` + `m03_ball_physics` 2D Lite)**
**Completion Date:** 31 December 2026
**Status:** **COMPLETE & VERIFIED — Stopping cleanly before Sprint 1.6.**
**Scope Check:** **Zero** `m04_match_sim`, scorecards/Player of the Match, tactical match AI, `m09_replay_diag`, `m08_save_serializer`, CLI/2D UI, Unreal Engine 5, 3D aerodynamics, DRS, weather/DLS-alternative, or Test-match code was started.

---

## 1. Pre-Implementation & Baseline Verification

- **Project directory:** `C:\Users\HP\Desktop\play\CricketLegends`
- **Branch:** `main`, matched `origin/main` at Sprint 1.4 commit `d6403423929ab1dc4c1310060d585b8e9bbac94a`.
- **Preserved unchanged:** `core/m01_core_types/*`, `core/m06_career_world/*`, `core/m05_auction_engine/*`, `core/m07_ai_decision_core/*`, `data/localization/en_keys.json`, all JSON schemas/sample data, Phase 0–1.4 docs (`01`–`15`), and both root PDFs.

---

## 2. Implemented Modules & Architecture

Both modules are **independent Layer A static C++20 libraries** linking **only `cl::m01_core_types`** (zero cross-coupling between `m02` and `m03`), enforcing:

> **Physics proposes; rules dispose.**

### 2.1 `m02_rules_engine` (`cl::m02_rules_engine`, `namespace cl::rules`)
- Pure, stateless **MCC Laws 2026** in-match rules interpreter (explicitly does **not** duplicate `m06_career_world` team/squad/Playing XI/substitute/reserve validation).
- Validates `mcc_edition` and `ball_size` (`1` Men / `2` Women / `3` Junior).
- Resolves delivery legality and extras (`None`, `Wide`, `NoBall`, `Bye`, `LegBye`) with configurable penalty runs, zero batter-run credit on `Wide`/`Bye`/`LegBye`, and separate **overthrow vs. misfield** tracking without double-counting.
- Enforces **no-ball & free-hit carryover chains** (wides and consecutive no-balls during an active free hit preserve free-hit status until a legal ball completes it).
- Enforces dismissal legality (`Bowled`, `Caught`, `Lbw`, `RunOut`, `Stumped`, `HitWicket`):
  - `NoBall` / active free hit: suppresses bowler-credited dismissals with explicit reason keys; keeps `RunOut` legal (`credit_bowler_wicket = false`).
  - `Wide` (non-free-hit): allows `Stumped`, `HitWicket`, and `RunOut`; blocks `Bowled`/`Caught`/`Lbw`.
  - `Bye`/`LegBye` (non-free-hit): allows `RunOut`, `Stumped`, and `HitWicket`; blocks `Bowled`/`Caught`/`Lbw`.
- Implements **strike rotation including MCC 2026 Law 18.11** (new batter always takes strike on `Caught` mid-over regardless of crossing; ends swap at end of over), plus accurate `RunOut` crossing placement for striker vs. non-striker.
- Implements powerplay window checks, bowler max-over and consecutive-over eligibility checks, innings/match termination (`AllOut` including 2-wicket Super Over, `OversComplete`, `TargetChased`, `WinByRuns`, `WinByWickets`, `Tie`), Super Over eligibility and repeat-nomination lockouts with safe tiny-squad fallback flag (`used_repeat_fallback`), and **Net Run Rate (NRR)** math using legal-ball fractional overs and **full-overs denominator when all out**.
- Explicit validation errors via `cl::core::Result<T>` for negative runs, invalid presets, out-of-range ball indices, conflicting boundaries, bat runs on `Wide`/`Bye`/`LegBye`, extra runs on `None`, non-striker non-`RunOut`, and NRR division-by-zero cases.

### 2.2 `m03_ball_physics` (`cl::m03_ball_physics`, `namespace cl::physics`)
- Pure, stateless **2D Lite** calibrated ball, pitch-wear, and bat-contact kernel behind a **fixed-timestep-ready interface** (`step_delivery_fixed(..., dt_sec = 1.0 / 120.0)`).
- Strict numerical guards rejecting non-finite (`NaN`/`Inf`) ratings, dynamic state, effort, pitch state, or invalid `dt_sec` outside `(0, 0.1]`.
- Deterministic `cl::core::SeededRng` usage (zero `<random>` / `std::mt19937`).
- **Four-zone progressive pitch wear** (`FullYorker`, `GoodLength`, `BackOfLength`, `Short`): `update_pitch_wear(...)` mutates **only** the targeted zone and increments `ball_age_balls`.
- **Pitch-profile differentiation:** `GreenSeam` boosts swing/seam, `SpinTurner` boosts turn/wear, `FlatRoad` reduces deviation and raises contact quality, `Balanced` sits mid-envelope.
- **Ball age, fatigue, form, settling-in comfort (`CL-06`), `ball_size` (`1`/`2`/`3`), and `BoundaryDimensions` parity (`REQ-STR-05`):** directional interpolation between `straight_m` and `square_m`.
- Compact trajectory samples (`<= 24` samples, monotonically advancing `t_sec` and `x_m` across the `20.12 m` pitch, `z_m >= 0.0`).
- Physically derived **`WhyItHappenedRecord` (`CL-03`)**: cause keys (`cl::physics::loc::*`) and numeric tokens computed directly from actual movement angles, bounce height, timing delta, contact quality, comfort, risk, and fielder margin — zero post-hoc fabricated text.

---

## 3. Files Created & Modified

### Created
- `core/m02_rules_engine/CMakeLists.txt`
- `core/m02_rules_engine/include/cl/rules/rules_engine.hpp`
- `core/m02_rules_engine/src/rules_engine.cpp`
- `core/m03_ball_physics/CMakeLists.txt`
- `core/m03_ball_physics/include/cl/physics/ball_physics.hpp`
- `core/m03_ball_physics/src/ball_physics.cpp`
- `tests/unit/test_m02_rules_engine.cpp` (`125` assertions)
- `tests/unit/test_m03_ball_physics.cpp` (`113` assertions)
- `tests/invariants/test_rules_physics_sanity.cpp` (`5,000`-delivery integration sanity test)
- `docs/16_SPRINT_1_5_PLAN.md` (included in Sprint 1.5 commit as approved)
- `docs/17_SPRINT_1_5_COMPLETION_REPORT.md` — this report.

### Modified (Minimal)
- `CMakeLists.txt` — added `add_subdirectory(core/m02_rules_engine)` and `add_subdirectory(core/m03_ball_physics)`.
- `tests/unit/CMakeLists.txt` — registered `unit_m02_rules_engine` and `unit_m03_ball_physics`.
- `tests/invariants/CMakeLists.txt` — registered `invariant_m02_m03_delivery_sanity`.

---

## 4. Build, Test & Static Verification Results

Built via `vcvars64.bat` (`MSVC 19.44.35230`, VS 2022 Build Tools `17.14.47`, Win SDK `10.0.26100.0`, `CMake 4.5.2`, `Ninja 1.13.2`), strictly honoring **`jobs: 4`**.

### Compiler Warnings & Errors
- **Debug build:** **0 warnings, 0 errors**.
- **Release build:** **0 warnings, 0 errors**.

### CTest Results (9/9 Passed in Both Debug & Release)

| Test Target | Debug Result | Debug Time | Release Result | Release Time |
|---|---|---:|---|---:|
| `unit_m01_core_types` | `1172/1172 checks passed [OK]` | `0.12 s` | `1172/1172 checks passed [OK]` | `0.04 s` |
| `unit_m06_career_world` | `149/149 checks passed [OK]` | `0.08 s` | `149/149 checks passed [OK]` | `0.05 s` |
| `unit_m05_auction_engine` | `94/94 checks passed [OK]` | `0.10 s` | `94/94 checks passed [OK]` | `0.05 s` |
| `unit_m07_ai_decision_core` | `79/79 checks passed [OK]` | `0.17 s` | `79/79 checks passed [OK]` | `0.05 s` |
| `unit_m02_rules_engine` | `125/125 checks passed [OK]` | `0.08 s` | `125/125 checks passed [OK]` | `0.08 s` |
| `unit_m03_ball_physics` | `113/113 checks passed [OK]` | `0.25 s` | `113/113 checks passed [OK]` | `0.08 s` |
| `invariant_m05_auction_fuzz` | `1000 auctions, 0 violations [OK]` | `4.30 s` | `1000 auctions, 0 violations [OK]` | `0.36 s` |
| `invariant_m07_ai_auction_sim` | `200 auctions, 34800 exit logs, agg=14050000000, cons=8000000000, 0 violations [OK]` | `139.95 s` | `200 auctions, 34800 exit logs, agg=14050000000, cons=8000000000, 0 violations [OK]` | `8.39 s` |
| `invariant_m02_m03_delivery_sanity` | `runs=8300, legal_balls=4731, extras_balls=269, wickets=189, blocked_wickets=2, rpo=10.5263, extras_pct=3.28916, violations=0 [OK]` | `0.33 s` | `runs=8300, legal_balls=4731, extras_balls=269, wickets=189, blocked_wickets=2, rpo=10.5263, extras_pct=3.28916, violations=0 [OK]` | `0.09 s` |
| **Total** | **9/9 Passed (100%)** | **`145.90 s`** | **9/9 Passed (100%)** | **`9.76 s`** |

- **Bit-for-bit Debug/Release Parity:** Both builds produced identical totals on `invariant_m07_ai_auction_sim` and `invariant_m02_m03_delivery_sanity`. Notably, `blocked_wickets=2` confirms the *"physics proposes; rules dispose"* pipeline suppressed 2 illegal dismissals on no-balls/free hits during the 5,000-delivery sweep.
- **Portability Scan (`core/`):** Clean — zero `#include` or usage of `<windows.h>`, `<Engine.h>`, `UObject`, `AActor`, `<jni.h>`, `<iostream>`, or `<random>` / `std::mt19937` (the only regex hit in `core/` is an explanatory comment in `core/m01_core_types/include/cl/core/seeded_rng.hpp:12` stating it avoids `std::mt19937`).
- **JSON Validation (Node.js):** `7/7` valid (`team.schema.json`, `player.schema.json`, `ruleset.schema.json`, `fictional_teams.json`, `fictional_players_sample.json`, `prototype1_ruleset.json`, `en_keys.json`).

---

## 5. Known Limitations & Calibration Notes (Honest Assessment)

- **Preliminary Physics Tuning (Important for Sprint 1.6):** In the synthetic 5,000-delivery sanity sweep (even mix of `Defend`/`Rotate`/`Attack` across all 4 pitches with fixed `80`-rating batters vs. `80`-rating bowlers), observed **`rpo = 10.53`** and **`extras_pct = 3.29%`**, which sits slightly above the target full-T20 envelope in `docs/06` §4 (`7.75–9.10 rpo` / avg `155–182`, `4–7%` extras). Full calibration of scoring rate, dismissal distribution, and pitch-specific average scores belongs in **Sprint 1.6 (`m04_match_sim` 10,000-match T20 Monte Carlo balance run)**.
- **Localization Keys Sync Deferred:** New canonical string keys (`cl::rules::loc::*` and `cl::physics::loc::*`, incl. `EVT_WICKET_HIT_WICKET` and `WHY_*`) live inside `m02`/`m03` so `m01_core_types` and `data/localization/en_keys.json` stayed untouched; sync into `en_keys.json` during Sprint 1.8 (`proto_2d_ui`).
- **2D Lite Trajectory Model:** Current `m03_ball_physics` implements a calibrated geometric-probabilistic trajectory solver suitable for 2D pitch radar and fast mobile/PC balance sims; full 3D aerodynamic Magnus-force & collision-mesh physics belongs to Stage 2 (UE5).
- **No Match State Machine / Saves / Replay / UI Yet:** `m04_match_sim`, `m09_replay_diag` (Sprint 1.6), `m08_save_serializer` (Sprint 1.7), and `cli_test_harness` + `proto_2d_ui` (Sprint 1.8) remain untouched.
- **No Live Build/Run Outside Sandbox Limitation:** MSVC `/Zi /FS` PDB IPC requires running builds outside the restricted sandbox (`vcvars64.bat`); GitHub push requires network access.

---

## 6. Next Steps (Awaiting Approval)

- **STOP after Sprint 1.5.**
- Do **not** begin Sprint 1.6 (`m04_match_sim` + `m09_replay_diag`) without explicit user approval.
