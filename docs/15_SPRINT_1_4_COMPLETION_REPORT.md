# 15 — Sprint 1.4 Completion Report (`m07_ai_decision_core`)

**Sprint:** **1.4 — `m07_ai_decision_core` (Deterministic AI Auction Decision Intelligence)**
**Completion Date:** 31 December 2026
**Status:** **COMPLETE & VERIFIED — Stopping cleanly before Sprint 1.5.**
**Scope Check:** **Zero** rules/physics (`m02`/`m03`), match simulation/Super Over (`m04`), save serialization (`m08`), UI (`proto_2d_ui`), networking (`m12`), or Unreal Engine 5 code was started.

---

## 1. Pre-Implementation & Sync Verification

- Branch `main` was clean and matched `origin/main` at Sprint 1.3 commit `02fb2c24751472853c329c46e2e43215862a38e6`.
- All prior commits (`91a707a`, `03c00e2`, `7aeab2c`, `acc14a1`, `b3aab76`, `191cd88`, `c70da42`, `02fb2c2`) remain intact.

---

## 2. Implemented Features

- **Read-Only, Zero-Peeking AI Decision Core (`AuctionAIDecisionCore`):**
  - Strictly consumes `const cl::auction::AuctionPublicSnapshot&`, `const cl::auction::AuctionConfig&`, and public player dictionaries (plus optional `PlayerDynamicState` and `PlayerPerformanceStats`).
  - Has zero access to mutable `AuctionEngine` internals, private human shortlists, or hidden valuations.
  - Safely rejects null/incomplete snapshots and unknown teams (`is_valid_context == false`, `Pass`, zero crashes).
  - Always routes decisions through `m05_auction_engine` validation via `run_ai_controlled_lot(...)`, ensuring AI can never bypass purse, reserve, squad size, overseas cap, or bid-increment checks.
- **Explicit Valuation Model (`ValuationBreakdown`):**
  - Role-weighted objective `skill_score` (`[0..100]`) identical across all personalities.
  - Purse-normalized quadratic curve anchored to `starting_purse / min_squad` so valuations scale cleanly across rulesets.
  - Factors in marquee/capped status (`star_premium_weight`), age & potential ceiling (`youth_potential_weight`), optional dynamic form (`form_weight`), optional historical performance stats (`compute_stats_factor`), squad role deficits (`need_urgency_weight`), and remaining-pool scarcity (`compute_scarcity_multiplier`).
  - Hard affordability and anti-irrationality caps: `team_max_safe_bids`, `max_single_player_purse_share`, and strategic `purse_preservation_ratio` reserve when `>= 2` minimum squad slots remain.
- **Five Explicit, Parameterized Bidder Personalities (`BidderArchetype`):**

| Archetype | Core Mapping (`AIPersonality`) | `base_value_multiplier` | `need_urgency_weight` | `star_premium_weight` | `youth_potential_weight` | `form_weight` | `purse_preservation_ratio` | `bargain_discount_threshold` | `max_single_player_purse_share` | `noise_fraction` |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| **Conservative** | `YouthBuilder` | `0.80` | `0.90` | `0.75` | `0.55` | `0.40` | `0.22` | `0.80` | `0.20` | `0.02` |
| **Aggressive** | `StarHunter` | `1.24` | `1.15` | `1.40` | `0.45` | `0.70` | `0.05` | `0.95` | `0.42` | `0.04` |
| **Analytical** | `ValueAnalyst` | `1.00` | `1.05` | `0.95` | `0.70` | `0.65` | `0.14` | `0.92` | `0.28` | `0.01` |
| **Balanced** | `Planner` / `None` | `1.00` | `1.00` | `1.00` | `0.50` | `0.50` | `0.12` | `0.86` | `0.30` | `0.03` |
| **Opportunistic** | `Rival` | `0.90` | `0.85` | `0.90` | `0.80` | `0.85` | `0.15` | `0.82` | `0.26` | `0.03` |

