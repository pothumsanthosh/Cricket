# 16 — Sprint 1.5 Technical Plan & Readiness Assessment (`m02_rules_engine` + `m03_ball_physics` 2D Lite)

**Status:** **PLANNING ONLY — Awaiting User Approval (Do NOT implement, commit, or push yet)**
**Date:** 31 December 2026
**Baseline Verified:** `main` == `origin/main` == `d6403423929ab1dc4c1310060d585b8e9bbac94a` (Sprint 1.4 complete, clean working tree)
**Recommended Sprint 1.5 Scope:** **Layer A Foundation Completion — `m02_rules_engine` (MCC 2026 Match & Super Over Rules) + `m03_ball_physics` (2D Lite Calibrated Ball, Pitch Wear & Contact Kernel)**

---

## 1. Sprint Objective

Complete the remaining **Layer A** foundation kernel of the engine-independent pure C++20 core by delivering two clean, sibling, zero-UI modules:

1. **`m02_rules_engine` (`cl::rules`):** Pure, stateless, deterministic cricket rules interpreter aligned with **MCC Laws 2026 Edition** — governing legal deliveries, extras, free-hit protections, dismissal legality, overthrow vs. misfield accounting, strike rotation, powerplay windows, bowler over caps, innings/match termination, **Super Over eligibility & repeat-lockout rules**, and **Net Run Rate (NRR)** math (including the all-out full-overs denominator).
2. **`m03_ball_physics` (`cl::physics`):** Calibrated **2D Lite probabilistic-geometric delivery, pitch-wear, and bat-contact kernel** behind a **fixed-timestep-ready interface** (`REQ-ARC-05`) — consuming player ratings, `PlayerDynamicState` (form/fatigue/comfort), `PitchProfile`, progressive 4-zone pitch wear, `BoundaryDimensions`, `ball_size` (`1`/`2`/`3`), line/length/delivery type, and batting intent (`Defend`/`Rotate`/`Attack`), and emitting deterministic trajectory samples, shot angle/distance, boundary checks, and structured **`WhyItHappenedRecord` (`CL-03`)** telemetry.

Together, these two modules unlock Sprint 1.6 (`m04_match_sim` + `m09_replay_diag`) without forcing match-simulation state machines to invent rules or physics inline.

---

## 2. Background & Rationale (Why This Is the Exact Next Step)

### 2.1 Verified Repository & Roadmap State
Completed and verified commits on `main` (synced with `origin/main`):

| Sprint / Commit | Module / Deliverable | Key Verified Status |
| :--- | :--- | :--- |
| `91a707a` | Phase 0 baseline | Docs `01`–`07`, JSON schemas, fictional sample data (8 teams, 24 players), `en_keys.json` |
| `03c00e2` / `7aeab2c` | Phase 1.0 toolchain | `MSVC 19.44.35230`, Win SDK `10.0.26100.0`, CMake `4.5.2`, Ninja `1.13.2`, `jobs: 4` cap |
| `acc14a1` | Sprint 1.1 — `m01_core_types` | Stable IDs, enums, `SeededRng`, DTOs, JSON loader (`1172/1172` checks) |
| `b3aab76` / `c70da42` | Sprint 1.2 — `m06_career_world` Lite | Team creation/categories, atomic transfers, XI/sub/reserve validator (`149/149` checks) |
| `191cd88` | Permanent realism standard | `docs/12_REALISM_AND_PLAYER_EXPERIENCE_REQUIREMENTS.md` |
| `02fb2c2` | Sprint 1.3 — `m05_auction_engine` | Deterministic auction, retention/RTM, `MaxSafeBid`, history (`94/94` + `1,000` fuzz) |
| `d640342` | Sprint 1.4 — `m07_ai_decision_core` | 5 read-only AI bidder personas, `AIExitReason` (`79/79` + `200` 8-team sims) |

### 2.2 Dependency Analysis — Why NOT Jump Ahead to `m04`, `m08`, or `m09`?
- **`m04_match_sim` (Layer B)** requires both **`m02_rules_engine`** (rules, extras, free hit, strike swap, Super Over, NRR) and **`m03_ball_physics`** (delivery outcomes, pitch wear, `WhyItHappenedRecord`). Implementing `m04` first would hardcode rules and physics inside the state machine and cause immediate rework.
- **`m08_save_serializer` (Layer B)** persists the full game state including match scorecards and Super Over records from `m04`. Building `m08` before `m04` leaves half the schema unverified.
- **`m09_replay_diag` (Layer B)** hashes match command logs and verifies replay determinism against `m04`.
- **`cli_test_harness` / `proto_2d_ui` (Layer C)** requires the auction **plus** 2D match & Super Over loop to exist.
- **`docs/08_PHASE_1_PLAN.md` §2** explicitly designates **Sprint 1.5 = `m02_rules_engine` + `m03_ball_physics` (2D Lite)**.

