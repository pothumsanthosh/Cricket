# 19 — Sprint 1.6 Completion Report (`m04_match_sim`)

**Sprint:** **1.6 — `m04_match_sim` (Deterministic Headless Cricket Match Simulator + Two-Stage 10,000-Match T20 Calibration)**
**Completion Date:** 02 January 2027
**Status:** **COMPLETE & VERIFIED — Stopping cleanly before Sprint 1.7.**
**Scope Check:** **Zero** Unreal Engine integration, graphics/UI, online multiplayer, `m08_save_serializer`, `m09_replay_diag`/replay UI, tournament management, career progression, commentary audio, DRS, advanced weather, Player of the Match formula, or changes to `m07_ai_decision_core` were started.

---

## 1. Pre-Implementation & Baseline Verification

- **Project directory:** `C:\Users\HP\Desktop\play\CricketLegends`
- **Branch:** `main`, matched `origin/main` at Sprint 1.5 commit `d7b35ccf74c98036ee4ffb95b80d73dc86024d30`.
- **Preserved unchanged:** `core/m01_core_types/*`, `core/m02_rules_engine/*`, `core/m05_auction_engine/*`, `core/m06_career_world/*`, `core/m07_ai_decision_core/*`, `data/*` (schemas, sample JSON, `en_keys.json`), docs `01`–`17`, and both root PDFs.
- **Authorized Stage B minimal tuning:** Only internal physical constants inside `core/m03_ball_physics/src/ball_physics.cpp` were calibrated after Stage A revealed a double-counted pitch-flatness bug (public API unchanged; `113/113` `m03` checks kept passing unchanged).

---

## 2. Implemented Module (`core/m04_match_sim`, `namespace cl::match`)

- **Strict Unidirectional Dependencies (zero cycles):**
  - Links `cl::m01_core_types`, `cl::m02_rules_engine`, `cl::m03_ball_physics`, and `cl::m06_career_world` only.
  - Does **not** link `m05_auction_engine` or `m07_ai_decision_core`.
- **Complete Match Lifecycle (`MatchSimEngine`):**
  - Pre-match initialization reusing `m06_career_world::TeamManager::validate_matchday_selection(...)` (zero duplicate XI validation).
  - Toss & Bat/Bowl choice, Innings 1, Innings Break (retaining 4-zone pitch wear; resetting `ball_age_balls = 0` for the new ball), Innings 2 chase, completion & margin calculation, **Super Over tie-breaker loop** (alternating batting order, repeat lockouts validated via `m02_rules_engine::validate_super_over_nomination`), and **standalone Super Over** launch.
  - Supports `quick_2`, `quick_5`, `full_t20`, and `standalone_super_over`.
- **Ball-by-Ball Pipeline (*physics proposes; rules dispose*):**
  - Builds read-only `MatchPublicSnapshot` → `ITacticalController` (`DefaultTacticalController` built in) → `m03::step_delivery_fixed` → `m02::evaluate_delivery` → role-aware fielder attribution → atomic update of pitch wear, bowler fatigue, batter settling-in/comfort (`CL-06`), rules state, scorecard accumulators, strike rotation (MCC Law 18.11), `MatchEventRecord`, and 64-bit FNV-1a outcome digest.
- **Read-Only Tactical Architecture (Zero Peeking):**
  - Exposes `MatchPublicSnapshot`, `ITacticalController`, and deterministic `DefaultTacticalController` inside `m04_match_sim` (mirroring the `m05 → m07` pattern) with explainable tactical reason keys (`cl::match::loc::*`).
- **Scorecards, Statistics & Reconstruction Audit:**
  - Tracks batter card (wides excluded from `balls_faced`, no-balls included), bowling card (byes/leg-byes excluded from `runs_conceded` and preserve maidens; `RunOut` excluded from bowler wickets; dot balls counted), extras breakdown (`wides`/`no_balls`/`byes`/`leg_byes`, audit subsets `penalties`/`overthrows`), fall of wickets, partnerships, `current_run_rate`, `required_run_rate`, Super Over summaries, and `format_overs_display` (`117` balls → `"19.3"`).
  - Includes `MatchSimEngine::audit_event_log_against_scorecard(...)` reconstructing every innings total, batter card, bowler card, maiden, extra, FOW, and partnership solely from emitted `MatchEventRecord` entries.