- **Explainable Exit Reasons (`CL-09`):** Populates `cl::core::AIExitReason` (`SquadFull`, `OverseasLimit`, `InsufficientReserve`, `RoleFilled`, `SavingPurse`, `BackupAvailable`, `ValuationExceeded`) with `role_tag`, `max_val`, `personality`, and `needed_role` tokens, logged through `AuctionEngine::record_ai_exit_reason(...)`.
- **RTM Support:** Evaluates `AwaitingRtm` phase cleanly using the same legal-fit and budget-capped valuation checks (`RtmAccept` / `RtmDecline`).
- **Opportunistic Bargain Jump-In:** Targets deeply discounted players (`req / intrinsic_value <= bargain_discount_threshold`) while strictly respecting `max_safe` and `max_single_player_purse_share`.

---

## 3. Verification Findings & Fixes Applied

1. **Compiler Warning `C4244` (`auction_ai.cpp:337`):**
   - `std::max<double>(player.base_price, base_val)` implicitly narrowed `int64_t` (`Credits`) to `double`.
   - Fixed via explicit `static_cast<double>(player.base_price)`. Rebuild produced **0 warnings and 0 errors**.
2. **Unit Test Assertion Investigation (`test_m07_ai_decision_core.cpp:95`):**
   - Initial test asserted `v_ana.intrinsic_value == v_bal.intrinsic_value` on Marquee player `PL_0001` (age `27`, `cap_status: marquee`).
   - Inspection confirmed the implementation intentionally differentiates `Analytical` and `Balanced` weights:
     - `star_premium_weight`: `0.95` (Analytical) vs `1.00` (Balanced) → Analytical intentionally discounts marquee hype (`v_cons < v_ana < v_bal < v_agg`).
     - `youth_potential_weight`: `0.70` (Analytical) vs `0.50` (Balanced) → Analytical values young uncapped prospects (`PL_0004`, age `20`) higher than Balanced (`yp_opp > yp_ana > yp_cons > yp_bal > yp_agg`).
     - `form_weight`: `0.65` (Analytical) vs `0.50` (Balanced) → verified across all 5 personalities (`vf_opp > vf_agg > vf_ana > vf_bal > vf_cons`).
     - `noise_fraction`: verified default ordering (`Analytical 0.01 < Conservative 0.02 < Balanced 0.03 == Opportunistic 0.03 < Aggressive 0.04`) prior to zeroing noise for deterministic valuation tests.
   - Replaced the flawed equality assertion with strong strategy-specific assertions covering identical objective `skill_score`, identical repeat valuation, all configured parameter invariants, marquee hype discounting, youth upside valuation, form sensitivity, need urgency ordering, and Opportunistic bargain jump-in vs Conservative pass (`79/79` checks).

---

## 4. Files Created & Modified

### Added
- `core/m07_ai_decision_core/CMakeLists.txt` — static library `cl_m07_ai_decision_core` (`cl::m07_ai_decision_core`), linking `cl::m01_core_types`, `cl::m06_career_world`, `cl::m05_auction_engine`.
- `core/m07_ai_decision_core/include/cl/ai/auction_ai.hpp`
- `core/m07_ai_decision_core/src/auction_ai.cpp`
- `tests/unit/test_m07_ai_decision_core.cpp` (`79` assertions)
- `tests/invariants/test_ai_auction_sim.cpp` (`200` full 8-team AI-driven auctions)
- `docs/15_SPRINT_1_4_COMPLETION_REPORT.md` — this report.

### Modified (Minimal)
- `CMakeLists.txt` — added `add_subdirectory(core/m07_ai_decision_core)`.
- `tests/unit/CMakeLists.txt` — added `test_m07_ai_decision_core` (`unit_m07_ai_decision_core`).
- `tests/invariants/CMakeLists.txt` — added `test_ai_auction_sim` (`invariant_m07_ai_auction_sim`).

### Preserved Unchanged
- `core/m01_core_types/*`, `core/m06_career_world/*`, `core/m05_auction_engine/*`, all Phase 0 docs, JSON schemas, sample data, localization keys, and both root PDFs remain untouched.