### 2.3 Clean Separation From Already-Completed `m06_career_world`
`docs/05` conceptually lists `ValidateXI()` under `IRulesEngine`, **but Sprint 1.2 already implemented complete, tested team/squad/Playing XI/substitute/reserve validation inside `m06_career_world::TeamManager` (`149/149` checks).**
- **Decision:** Do **NOT** duplicate XI/squad validation inside `m02_rules_engine`.
- `m06_career_world` remains the single source of truth for roster registration, transfers, team categories, and Playing XI / substitute / reserve eligibility.
- `m02_rules_engine` owns strictly **in-match rules, scoring legality, over/innings/Super Over progression rules, and NRR**.

---

## 3. Scope & Explicit Exclusions

### 3.1 In Scope — `m02_rules_engine` (`core/m02_rules_engine/`)
1. **MCC 2026 Rules Metadata & Format Configuration:** Interpret `cl::core::MatchPreset`, `cl::core::SuperOverRules`, `mcc_edition` (`"2026"`), and `ball_size` (`1` men / `2` women / `3` junior).
2. **Delivery Legality & Extras Resolution:**
   - `None`, `Wide`, `NoBall`, `Bye`, `LegBye`.
   - Wides and no-balls do **not** advance legal ball count; `Bye`/`LegBye` never credit batter runs.
   - Configurable penalty runs (default `1` for wide/no-ball) plus running/boundary extras and **separate overthrow vs. misfield tracking** (MCC 2026 alignment).
   - **No-ball → Free-Hit Carryover:** Next legal delivery is flagged `is_free_hit = true`; if another wide or no-ball occurs on a free hit, the free hit **carries forward** until a legal ball completes it.
3. **Dismissal Validation Under Match Rules:**
   - Supports `Bowled`, `Caught`, `Lbw`, `RunOut`, `Stumped`, `HitWicket`.
   - On a **No-Ball:** blocks `Bowled`, `Caught`, `Lbw`, `Stumped`, `HitWicket` (only `RunOut` valid).
   - On a **Free Hit:** blocks `Bowled`, `Caught`, `Lbw`, `Stumped`, `HitWicket` (only `RunOut` valid). *(Note: stumping off a wide on a non-free-hit delivery stays legal.)*
   - Tracks whether wicket credits the bowler (`credit_bowler_wicket`: `false` for `RunOut`).
4. **Strike Rotation Rules (MCC 2026 Law 18.11 Alignment):**
   - Odd completed runs swap strike.
   - End of over swaps strike (combined accurately when odd runs happen on ball 6).
   - On a **Caught** dismissal (non-final ball), the incoming batter takes strike regardless of whether batters crossed (MCC 2022/2026 Law 18.11).
   - On a **Run-Out** dismissal, crossing logic determines end positions cleanly for the surviving/incoming batters.
5. **Powerplay & Bowler Eligibility Checks:**
   - `is_powerplay_over(over_number, preset)` (0-indexed & clearly documented).
   - `can_bowler_bowl_over(bowler_id, overs_bowled_by_bowler, previous_over_bowler_id, preset)` enforcing `max_overs_per_bowler` and **no consecutive overs by the same bowler** (including cleanly rejecting empty IDs / negative counts).
   - `is_over_complete(legal_balls_in_over, preset)`.
6. **Innings, Match Result & Super Over Rules:**
   - `check_innings_end(...)`: terminates immediately on `max_wickets` all-out (10 in T20/quick formats, **2 in Super Over**), `overs_per_innings` legal balls completed, OR chasing team reaching `target = first_innings_runs + 1`.
   - `evaluate_match_outcome(...)`: detects win by runs, win by wickets, tie, or incomplete.
   - `check_super_over_eligibility(...)` & `validate_super_over_nomination(...)`: enforces `repeat_on_tie`, 3 nominated batters (2 on-field + 1 reserve), 1 nominated bowler, **`lock_previous_bowler_on_repeat`**, and **`lock_dismissed_batters_on_repeat`** (with documented safe fallback if a tiny squad lacks eligible replacements).
7. **Net Run Rate (NRR) Calculator:**
   - Exact formula: `(runs_scored / overs_faced_eff) - (runs_conceded / overs_bowled_eff)`.
   - **All-out rule:** If a team is bowled out before completing its allocation, `overs_faced_eff` = **full `overs_per_innings`** (never actual fractional overs).
   - Fractional overs converted via **legal balls / `balls_per_over`** (never treating `19.3` as decimal `19.3`!). Safe zero-division guards returning structured errors.
8. **Clear Error / Validation Results:** Reuse `cl::core::Result<T>` and `cl::core::ErrorCode` (never silently clamp/correct illegal inputs, never `std::cout` inside `core/`).