---

## 3. Two-Stage 10,000-Match T20 Calibration Results

### Stage A — Untouched `m03_ball_physics` (`10,000` matches, `7.24 s` Release)
- Revealed a genuine **double-counting bug** in `core/m03_ball_physics/src/ball_physics.cpp`: `profile_flat` (`-0.10` to `+0.18`) was multiplied by `100.0` inside `base_contact` *on top of* already scaling `profile_swing` / `profile_seam` / `profile_spin` (which ALSO hit `movement_penalty` and `-4.2 * total_movement`).
- Consequently, the overall `Inn1` mean (`162.66`) masked catastrophic pitch polarization (`GreenSeam avg 38.66` vs `FlatRoad avg 348.79`), with `extras_pct = 2.67%` and `runout = 0.10%`.

### Stage B — Minimal Physical Calibration (No API Changes, No Score Clamping)
Changes in `core/m03_ball_physics/src/ball_physics.cpp`:
1. Removed extreme double-counted `profile_flat` (`-0.10..+0.18` → `-0.025..+0.032`) while preserving strong surface separation (`GreenSeam` `1.32/1.44`, `FlatRoad` `0.72/0.66/0.70`, `SpinTurner` `1.48` spin → `2.11×` turn ratio).
2. Rebalanced `base_contact` (`66.0 → 53.5`), `movement_penalty` (`0.10 → 0.065`), and movement-to-contact scalar (`4.2 → 1.95`) plus modest `spin_turn_deg` base (`5.2 → 3.8`).
3. Realistic extras & dismissal calibration: `wide_prob` (`0.012/0.070 → 0.029/0.110`), `no_ball_prob` (`0.004 → 0.008`), `bye`/`leg_bye` chance off beaten deliveries (`0.08 → 0.22`), grounded piercing-4 gap drives, `Bowled`/`Lbw` on beaten stump-line balls (`0.11 → 0.28`), and `RunOut` across non-defensive running shots (`0.0050`).

### Before vs. After (`10,000` Full T20 Matches, Identical Seeds & Rosters)

| Metric | Stage A (Untouched `m03`) | Stage B (Calibrated `m03`) | Reference Target |
|---|---:|---:|---|
| **Inn1 Mean / Median** | `162.66` / `118` *(skewed)* | **`169.08` / `159`** | `155–182` |
| **Inn1 P5 / P95** | `26` / `369` | **`85` / `284`** | Realistic spread |
| **Inn1 Min / Max** | `4` / `438` | **`13` / `354`** | Natural outliers |
| **Inn1 `<115` / `>220`** | `4,908` / `2,667` | **`1,720` / `2,017`** | Natural outliers preserved |
| **Overall RPO** | `9.92` | **`8.40`** | `7.75–9.10` |
| **Extras %** | `2.67%` | **`4.47%`** | `~4–7%` |
| **Boundary Runs %** | `43.32%` | **`41.55%`** | *(reported)* |
| **Avg Wickets / Inn** | `6.70` | **`5.93`** | ~5.5–7.5 |
| **Tie %** | `0.74%` | **`0.86%`** | `~0.5–1.5%` |
| **Dismissals (`C / B / LBW / RO / ST`)** | `64.9 / 19.8 / 13.3 / 0.1 / 1.9%` | **`74.5 / 12.1 / 7.6 / 4.7 / 1.2%`** | `60–68 / 15–20 / 8–12 / 4–7 / 1–3%` |
| **Pitch `GreenSeam` (avg / RPO / wkts)** | `38.66` / `4.45` / `9.03` | **`106.14` / `6.15` / `7.05`** | Lower than Balanced |
| **Pitch `SpinTurner` (avg / RPO / wkts)** | `74.38` / `4.86` / `8.85` | **`110.39` / `6.73` / `7.98`** | Lower than FlatRoad |
| **Pitch `Balanced` (avg / RPO / wkts)** | `136.99` / `7.88` / `7.79` | **`148.45` / `8.02` / `5.54`** | Mid envelope |
| **Pitch `FlatRoad` (avg / RPO / wkts)** | `348.79` / `18.39` / `1.13` | **`234.36` / `12.22` / `3.16`** | Higher than Balanced |
| **Violations** | `0` | **`0`** | `0` |