---

## 5. Build, Test & Static Verification Results

All builds honored the low-memory cap (`jobs: 4` in `CMakePresets.json`) using MSVC `19.44.35230` (VS 2022 Build Tools `17.14.47`), CMake `4.5.2`, Ninja `1.13.2`, C++20.

### Compiler Warnings & Errors
- **Debug build:** **0 warnings, 0 errors**.
- **Release build:** **0 warnings, 0 errors**.

### CTest Results (6/6 Passed in Both Debug & Release)

| Test Target | Debug Result | Debug Time | Release Result | Release Time |
|---|---|---:|---|---:|
| `unit_m01_core_types` | `1172/1172 checks passed [OK]` | `0.05 s` | `1172/1172 checks passed [OK]` | `0.04 s` |
| `unit_m06_career_world` | `149/149 checks passed [OK]` | `0.11 s` | `149/149 checks passed [OK]` | `0.03 s` |
| `unit_m05_auction_engine` | `94/94 checks passed [OK]` | `0.15 s` | `94/94 checks passed [OK]` | `0.04 s` |
| `unit_m07_ai_decision_core` | `79/79 checks passed [OK]` | `0.20 s` | `79/79 checks passed [OK]` | `0.07 s` |
| `invariant_m05_auction_fuzz` | `1000 auctions, 0 violations [OK]` | `5.03 s` | `1000 auctions, 0 violations [OK]` | `0.30 s` |
| `invariant_m07_ai_auction_sim` | `200 auctions, 34800 exit logs, agg=14050000000, cons=8000000000, 0 violations [OK]` | `138.13 s` | `200 auctions, 34800 exit logs, agg=14050000000, cons=8000000000, 0 violations [OK]` | `11.89 s` |
| **Total** | **6/6 Passed (100%)** | **`143.74 s`** | **6/6 Passed (100%)** | **`12.55 s`** |

- **Bit-for-bit Debug/Release Parity:** Both builds produced identical 200-auction simulation totals (`34800` explainable exit logs, Aggressive spend `14,050,000,000` vs Conservative spend `8,000,000,000`, `0` purse/squad/overseas/exit-log violations).
- **JSON Validation (Node.js):** `7/7` valid (`team.schema.json`, `player.schema.json`, `ruleset.schema.json`, `fictional_teams.json`, `fictional_players_sample.json`, `prototype1_ruleset.json`, `en_keys.json`).
- **Portability Scan (`core/`):** Clean — zero matches for `<windows.h>`, `<Engine.h>`, `UObject`, `AActor`, `<jni.h>`, or `<iostream>`.

---

## 6. Known Limitations

- **Match Tactical AI Deferred:** This sprint implements auction AI only. In-match batting/bowling/field-setting AI belongs to the match-simulation and later AI sprints.
- **Sample Pool Size:** `200`-auction stress runs use the existing 24-player starter pool across 8 teams (`min_squad=2`, `max_squad=5`, `max_overseas_squad=2`, `40M` purse). Expanding to 160–200 fictional players will enable larger mega-auction stress simulations.
- **Debug Sim Runtime:** Unoptimized Debug builds take ~80–138 s for `invariant_m07_ai_auction_sim` (vs `11.89 s` in Release) because of MSVC Debug iterator checking across 200 full auctions.
- **No Persistence / Live MP / UI Yet:** Save/load (`m08`), Super Over match simulation (`m02`–`m04`), and the lightweight 2D UI (`proto_2d_ui`) remain scheduled for subsequent sprints.
- **Build Environment Note:** MSVC `/Zi /FS` PDB IPC requires running build commands outside the restricted sandbox (`vcvars64.bat`); GitHub remote push also requires network access.

---

## 7. Next Steps (Awaiting Approval)

- **STOP after Sprint 1.4.**
- Do **not** begin Sprint 1.5 (`m02_rules_engine` / `m03_ball_physics`) until explicit user approval is given.