### 3.2 In Scope — `m03_ball_physics` (`core/m03_ball_physics/`) — 2D Lite
1. **Pitch & Environmental State (`PitchConditionState`):**
   - Models `PitchProfile` (`GreenSeam`, `FlatRoad`, `SpinTurner`, `Balanced`), `hardness`, `grass_cover`, `moisture`, `ball_age_balls`, `ball_condition` (shine/roughness), and **4-zone progressive wear (`FullYorker`, `GoodLength`, `BackOfLength`, `Short`)** matching `cl::core::PitchZone` (`RL-SIM-02`).
   - Supports `update_wear_after_delivery(...)` deterministically without side effects outside the passed state struct.
   - Consumes `ball_size` (`1` / `2` / `3`) and `cl::core::BoundaryDimensions` (`straight_m`, `square_m`) to support men's/women's parity (`REQ-STR-05`) and distinct ground sizes.
2. **Delivery & Shot Input Contracts:**
   - `DeliveryInput`: bowler ratings + `BowlingStyle` + `PlayerDynamicState` (fatigue/form) + target `PitchZone` + `LineZone` + delivery variation (e.g., stock, swing/seam, cutter/slower, yorker, bouncer, spun/arm-ball) + release speed factor + `effort_level`.
   - `BatterActionInput`: batter ratings + `BattingHand` + `PlayerDynamicState` (form/comfort/settling-in balls faced) + `BatIntent` (`Defend`, `Rotate`, `Attack`) + shot direction preference (optional auto/manual angle).
   - `FieldContext`: simplified ring/boundary preset flag (`is_powerplay`, field spread aggression) — feeds catch/boundary-stop realism without requiring 3D actor coordinates yet.
3. **Fixed-Timestep-Ready Simulation Interface (`REQ-ARC-05`):**
   - `step_delivery_fixed(input, pitch_state, rng, dt_sec)` returning a `DeliveryPhysicsResult` with:
     - Bounded `trajectory_samples` (compact pre-sized vector of `{t_sec, x_m, y_m, z_m}` in cricket-pitch coordinates: bowler → batter → shot landing point) compatible with future **120–240 Hz UE5** stepping and 2D pitch-radar plotting.
     - Ball movement telemetry: `swing_deg`, `seam_deg`, `spin_turn_deg`, `bounce_height_m`, `release_speed_kph`, `impact_speed_kph`.
     - Contact telemetry: `contact_quality` (`0..100`), `timing_delta_ms`, `shot_angle_deg` (`0..360`), `distance_m`, `crossed_boundary_m` (checked against `BoundaryDimensions`), `is_in_air`, `edge_type` (none/thick/thin/inside).
     - Candidate outcome (raw physics proposal — **before** `m02` free-hit/rule filtering!): candidate `runs_off_bat`, candidate `ExtraType` (wide/no-ball from line/overstep variance), candidate `DismissalType`, `is_boundary_4`, `is_boundary_6`, `is_overthrow`, `is_misfield`, and **`WhyItHappenedRecord` (`CL-03`)** with structured cause key + diagnostic tokens.
   - `default_dt_sec` documented (`1.0 / 120.0`), with **zero tunneling / zero NaN / zero Inf** guards across all valid and boundary inputs.
4. **Calibrated Realism Curves (Preliminary — Tuned Further in Sprint 1.6 10,000-Match Sim):**
   - **Pitch profile separation:** `GreenSeam` boosts swing/seam movement and pace edges; `SpinTurner` boosts turn/variable bounce on worn zones; `FlatRoad` reduces deviation and rewards clean timing; `Balanced` sits mid-envelope.
   - **Fatigue & comfort sensitivity (`RL-SIM-03`):** Higher bowler `fatigue` reduces accuracy and speed slightly (raising wide/no-ball and hit-me probability); higher batter `balls_faced` / `comfort_vs_pace` / `comfort_vs_spin` widens sweet-spot timing window.
   - **Reverse swing / old ball cue:** Older scuffed balls (`ball_age_balls >= 60` in longer modes) shift conventional swing down and seam/reverse/spin grip up.
   - **Honest `WhyItHappenedRecord` (`CL-03`):** Every wicket, edge, and notable boundary populates `primary_cause_key`, `timing_label`, `pitch_zone`, `ball_movement_deg`, `batter_comfort_pct`, `shot_risk_factor`, `fielder_reflex_margin_ms` (where relevant), and structured `summary_tokens` — derived strictly from the *actual* computed physics values (zero post-hoc fabricated explanations!).
   - **Deterministic PRNG:** Uses `cl::core::SeededRng` exclusively (never `<random>` / `std::mt19937`).