*Honest Calibration Note:* Overall `Inn1 mean` (`169.08`), `median` (`159`), `RPO` (`8.40`), `extras` (`4.47%`), `run-outs` (`4.66%`), `stumpings` (`1.18%`), and `ties` (`0.86%`) all land cleanly in their target T20 ranges with zero score clamping. However, because `unit_m03_ball_physics` enforces a strict `flat.second > green.second + 10.0` contact gap and `SpinTurner > 1.8× FlatRoad` turn ratio, `FlatRoad` (`234`) still runs somewhat hotter and `GreenSeam`/`SpinTurner` (`106`/`110`) cooler than typical IPL averages (~`185`/`148`), and `caught` (`74.5%`) sits modestly above `68%`. Refining per-pitch nonlinear boundary/edge response belongs naturally to a future dedicated tuning sprint / Stage 2 physics pass.

---

## 4. Files Created & Modified

### Created
- `core/m04_match_sim/CMakeLists.txt`
- `core/m04_match_sim/include/cl/match/match_types.hpp`
- `core/m04_match_sim/include/cl/match/tactical_controller.hpp`
- `core/m04_match_sim/include/cl/match/match_sim.hpp`
- `core/m04_match_sim/src/tactical_controller.cpp`
- `core/m04_match_sim/src/match_sim.cpp`
- `tests/common/match_test_fixtures.hpp` (generates valid `PL_XXXX` multi-tier 11-player rosters in memory without touching `data/sample/*.json`)
- `tests/unit/test_m04_match_sim.cpp` (`178` assertions)
- `tests/invariants/test_match_invariants.cpp` (`200` full T20 + `500` standalone Super Overs with full event-log audit)
- `tests/balance_sim/CMakeLists.txt` & `tests/balance_sim/test_match_monte_carlo.cpp` (`10,000` full T20 Monte Carlo)
- `docs/18_SPRINT_1_6_PLAN.md` (included in Sprint 1.6 commit)
- `docs/19_SPRINT_1_6_COMPLETION_REPORT.md` — this report.

### Modified (Minimal)
- `core/m03_ball_physics/src/ball_physics.cpp` — Stage B minimal physical-constant calibration only (zero public API change).
- `CMakeLists.txt` — added `add_subdirectory(core/m04_match_sim)` and `add_subdirectory(tests/balance_sim)`.
- `tests/unit/CMakeLists.txt` — registered `unit_m04_match_sim`.
- `tests/invariants/CMakeLists.txt` — registered `invariant_m04_match_audit`.

---

## 5. Build, Test & Static Verification Results

Built via `vcvars64.bat` (`MSVC 19.44.35230`, VS 2022 Build Tools `17.14.47`, Win SDK `10.0.26100.0`, `CMake 4.5.2`, `Ninja 1.13.2`), strictly honoring **`jobs: 4`**.

- **Debug build:** **0 warnings, 0 errors**.
- **Release build:** **0 warnings, 0 errors**.
- **Portability scan (`core/`):** Clean — zero `#include`/usage of `<windows.h>`, `<Engine.h>`, `UObject`, `AActor`, `<jni.h>`, `<iostream>`, or `<random>`/`std::mt19937` (only hit is the explanatory comment in `core/m01_core_types/include/cl/core/seeded_rng.hpp:12`).
- **JSON validation (Node.js):** **`7/7` valid**.

### Full CTest Results (`12/12` Passed in Both Debug & Release)