### 3.3 Explicitly Out of Scope for Sprint 1.5
- **NO** match state machine, toss, full innings loop, scorecard aggregation, partnership tracking, Player of the Match formula, or ROI report (`CL-10`) → **Sprint 1.6 (`m04_match_sim`)**.
- **NO** match tactical AI (bowler selection, field traps, batting intent AI) → **Sprint 1.6/later `m07` extension**.
- **NO** replay file serialization or crash/diagnostic bundle export → **Sprint 1.6 (`m09_replay_diag`)**.
- **NO** save/load atomic writes or backup ring → **Sprint 1.7 (`m08_save_serializer`)**.
- **NO** CLI bridge or HTML/CSS/JS 2D UI → **Sprint 1.8 (`cli_test_harness`, `proto_2d_ui`)**.
- **NO** duplicating `m06_career_world` team/squad/Playing XI/substitute/reserve validation.
- **NO** Unreal Engine 5 actors, Blueprints, 3D aerodynamic Magnus-force mesh collisions, DRS Hawk-Path shaders, weather/rain/DLS-alternative math, Test-match follow-on/declarations, or online multiplayer (`M10`–`M12`).
- **NO** modifying `m01_core_types`, `m06_career_world`, `m05_auction_engine`, `m07_ai_decision_core`, Phase 0 docs, JSON sample data/schemas, or either root PDF.

---

## 4. Architecture & Dependency Analysis

```text
Layer B (Later):  m04_match_sim  (Sprint 1.6 — orchestrates M2 + M3 + M6 + M7)
                     │       │
                     ▼       ▼
Layer A (S1.5):  m02_rules   m03_ball_physics   ◄── Independent siblings! Zero cross-coupling.
                     │       │
                     ▼       ▼
Layer A (Done):    m01_core_types               ◄── Unchanged in Sprint 1.5!
```

### Key Architectural Decisions
1. **Sibling Isolation (`m02` ∦ `m03`):** Both `m02_rules_engine` and `m03_ball_physics` link **only** `cl::m01_core_types`. Neither includes headers from the other, nor from Layer B (`m04`–`m07`). This preserves strict unidirectional dependencies (`docs/04`), enables clean isolated unit testing, and allows Stage 2 UE5 to replace `m03` (2D Lite → Full 3D solver) without recompiling `m02`.
2. **Physics Proposes, Rules Dispose:** `m03` computes raw physical contact, movement, boundary crossings, and candidate extras/dismissals. `m02` independently enforces legality (no-ball/free-hit dismissal suppression, extra run accounting, strike swap, over/innings completion, Super Over lockouts). Sprint 1.6 (`m04_match_sim`) connects them cleanly in a deterministic pipeline.
3. **Engine-Independent Portable C++20:** Zero `<windows.h>`, `<Engine.h>`, `UObject`, `AActor`, `<jni.h>`, or `<iostream>` inside `core/`. Fixed-width types (`std::int32_t`, `std::int64_t`, `std::uint64_t`, `double`, `float`) everywhere. Zero `std::mt19937` / locale-dependent formatting inside `core/`.
4. **Low-Memory & Performance Discipline:** Honors `jobs: 4` in `CMakePresets.json`, zero new third-party dependencies, minimal heap allocations inside `step_delivery_fixed` (bounded compact sample array suitable for future mobile targets and 10,000-match Monte Carlo runs in `<15 s`).
5. **Reusing `m01_core_types` Directly:** Reuses `MatchPreset`, `SuperOverRules`, `Ruleset`, `PitchProfile`, `PitchZone`, `LineZone`, `BatIntent`, `ExtraType`, `DismissalType`, `BowlingStyle`, `BattingHand`, `Player`, `PlayerDynamicState`, `BoundaryDimensions`, `WhyItHappenedRecord`, `SeededRng`, `Result<T>`, and `ErrorCode` — zero duplicate enum/model definitions.

---

## 5. Planned Files & Public Interfaces (Design Only — No Code Written)

### 5.1 Files to Add (When Approved)
- `core/m02_rules_engine/CMakeLists.txt` — static library `cl_m02_rules_engine` (`cl::m02_rules_engine`), linking `cl::m01_core_types`, `cxx_std_20`.
- `core/m02_rules_engine/include/cl/rules/rules_engine.hpp` — `namespace cl::rules`:
  - `InningsBallState` (legal balls, total runs, wickets, over number, ball in over, free-hit active, striker/non-striker IDs, previous over bowler ID, target runs optional).
  - `DeliveryRuleInput` (raw candidate `ExtraType`, `runs_off_bat`, `extra_runs`, `overthrow_runs`, `is_misfield`, `is_boundary_4`, `is_boundary_6`, candidate `DismissalType`, `batters_crossed`, `is_final_ball_of_over` derived cleanly, `is_wide_penalty_configurable`).
  - `DeliveryRuleResolution` (`is_legal_delivery`, `credits_batter_runs`, `runs_added_to_batter`, `runs_added_to_extras`, `overthrow_runs_recorded`, `is_misfield_recorded`, `total_runs_added`, `is_wicket_allowed`, `final_dismissal`, `credit_bowler_wicket`, `next_ball_is_free_hit`, `swap_strike_after_ball`, `new_batter_on_strike`, `over_completed`, `violation_reason_key`).
  - `InningsEndResult` (`ended`, `reason` enum: `None`/`AllOut`/`OversComplete`/`TargetChased`).
  - `MatchOutcomeResult` (`status` enum: `InProgress`/`WinByRuns`/`WinByWickets`/`Tie`, `margin_runs`, `margin_wickets`, `winner_side`).
  - `SuperOverNomination` & `SuperOverEligibilityResult` (enforces 3 batters, 1 bowler, prior-bowler & dismissed-batter lockouts with safe fallback flag).
  - `NrrTeamInput` (`runs_scored`, `legal_balls_faced`, `is_all_out_batting`, `runs_conceded`, `legal_balls_bowled`, `is_all_out_bowling`, `overs_per_innings`, `balls_per_over`).
  - `RulesEngine` pure stateless class:
    - `evaluate_delivery(state, input, preset)`
    - `is_powerplay_over(over_number, preset)`
    - `can_bowler_bowl_over(bowler_id, overs_bowled, prev_bowler_id, preset)`
    - `check_innings_end(state, preset)`
    - `evaluate_match_outcome(first_innings_runs, second_innings_state, preset)`
    - `check_super_over_eligible(outcome, rules, super_overs_completed)`
    - `validate_super_over_nomination(nomination, rules, available_squad_ids, prior_bowler_ids, dismissed_batter_ids)`
    - `compute_nrr(input)` → `Result<double>`
- `core/m02_rules_engine/src/rules_engine.cpp`
- `core/m03_ball_physics/CMakeLists.txt` — static library `cl_m03_ball_physics` (`cl::m03_ball_physics`), linking `cl::m01_core_types`, `cxx_std_20`.
- `core/m03_ball_physics/include/cl/physics/ball_physics.hpp` — `namespace cl::physics`:
  - `DeliveryVariation` enum (`Stock`, `InSwing`, `OutSwing`, `Seam`, `SlowerCutter`, `Yorker`, `Bouncer`, `OffBreak`, `TopSpin`, `GooglyArmBall`).
  - `PitchZoneWear` (`wear_01`, `rough_01`, `crack_01`, `deliveries_pitched`).
  - `PitchConditionState` (`profile`, `hardness`, `grass_cover`, `moisture`, `ball_age_balls`, `ball_size`, 4-entry `PitchZoneWear` map/array, `BoundaryDimensions`).
  - `TrajectorySample` (`t_sec`, `x_m`, `y_m`, `z_m`).
  - `FieldContext` (`is_powerplay`, `boundary_protection_01`).
  - `DeliveryInput` & `BatterActionInput` (with `balls_faced_this_innings` settling-in hook for `CL-06`).
  - `DeliveryPhysicsResult` (movement telemetry, contact telemetry, `shot_angle_deg`, `distance_m`, `crossed_boundary_m`, `is_in_air`, candidate extra/dismissal/runs/4/6/overthrow/misfield, compact `trajectory_samples`, `WhyItHappenedRecord`, `is_valid_input`, diagnostic error).
  - `BallPhysicsKernel` stateless interface:
    - `make_initial_pitch_state(profile, boundary_m, ball_size)`
    - `update_pitch_wear(state, zone, delivery_variation)`
    - `step_delivery_fixed(delivery, batter, pitch_state, field, rng, dt_sec = 1.0 / 120.0)`
- `core/m03_ball_physics/src/ball_physics.cpp`
- `tests/unit/test_m02_rules_engine.cpp`
- `tests/unit/test_m03_ball_physics.cpp`
- `tests/invariants/test_rules_physics_sanity.cpp` *(lightweight statistical & integration sanity bridge verifying `m03` outputs feed cleanly into `m02` across 5,000 synthetic deliveries — without building `m04`!)*
- `docs/16_SPRINT_1_5_COMPLETION_REPORT.md` *(created only after Sprint 1.5 implementation & verification succeed)*.

### 5.2 Existing Files to Modify (Minimal)
- `CMakeLists.txt` — add `add_subdirectory(core/m02_rules_engine)` and `add_subdirectory(core/m03_ball_physics)`.
- `tests/unit/CMakeLists.txt` — register `unit_m02_rules_engine` and `unit_m03_ball_physics`.
- `tests/invariants/CMakeLists.txt` — register `invariant_m02_m03_delivery_sanity`.

### 5.3 Files Strictly Preserved Unchanged
- `core/m01_core_types/*`, `core/m06_career_world/*`, `core/m05_auction_engine/*`, `core/m07_ai_decision_core/*`.
- All Phase 0 docs (`01`–`07`), `08`–`15`, JSON schemas/sample data, `en_keys.json` *(new string-key constants documented in Sprint 1.5; JSON sync scheduled cleanly in Sprint 1.8 unless user requests earlier)*, and both root PDFs.

---

## 6. Recommended Implementation Sequence (Inside Sprint 1.5)