| Test Target | Debug Result | Debug Time | Release Result | Release Time |
|---|---|---:|---|---:|
| `unit_m01_core_types` | `1172/1172 [OK]` | `0.19 s` | `1172/1172 [OK]` | `0.13 s` |
| `unit_m06_career_world` | `149/149 [OK]` | `0.18 s` | `149/149 [OK]` | `0.31 s` |
| `unit_m05_auction_engine` | `94/94 [OK]` | `0.16 s` | `94/94 [OK]` | `0.18 s` |
| `unit_m07_ai_decision_core` | `79/79 [OK]` | `0.18 s` | `79/79 [OK]` | `0.20 s` |
| `unit_m02_rules_engine` | `125/125 [OK]` | `0.08 s` | `125/125 [OK]` | `0.04 s` |
| `unit_m03_ball_physics` | `113/113 [OK]` | `0.21 s` | `113/113 [OK]` | `0.05 s` |
| `unit_m04_match_sim` | `178/178 [OK]` | `1.15 s` | `178/178 [OK]` | `0.25 s` |
| `invariant_m05_auction_fuzz` | `1000 auctions, 0 violations [OK]` | `12.61 s` | `1000 auctions, 0 violations [OK]` | `1.21 s` |
| `invariant_m07_ai_auction_sim` | `200 auctions, 34800 exit logs, agg=14050000000, cons=8000000000, 0 violations [OK]` | `294.51 s` | `200 auctions, 34800 exit logs, agg=14050000000, cons=8000000000, 0 violations [OK]` | `14.52 s` |
| `invariant_m02_m03_delivery_sanity` | `runs=6989, legal=4578, extras=422, wkts=115, blocked=7, rpo=9.1599, extras_pct=6.13822, violations=0 [OK]` | `0.83 s` | `runs=6989, legal=4578, extras=422, wkts=115, blocked=7, rpo=9.1599, extras_pct=6.13822, violations=0 [OK]` | `0.06 s` |
| `invariant_m04_match_audit` | `200 T20 + 500 SO, events=45771, digest=4377785028355152512, violations=0 [OK]` | `35.62 s` | `200 T20 + 500 SO, events=45771, digest=4377785028355152512, violations=0 [OK]` | `1.54 s` |
| `balance_m04_t20_10k` | `10k T20, Inn1 mean=169.08, rpo=8.40, extras=4.47%, violations=0 [OK]` | `739.91 s` | `10k T20, Inn1 mean=169.08, rpo=8.40, extras=4.47%, violations=0 [OK]` | `25.66 s` |
| **Total** | **`12/12` Passed (100%)** | **`1086.75 s`** | **`12/12` Passed (100%)** | **`44.74 s`** |

- **Bit-for-bit Debug/Release Parity:** Exact identical outputs and FNV-1a digest (`4377785028355152512`) across all `200` T20 matches, `500` Super Overs (`45,771` audited events), `5,000`-delivery sanity sweep, `200` AI auctions, and all `10,000` T20 Monte Carlo matches!

---

## 6. Known Limitations

- **Pitch-spread width:** `FlatRoad` (`234.36`) vs. `GreenSeam` (`106.14`) / `SpinTurner` (`110.39`) remains wider than real-world T20 averages (~`185`/`148`) under the current `m03` unit-test constraints (`flat.second > green.second + 10.0` and `>1.8×` spin ratio).
- **Dismissal split nuance:** `caught` (`74.50%`) sits slightly above `60–68%`, while `bowled` (`12.10%`) and `lbw` (`7.56%`) sit slightly below `15–20%`/`8–12%`.
- **Debug runtime of 10k Monte Carlo:** Running `2.4M` deliveries unoptimized with MSVC Debug iterator checks took `739.91 s` (~12.3 min) vs. `9.66–25.66 s` in Release (background system load varied Release wall time between `9.66 s` isolated and `25.66 s` after full Debug pass).
- **Deferred systems:** `m09_replay_diag`, `m08_save_serializer` (Sprint 1.7), `cli_test_harness`/`proto_2d_ui` (Sprint 1.8), Player of the Match, tactical `m07` adapter, `en_keys.json` sync, and UE5/3D/DRS/weather remain untouched.

---

## 7. Next Steps (Awaiting Approval)

- **STOP after Sprint 1.6.**
- Do **not** begin Sprint 1.7 (`m08_save_serializer` / `m09_replay_diag`) without explicit user approval.