1. **Pre-flight check:** Confirm `main` == `origin/main` == `d6403423929ab1dc4c1310060d585b8e9bbac94a` and clean working tree (plus approval of `docs/16_SPRINT_1_5_PLAN.md`).
2. **Implement `m02_rules_engine`:** CMake target, header contracts, pure MCC 2026 rules logic (extras, free hit, dismissals, strike swap, powerplays, bowler caps, innings/match outcomes, Super Over eligibility/nomination, NRR).
3. **Unit test `m02_rules_engine`:** Write exhaustive deterministic test cases covering every rule & edge case before moving to physics.
4. **Implement `m03_ball_physics` (2D Lite):** CMake target, pitch/wear/boundary/ball-size state, fixed-timestep-ready `step_delivery_fixed`, calibrated movement/contact/shot-zone model, authentic `WhyItHappenedRecord` telemetry.
5. **Unit test `m03_ball_physics`:** Determinism, NaN/Inf/bounds checks, pitch-profile sensitivity, wear progression, fatigue/comfort sensitivity, boundary-dimension & `ball_size` effects, `WhyItHappenedRecord` accuracy, invalid-input guards.
6. **Add `m02` + `m03` integration sanity invariant:** Run `5,000` synthetic deliveries feeding `m03` → `m02`, checking zero rule violations, zero NaN/Inf, plausible scoring/extras/dismissal bands, and strict `free_hit` / `no_ball` enforcement.
7. **Full Debug + Release verification:** Configure & build both presets (`jobs: 4`), confirm **0 warnings / 0 errors**, pass **all 9 CTests** (6 existing Sprint 1.1–1.4 tests + 3 new Sprint 1.5 tests), run JSON validation (`7/7`), and run `core/` portability scan (including no `<random>`/`std::mt19937`).
8. **Report, commit & push:** Write `docs/16_SPRINT_1_5_COMPLETION_REPORT.md`, commit cleanly, push normally to `origin/main`, verify local `HEAD` == `origin/main`, confirm clean working tree, and **STOP before Sprint 1.6**.

---

## 7. Detailed Acceptance Criteria & Test Strategy

### 7.1 `unit_m02_rules_engine` (~70–90 targeted assertions)
- [ ] **Extras:** Wide adds penalty+running extras without incrementing legal ball; No-ball adds penalty+bat/extras without incrementing legal ball and sets `next_ball_is_free_hit = true`; consecutive wide/no-ball on a free hit **preserves** free-hit status; `Bye`/`LegBye` credit `0` runs to batter.
- [ ] **Overthrow vs. Misfield (MCC 2026):** `overthrow_runs` and `is_misfield` tracked separately from bat/extra running; totals sum exactly with zero double counting.
- [ ] **Dismissals:** On a legal non-free-hit delivery, all 6 dismissal types valid (`RunOut` sets `credit_bowler_wicket = false`; others `true`). On a `NoBall` OR `is_free_hit == true`, `Bowled`/`Caught`/`Lbw`/`Stumped`/`HitWicket` are suppressed (`is_wicket_allowed = false`, `final_dismissal = None`); `RunOut` remains legal. Stumping off a `Wide` (non-free-hit) stays legal.
- [ ] **Strike Rotation:** Odd runs swap strike; even runs hold strike; end-of-over swaps strike; odd runs on ball 6 result in same batter facing ball 1 of next over; `Caught` dismissal places incoming batter on strike regardless of crossing (MCC 2026 Law 18.11).
- [ ] **Powerplay & Bowler Caps:** Overs `0..powerplay_overs-1` return `true`, `powerplay_overs+` return `false`; bowler blocked if `overs_bowled >= max_overs_per_bowler` or `bowler_id == previous_over_bowler_id` (and invalid empty IDs / negative counts rejected). Works across `quick_2`, `quick_5`, `full_t20`.
- [ ] **Innings End & Match Outcome:** Stops at `10` wickets (T20) or `2` wickets (Super Over), at `overs_per_innings * balls_per_over` legal balls, or immediately when chasing team reaches `target = first_innings + 1`. Accurately classifies `WinByRuns`, `WinByWickets`, `Tie`, `InProgress`.
- [ ] **Super Over Rules:** Tied match triggers eligible; `repeat_on_tie` triggers Super Over #2+ on subsequent tie; `lock_previous_bowler_on_repeat` and `lock_dismissed_batters_on_repeat` reject locked players when replacements exist, and cleanly allow fallback only when squad lacks unlocked players. Rejects duplicate batters, <3 batters, or non-squad IDs.
- [ ] **NRR Math:** Verifies exact `(runs_scored / overs_faced) - (runs_conceded / overs_bowled)` including fractional overs (`19.3` = `117/6 = 19.5` overs, **not** `19.3`), **all-out denominator = full `overs_per_innings`**, and clean structured error on `0` balls faced/bowled without all-out or invalid `balls_per_over <= 0`.
- [ ] **Invalid Inputs:** Negative runs, negative wickets, invalid `balls_per_over`, or `over_number < 0` rejected cleanly without silent mutation or crashes.

### 7.2 `unit_m03_ball_physics` (~60–80 targeted assertions)
- [ ] **Determinism:** Identical `(DeliveryInput, PitchConditionState, Seed)` yields **bit-for-bit identical** trajectory samples, movement angles, runs, dismissal candidate, and `WhyItHappenedRecord` across repeated calls.
- [ ] **Fixed-Timestep & Bounds Safety:** Positive `dt_sec` (`1/120`, `1/240`) produces finite (`!isnan && !isinf`) trajectory samples monotonically advancing in time; invalid `dt_sec <= 0`, NaN inputs, or extreme out-of-range ratings are rejected cleanly (`is_valid_input == false`).
- [ ] **Pitch Profile Differentiation (Deterministic Batch Comparison):** Over a fixed-seed batch (e.g., 500 balls per pitch):
  - `GreenSeam` produces higher average seam/swing deviation than `FlatRoad`.
  - `SpinTurner` produces higher average spin turn than `FlatRoad` / `GreenSeam`.
  - `FlatRoad` produces higher average `contact_quality` / run rate than `GreenSeam` / `SpinTurner`.
- [ ] **Progressive 4-Zone Pitch Wear:** Repeated deliveries on `GoodLength` raise its `wear_01` and `deliveries_pitched` without mutating untouched zones; worn zones measurably increase bounce variance / turn.
- [ ] **Fatigue, Form & Settling-In (`RL-SIM-03`, `CL-06`):** High bowler fatigue measurably lowers speed/control; high batter `balls_faced_this_innings` / comfort measurably improves timing window / contact quality.
- [ ] **Boundary Dimensions & `ball_size` Parity (`REQ-STR-05`):** Smaller `BoundaryDimensions` (e.g., women's/compact oval `58 m` vs men's `72 m`) turns identical medium-hit `distance_m` into a boundary more often; `ball_size` `1`/`2`/`3` runs cleanly without hardcoded men's assumptions.
- [ ] **Honest `WhyItHappenedRecord` (`CL-03`):** Every wicket candidate emits non-empty `primary_cause_key`, `timing_label`, matching `pitch_zone`, and numeric movement/comfort/risk fields matching the actual computed physics outputs.

### 7.3 `invariant_m02_m03_delivery_sanity` (5,000-Delivery Pipeline Invariant)
- [ ] Runs `5,000` synthetic deliveries through `m03` → `m02` across all 4 `PitchProfile` values, all 3 `BatIntent` values, and all bowling styles (`Pace`, `Med`, `Spin`).
- [ ] Verifies **0** NaN/Inf values, **0** illegal wickets allowed on free hits / no-balls, **0** negative run additions, **0** empty `WhyItHappenedRecord` keys on wickets, **0** legal-ball increments on wides/no-balls.
- [ ] Reports actual observed scoring rate, extras %, and wicket-type share (sanity bounds check only; full 10,000-match T20 balance calibration belongs to Sprint 1.6).
- [ ] Verifies Debug/Release identical totals for fixed seed, executing comfortably fast (`<5 s` Release).

### 7.4 Cross-Cutting & Regression Gates
- [ ] **All 6 existing Sprint 1.1–1.4 CTests pass unchanged:** `unit_m01_core_types` (`1172/1172`), `unit_m06_career_world` (`149/149`), `unit_m05_auction_engine` (`94/94`), `unit_m07_ai_decision_core` (`79/79`), `invariant_m05_auction_fuzz` (`1,000` auctions), `invariant_m07_ai_auction_sim` (`200` auctions).
- [ ] **Total CTests Passing:** **`9/9` in both Debug and Release**.
- [ ] **Compiler Cleanliness:** **0 warnings, 0 errors** under MSVC `/W4 /permissive- /utf-8` (Debug & Release, `jobs: 4`).
- [ ] **Portability Scan (`core/`):** Zero matches for `<windows.h>`, `<Engine.h>`, `UObject`, `AActor`, `<jni.h>`, `<iostream>`, or `<random>`/`std::mt19937`.
- [ ] **JSON Validation:** `7/7` valid via Node.js.

---

## 8. Risks, Realism Safeguards & Mitigations

| Risk | Severity | Mitigation in Sprint 1.5 |
| :--- | :---: | :--- |
| **Floating-point divergence (Debug vs Release / Win64 vs Android ARM64)** | Medium | Avoid `fast-math`, keep math simple IEEE-754 `double`/`float`, use `cl::core::SeededRng` exclusively, test exact Debug/Release parity on the 5,000-delivery invariant. |
| **Over-tuned arcade scoring or unrealistic wicket bursts** | High | Anchor physics curves to realistic T20 envelopes (`docs/06` §4: avg 155–182, extras 4–7%, caught 60–68%), verify pitch-profile deltas in S1.5, and run full 10,000-match calibration in S1.6. |
| **Post-hoc / fake `WhyItHappenedRecord` explanations (`CL-03`)** | High | Compute `WhyItHappenedRecord` directly inside `m03` from the exact numeric variables that decided contact/edge/beaten-bat — never generate unrelated flavor text after the outcome. |
| **MCC 2026 edge-case regressions (free-hit chains, caught-crossing, Super Over locks)** | High | Isolate every rule in pure stateless `m02` functions and test every edge case explicitly (including multi-no-ball free-hit chains and tiny-squad Super Over fallback). |
| **Duplicating `m06_career_world` XI validation** | Medium | Explicit architectural boundary: `m02` owns *in-match* rules only; `m06` owns *team/squad/XI/sub/reserve* validation. |
| **Unbounded heap allocations / slow Debug tests on 15.65 GB laptop** | Low–Med | Keep `trajectory_samples` compact (`~12–24` samples in 2D Lite), keep `jobs: 4`, avoid unnecessary container copying in hot loops. |
| **Missing localization keys for new `WhyItHappened` / hit-wicket events** | Low | Emit canonical string keys from `m02`/`m03` (`EVT_WICKET_HIT_WICKET`, `WHY_BEATEN_MOVEMENT`, etc.); keep `en_keys.json` & `m01` untouched during S1.5 and sync keys cleanly in S1.8 (`proto_2d_ui`) or earlier if explicitly approved. |
| **MSVC sandbox IPC (`C1902`) & GitHub network sandbox** | Known | Documented workflow: run `build_s13.bat` (or generalized `build_all.bat`) and `git push` outside restricted sandbox once approved. |

---

## 9. Realism, Fairness & Player Experience Check (`docs/12` 7-Gate)

| Gate Question | Sprint 1.5 Contribution |
| :--- | :--- |
| **Enjoyable?** | Pitch wear, free-hit tension, Super Over drama, and honest skill matchups create compelling stories for every ball. |
| **Realistic?** | MCC 2026 extras/Law 18.11/NRR rules + pitch-profile swing/seam/spin differentiation + fatigue & settling-in curves. |
| **Responsive?** | Stateless microsecond ball evaluation supports instant 2D clicks and future 120–240 Hz 3D stepping. |
| **Intuitive?** | Structured `WhyItHappenedRecord` keys turn physics math into crisp plain-language feedback in S1.8. |
| **Meaningful Decisions?** | Line/length, bowling style, pitch wear, and batting intent (`Defend`/`Rotate`/`Attack`) directly shift odds & wagon trajectories. |
| **Immersive?** | Distinct `BoundaryDimensions`, `ball_size` parity, and genuine ball-age / wear progression reward smart cricket reading. |
| **Reliable & Fair?** | Deterministic `SeededRng`, zero hidden rubber-banding, zero input-reading cheats, zero NaN/Inf crashes, Debug/Release parity. |

---

## 10. Definition of Done & Git Commit / Push Requirements

Sprint 1.5 is complete **only when ALL of the following hold:**
1. Both `core/m02_rules_engine` and `core/m03_ball_physics` compile as pure C++20 static libraries linking only `cl::m01_core_types`.
2. All 9 CTests pass (`100%`) in **both** Debug and Release with **0 compiler warnings and 0 errors**.
3. `core/` portability scan (`windows.h`, `Engine.h`, `UObject`, `AActor`, `jni.h`, `iostream`, `<random>`) reports **clean**.
4. Node.js JSON validation passes `7/7`.
5. Debug and Release `invariant_m02_m03_delivery_sanity` outputs match deterministically with `0` violations.
6. `docs/16_SPRINT_1_5_COMPLETION_REPORT.md` records exact files, metrics, test counts, observed physics distributions, compiler warnings/errors, and honest limitations.
7. Only Sprint 1.5 files (plus `docs/16_SPRINT_1_5_PLAN.md` if approved to include in commit) are staged — no unrelated files, PDFs, or prior modules altered.
8. Normal commit & push to `origin/main` (never force-push, rebase, or rewrite history), verified by `git rev-parse HEAD` == `git ls-remote origin refs/heads/main`, clean working tree.
9. **Stop after Sprint 1.5** — do **not** start Sprint 1.6 without explicit approval.

---

## 11. Unresolved Questions for User Approval (Before Implementation)

1. **Localization key sync:** May Sprint 1.5 introduce new canonical string-key constants inside `m02`/`m03` (keeping `m01_core_types` and `data/localization/en_keys.json` untouched until Sprint 1.8), **or** would you prefer adding `EVT_WICKET_HIT_WICKET` and `WHY_*` keys to `en_keys.json` + `m01` right away? *(Recommended: keep `m01` and `en_keys.json` untouched in S1.5 to preserve completed modules, and sync all new match/UI keys together in S1.8.)*
2. **Physics calibration scope:** Confirm **5,000 synthetic deliveries** (`invariant_m02_m03_delivery_sanity`) is the right S1.5 sanity gate, keeping the **10,000-match full T20 Monte Carlo balance run** in Sprint 1.6 (`m04_match_sim`) as planned in `docs/08`.
3. **Commit inclusion:** Confirm whether `docs/16_SPRINT_1_5_PLAN.md` should stay uncommitted during review and be committed together with Sprint 1.5 implementation once you approve Sprint 1.5.
