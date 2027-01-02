# 18 — Sprint 1.6 Technical Plan & Readiness Assessment (`m04_match_sim`)

**Status:** **PLANNING ONLY — Awaiting User Approval (Do NOT implement, modify code, commit, or push yet)**
**Date:** 31 December 2026
**Baseline Verified:** `main` == `origin/main` == `d7b35ccf74c98036ee4ffb95b80d73dc86024d30` (Sprint 1.5 complete, clean working tree)
**Planned Module:** **`core/m04_match_sim` (`cl::m04_match_sim`, `namespace cl::match`)** — Pure C++20 Engine-Independent Cricket Match Simulator

---

## 1. Sprint Objective

Integrate the completed **Layer A** foundation (`m01_core_types`, `m02_rules_engine`, `m03_ball_physics` 2D Lite) and **`m06_career_world` Lite** Playing XI validation into a complete, deterministic, headless **cricket match simulation engine** supporting:

- Full match lifecycle: initialization, toss, team/XI validation reuse, innings 1 & break, innings 2 chase, completion/result determination, and **Super Over tie-breaker loop** (plus standalone Super Over quick-launch).
- Ball-by-ball simulation honoring **physics proposes; rules dispose**, dynamic fatigue/settling-in/form/pressure, role-aware tactical decisions via a **read-only, zero-peeking `ITacticalController` contract** (avoiding any circular dependency with `m07_ai_decision_core`).
- Complete, auditable match statistics and scorecards verified by folding directly over the emitted `BallOutcomeEvent` log.
- Structured presentation-ready snapshots and events for future PC/Android/2D UI shells (zero UI/graphics code in this sprint).
- Honest **10,000-match T20 Monte Carlo calibration assessment** against the target envelope (`155–182` 1st-innings avg / `7.75–9.10 rpo` / `4–7%` extras), treating targets as diagnostic benchmarks rather than artificial caps.

---

## 2. Current Architecture Assessment

### 2.1 Verified Repository & Module Status

| Module | Layer | Commit | Status | Reusable Capabilities for `m04_match_sim` |
| :--- | :---: | :--- | :--- | :--- |
| **`m01_core_types`** | A | `acc14a1` | Complete (`1172/1172`) | Stable IDs, enums, `SeededRng` (SplitMix64 + xoshiro256**), `Result<T>`, `Player`, `PlayerDynamicState`, `Team`, `Ruleset`, `MatchPreset`, `SuperOverRules`, `BallOutcomeEvent`, `WhyItHappenedRecord` |
| **`m02_rules_engine`** | A | `d7b35cc` | Complete (`125/125`) | MCC 2026 legality, `Wide`/`NoBall`/`Bye`/`LegBye`, overthrow/misfield, free-hit chains, dismissal suppression, Law 18.11 strike rotation, powerplay/bowler caps, innings/match outcomes, Super Over eligibility & lockouts, NRR |
| **`m03_ball_physics`** | A | `d7b35cc` | Complete (`113/113`) | Fixed-timestep `step_delivery_fixed` (`1/120 s`), 4-zone isolated pitch wear, `PitchProfile` curves, ball-age shift, fatigue/settling-in comfort, `ball_size` & `BoundaryDimensions` parity, compact trajectory (`<= 24` samples), physically derived `WhyItHappenedRecord` |
| **`m06_career_world`** | B | `c70da42` | Complete (`149/149`) | `TeamManager`, `MatchdaySelection`, `SquadRulesPolicy`, `validate_matchday_selection(...)`, `is_bowling_option(...)`, `is_wicketkeeper_option(...)` |
| **`m05_auction_engine`** | B | `02fb2c2` | Complete (`94/94` + `1,000` fuzz) | Out of `m04` dependency path (future caller supplies post-auction squads via `m06`) |
| **`m07_ai_decision_core`** | B | `d640342` | Complete (`79/79` + `200` sims) | **Auction AI only today** — links `m05_auction_engine`; does **not** yet implement match tactical AI |
| **`m04_match_sim`** | B | — | Empty skeleton | **Target of Sprint 1.6** |
| **`m09_replay_diag`** | B | — | Empty skeleton | Deferred to Sprint 1.6b/1.7 (see §14; `m04` emits deterministic event logs + digest hash ready for `m09`) |
| **`m08_save_serializer`** | B | — | Empty skeleton | Deferred to Sprint 1.7 |

### 2.2 Important Existing Data Observation
- `data/sample/fictional_players_sample.json` contains **24** fictional players (`23` men + `1` women's sample `PL_0024`), enough for two 11-player men's XIs (`22 <= 23`), **but not 8 full 11-player squads**.
- **Design implication:** Sprint 1.6 must **not** modify `data/sample/*.json`. The `10,000`-match Monte Carlo calibration test harness will construct realistic, deterministic in-memory 11-player squads (openers, anchors, finishers, keeper, pace/spin attack, all-rounders, tailenders across weak/average/strong skill tiers) to measure true cricket scoring envelopes fairly.

### 2.3 Why `m09_replay_diag` Is Deferred Out of Sprint 1.6
Although `docs/08_PHASE_1_PLAN.md` §2 pairs `m04_match_sim + m09_replay_diag`, the Sprint 1.6 planning mandate focuses strictly on **`m04_match_sim`** and excludes replay UI/systems. `m04_match_sim` will nonetheless record its initial `Seed`, `RulesetId`, `BallOutcomeEvent` sequence, and compute a lightweight deterministic **64-bit FNV-1a outcome digest** so `m09_replay_diag` plugs in cleanly in the next sprint with zero rework.

---

## 3. Dependency Graph (Strict Unidirectional — Zero Cycles)

```text
Layer B (Later):  m07_ai_decision_core (match AI extension, future)
                         │  (reads const MatchPublicSnapshot& only; implements ITacticalController)
                         ▼
Layer B (S1.6):   m04_match_sim  (uses built-in DefaultTacticalController when none injected)
                   ├──► m06_career_world  (reuses TeamManager + validate_matchday_selection + is_bowling_option)
                   ├──► m02_rules_engine  (rules, legality, free hits, Law 18.11, Super Over, NRR)
                   ├──► m03_ball_physics  (2D Lite physics, pitch wear, WhyItHappenedRecord)
                   └──► m01_core_types    (IDs, enums, SeededRng, Result<T>, DTOs)
```

**Why `m04_match_sim` MUST NOT link `m07_ai_decision_core`:**
- `m07_ai_decision_core` currently implements **auction** AI only and depends on `m05_auction_engine`.
- In Sprint 1.4 we established the clean downward pattern: **`m05` exposes read-only `AuctionPublicSnapshot` → `m07` consumes it without `m05` knowing `m07` exists**.
- Mirroring that exact pattern for matches (`m04` exposes read-only `MatchPublicSnapshot` + `ITacticalController` → future `m07` match-AI plugs in downward) guarantees:
  1. **Zero circular dependencies** (`m04 ∦ m07`).
  2. **Zero modifications** to `m01_core_types`, `m05_auction_engine`, `m06_career_world`, or `m07_ai_decision_core`.
  3. **Zero peeking:** tactical controllers only ever receive `const MatchPublicSnapshot&` (never mutable engine state or private human inputs).

---

## 4. Proposed Module Design (`core/m04_match_sim/`)

### 4.1 Planned Files (Design Only — Not Created Yet)
- `core/m04_match_sim/CMakeLists.txt` — static library `cl_m04_match_sim` (`cl::m04_match_sim`), linking `cl::m01_core_types`, `cl::m02_rules_engine`, `cl::m03_ball_physics`, `cl::m06_career_world`, `cxx_std_20`.
- `core/m04_match_sim/include/cl/match/match_types.hpp` — `MatchPhase`, `TossDecision`, `MatchConfig`, `CaptainDeliveryCommand`, `MatchPublicSnapshot`, `BatterScorecardEntry`, `BowlingScorecardEntry`, `ExtrasBreakdown`, `FallOfWicket`, `PartnershipEntry`, `InningsScorecard`, `SuperOverSummary`, `MatchScorecard`, `MatchEventRecord`.
- `core/m04_match_sim/include/cl/match/tactical_controller.hpp` — `ITacticalController` abstract interface + `DefaultTacticalController` (deterministic, explainable, role- and situation-aware baseline AI consuming strictly `const MatchPublicSnapshot&`).
- `core/m04_match_sim/include/cl/match/match_sim.hpp` — `MatchSimEngine` public API.
- `core/m04_match_sim/src/tactical_controller.cpp` — baseline bowling/batting/Super Over nomination strategy & explainable decision reason keys.
- `core/m04_match_sim/src/match_sim.cpp` — complete lifecycle, ball loop, stats aggregator, digest hash, snapshot builder.

### 4.2 Core Public API (`MatchSimEngine`)
- **Initialization & Validation:**
  - `initialize_match(config, team_mgr, team_a_id, team_b_id, seed)` → `Result<bool>`
    - Reuses `cl::career::TeamManager::validate_matchday_selection(...)` for both teams (never duplicates XI rules!).
    - Validates `MatchPreset`, `SuperOverRules`, `ball_size` (`1..3`), `BoundaryDimensions`, and unique opposing team IDs.
  - `initialize_standalone_super_over(config, team_mgr, team_a_id, team_b_id, seed)` → `Result<bool>`
    - Launches directly in `MatchPhase::SuperOverSetup` for rapid testing and quick-play mode.
- **Toss & Setup:**
  - `perform_toss(optional_caller_choice = std::nullopt)` → `Result<TossResult>` (uses `SeededRng`; winner selects Bat/Bowl via `ITacticalController` or explicit command).
  - `start_super_over_innings(batting_nomination, bowling_nomination)` → `Result<bool>` (validates via `m02_rules_engine::validate_super_over_nomination(...)` enforcing repeat lockouts and tiny-squad fallback).
- **Ball-by-Ball & Convenience Stepping:**
  - `step_ball(human_cmd_override = std::nullopt)` → `Result<MatchEventRecord>`
  - `simulate_over(max_deliveries_safety = 30)` → `Result<std::vector<MatchEventRecord>>`
  - `simulate_innings()` → `Result<InningsScorecard>`
  - `simulate_match(max_super_overs = 5)` → `Result<MatchScorecard>` *(safety cap prevents infinite pathological loops while reporting exact tie status if still level at cap)*
- **Read-Only Queries & Snapshots (UI/AI-Ready):**
  - `phase() const noexcept`
  - `get_public_snapshot() const` → `MatchPublicSnapshot` *(read-only, zero private data)*
  - `get_scorecard() const` → `const MatchScorecard&`
  - `get_event_log() const` → `const std::vector<MatchEventRecord>&`
  - `compute_state_digest() const noexcept` → `std::uint64_t` (64-bit FNV-1a digest across key match totals & every ball event)

### 4.3 Match State Ownership & Error Handling
- `MatchSimEngine` **owns** mutable runtime match state exclusively: `SeededRng`, `PitchConditionState`, per-player match `PlayerDynamicState` (fatigue, form, comfort), per-innings ball state, batting/bowling/extras/FOW/partnership accumulators, Super Over history, and the ordered `event_log_`.
- Immutable player/team templates are copied (or snapshotted) during `initialize_match` so the caller's `TeamManager` is never mutated by a match.
- Every invalid transition (stepping before toss, bowling a consecutive over, nominating a locked Super Over player, empty IDs, stepping a completed match, invalid `dt_sec`) returns explicit `cl::core::Result<T>` errors without corrupting current match state.
- Zero exceptions required across the public API; zero `std::cout` prints inside `core/`.

---

## 5. Match Lifecycle State Machine

```text
PRE_MATCH (Teams/XIs validated via m06)
    │
    ▼  perform_toss()
TOSS_COMPLETE
    │
    ▼  (auto-start Innings 1)
INNINGS_1  ◄────────────────────────────────────────────┐
    │  (m02::check_innings_end == true)                 │
    ▼                                                   │ (next over / legal ball)
INNINGS_BREAK  (reset ball age/batter state; retain pitch wear across innings!)
    │
    ▼
INNINGS_2  (target = innings_1_runs + 1)
    │  (m02::check_innings_end == true)
    ▼
EVALUATE_OUTCOME (m02::evaluate_match_outcome)
    ├── WinByRuns / WinByWickets ──► COMPLETED
    └── Tie & repeat/eligible ─────► SUPER_OVER_SETUP ──► SUPER_OVER_INNINGS_1
                                          ▲                     │
                                          │ (still tied)        ▼
                                          └────────── SUPER_OVER_INNINGS_2 ──► COMPLETED
```

- **Pitch continuity:** Progressive 4-zone pitch wear accumulated in Innings 1 **persists into Innings 2 and Super Overs**, while `ball_age_balls` resets cleanly to `0` at the start of each new innings (new ball!).
- **Super Over order (MCC/ICC standard):** Team batting **second** in the main match bats **first** in Super Over #1; order alternates on repeat Super Overs.
- **Standalone Super Over:** Starts directly at `SUPER_OVER_SETUP`, skipping main-match innings (`is_standalone_super_over = true`).

---

## 6. Ball-by-Ball Simulation Pipeline (`step_ball`)

For each delivery in an active innings:

1. **Pre-ball guards:** Confirm active innings phase, non-completed over (else rotate/select eligible bowler via `ITacticalController` + verify via `m02::can_bowler_bowl_over`), valid striker/non-striker/bowler.
2. **Read-only tactical snapshot:** Build `MatchPublicSnapshot` (current score, wickets, overs, legal balls, target, RRR, current RR, powerplay flag, active free hit, pitch profile + zone wear summary, bowler workload/fatigue, striker balls faced/comfort, available bowling options).
3. **Tactical selection (explainable, zero-peeking):**
   - Batter intent (`Defend` / `Rotate` / `Attack`) + optional preferred shot angle.
   - Bowler `PitchZone`, `LineZone`, `DeliveryVariation`, and `effort_level`.
   - Record decision reason key (e.g., `AI_TAC_DEFEND_COLLAPSE`, `AI_TAC_DEATH_YORKER`, `AI_TAC_CHASE_SURGE`).
4. **Physics proposes (`m03_ball_physics`):**
   - Call `BallPhysicsKernel::step_delivery_fixed(delivery, batter, pitch_state, field, rng, dt_sec)`.
   - If `!phys.is_valid_input`, abort cleanly via `Result::fail` with zero state mutation.
5. **Rules dispose (`m02_rules_engine`):**
   - Pass candidate extra, runs, overthrow/misfield flags, boundaries, dismissal, crossing flag into `RulesEngine::evaluate_delivery(innings_state, rule_in, preset)`.
   - If a dismissal is suppressed (e.g., `Bowled` on `NoBall` or `FreeHit`), keep `violation_reason_key` in the event record.
6. **Fielder assignment (lightweight, role-aware):** For `Caught`, `RunOut`, and `Stumped` (`wicketkeeper_id`), deterministically select an eligible fielding player (weighted by `field_reflex` / keeper role) for accurate scorecard attribution.
7. **State update (atomic commit):**
   - Update `pitch_state` via `m03::update_pitch_wear(...)` (only on pitched deliveries; e.g., skip or flag clearly for no-ball/full toss).
   - Update bowler fatigue (increases per legal ball + effort; small recovery between spells), batter settling-in (`balls_faced_this_innings`), batter comfort vs. pace/spin, and pressure/confidence delta (boundaries boost batter confidence slightly; dots/wickets lift bowler confidence slightly).
   - Update scorecard accumulators (team runs/wickets/balls, batter R/B/4s/6s/dismissal, bowler balls/runs/wickets/wides/no-balls/maidens, extras breakdown, fall of wickets, current partnership).
   - Apply strike rotation & `new_batter_on_strike` (strictly from `m02` output — Law 18.11 compliant!).
   - Append complete `MatchEventRecord` (containing `cl::core::BallOutcomeEvent`, `WhyItHappenedRecord`, compact trajectory samples, `decision_reason_key`, pre/post score summary, `is_free_hit`, `is_powerplay`, `rule_violation_key`, and commentary template key).
8. **Transition checks:** Check `m02::check_innings_end` (terminate immediately on `AllOut`, `OversComplete`, or `TargetChased`); otherwise handle end-of-over maiden check, over counter increment, and next-bowler flag.

---

## 7. AI & Player Behaviour (`DefaultTacticalController`)

Driven strictly by `const MatchPublicSnapshot&` + `SeededRng` — zero peeking, zero hidden rubber-banding, zero input reading:

- **Batting intent factors:**
  - *Phase:* Powerplay favors assertive rotation/attack; middle overs balance rotation & wicket preservation; death overs (`last 25%`) escalate attacking intent.
  - *Wickets in hand:* Low wickets (tailenders or collapse `>= 6` down) bias toward `Defend`/`Rotate`; abundant wickets late bias toward `Attack`.
  - *Skill & role differentiation:* Batters with higher `bat_power` + `bat_timing` attack more confidently than anchors or tailenders (`primary_role == PaceBowler`/`SpinBowler` with low bat ratings).
  - *Chase pressure (RRR vs. CRR):* High required rate forces higher risk; low required rate promotes safe rotation.
  - *Settling-in (`CL-06`):* New batters (`balls_faced < 6`) play slightly more conservatively unless RRR demands urgency.
  - *Free hit:* Strong bias to `Attack` since bowler-credited dismissals are impossible!
- **Bowling strategy factors:**
  - *Bowler rotation:* Selects eligible bowlers (`m02::can_bowler_bowl_over`) prioritizing `bowling_priority_ids`, remaining over quota, lower fatigue, and phase suitability (`bowl_death` in death overs, `bowl_swing`/`bowl_seam` in Powerplay, spin in middle overs especially on `SpinTurner`).
  - *Line/length/variation:* Matches `BowlingStyle` (`Fast`/`Med` vs. `OffSpin`/`WristSpin`/`LeftArmOrth`/`LeftArmWrist`) and `PitchProfile` + zone wear (e.g., attacking worn `GoodLength` rough with spin; mixing `Yorker` / `SlowerCutter` in death overs).
- **Fatigue & confidence effects:**
  - Accumulated bowler workload increases `fatigue` (`0..100`), feeding directly into `m03`'s existing speed/accuracy curve.
  - Batter `comfort_vs_pace` / `comfort_vs_spin` and `balls_faced_this_innings` evolve naturally during the innings.
  - Both sides' decisions remain 100% deterministic under fixed `Seed`.

---

## 8. Statistics, Scorecards & Presentation-Ready Events

### 8.1 Scorecard Data (`InningsScorecard` & `MatchScorecard`)
- **Team totals:** `total_runs`, `total_wickets`, `legal_balls`, `overs_display` (e.g., `19.3` formatted strictly from `legal_balls`), `current_run_rate`, `required_run_rate` (when chasing), `is_all_out`, `target_runs`.
- **Batter card (`BatterScorecardEntry`):** `player_id`, `batting_position`, `did_bat`, `is_out`, `runs`, `balls_faced` *(includes no-balls faced, excludes wides!)*, `fours`, `sixes`, `strike_rate`, `dismissal_type`, `dismissal_bowler_id`, `dismissal_fielder_id`, `dismissal_key`.
- **Bowling card (`BowlingScorecardEntry`):** `player_id`, `legal_balls_bowled`, `maidens` *(completed over with `0` runs charged to bowler — byes/leg-byes do NOT break a maiden!)*, `runs_conceded` *(bat runs + wides + no-balls + bat-overthrows; excludes byes & leg-byes!)*, `wickets` *(only when `credit_bowler_wicket == true`!)*, `economy`, `wides`, `no_balls`, `dot_balls`.
- **Extras breakdown (`ExtrasBreakdown`):** `wides`, `no_balls`, `byes`, `leg_byes`, `penalties`, `overthrows`, `total_extras` *(invariant: `wides + no_balls + byes + leg_byes` equals `runs_added_to_extras`, with `penalties`/`overthrows` cleanly audited without double-counting)*.
- **Fall of wickets (`FallOfWicket`):** `wicket_number`, `runs_at_fall`, `legal_balls_at_fall`, `batter_out_id`, `dismissal_type`, `bowler_id`.
- **Partnerships (`PartnershipEntry`):** `wicket_index` (`0` = opening stand), `batter_a_id`, `batter_b_id`, `runs`, `legal_balls`, `is_unbroken`.
- **Super Over summaries (`SuperOverSummary`):** ordered list of all Super Overs played (`innings_1`, `innings_2`, nominated batters/bowlers, outcome).
- **Match summary:** `match_id`, `seed`, `ruleset_id`, `winner_team_id`, `outcome_status`, `margin_runs`, `margin_wickets`, `win_margin_key`, `toss_winner_id`, `toss_decision`, `super_overs_played`, `event_digest_hash`.

### 8.2 Presentation Readiness (Zero UI Code)
Every `MatchEventRecord` exposes structured, localization-keyed data (ball outcome, `WhyItHappenedRecord`, compact trajectory samples, `decision_reason_key`, scoreboard delta, wicket/boundary flags, `over_completed` flag, `is_free_hit`, `is_powerplay`, commentary template key) so PC, Android, and Sprint 1.8's 2D HTML/CSS/JS pitch radar render directly from immutable snapshots with zero rules logic in UI layers.

---

## 9. Calibration Methodology (Addressing Sprint 1.5's `10.53 rpo`)

### 9.1 Diagnosed Root Causes of Sprint 1.5's Synthetic `10.53 rpo` / `3.29%` Extras
1. **Synthetic test-input inflation (not just physics!):** `test_rules_physics_sanity.cpp` pitted flat `80`-rating batters against `80`-rating bowlers on **100% of balls** (zero tailenders!), forced `1/3` `Attack` intent across all phases, and granted up to `+16` settling-in comfort across `0..24` balls regardless of batting order.
2. **Real physics parameters to measure & inspect carefully:**
   - In `core/m03_ball_physics/src/ball_physics.cpp`: `base_contact = 66.0` + comfort bonus (`12.0`) + skill edge (`28.0`) keeps mean contact quality very high when ratings match.
   - `dist_raw = (12.0 + 78.0 * q_norm * (0.45 + 0.55 * power_norm)) * intent_power` sends attacking shots over `66–72 m` boundaries readily.
   - `extras_pct = 3.29%` was **denominator-diluted** by `10.53 rpo` (`269/5000` = `5.38%` illegal-ball rate already produces `~4.1–4.5%` of runs once `rpo` drops into `7.75–9.10`!). Low `Bye`/`LegBye` occurrence also leaves extras slightly lean.

### 9.2 Two-Stage Honest Calibration Protocol (No Artificial Caps!)
- **Stage A — Measure Untouched `m03` Inside Realistic `m04` T20 Matches First:**
  - Run `10,000` full T20 matches with realistic 11-player rosters (openers/anchors/finishers/keepers/bowlers/tailenders), varied team strengths, all 4 `PitchProfile`s, and `DefaultTacticalController` situation-aware intents **without touching `m03_ball_physics`**.
  - Record full distributions: mean & std-dev of 1st-innings score, median, p5/p95 outliers, min/max scores, mean `rpo`, extras %, boundary 4/6 %, dot %, wickets/innings, dismissal-type split (Caught/Bowled/LBW/RunOut/Stumped), tie %, and pitch-profile deltas (`GreenSeam` vs. `FlatRoad` vs. `SpinTurner` vs. `Balanced`).
- **Stage B — Minimal, Physically-Justified Tuning Pass (Only If Needed & Approved):**
  - If Stage A still drifts meaningfully outside the target envelope (`155–182` avg 1st-innings / `7.75–9.10 rpo` / `4–7%` extras), tune **only** physical base constants in `m03_ball_physics/src/ball_physics.cpp` (never clamp match scores, never rubber-band innings totals, never alter `m03` public API!).
  - Re-run all `113` `m03` unit checks + `5,000`-delivery sanity test + `10,000`-match Monte Carlo after tuning, documenting exact before/after metrics and outlier causes!
  - **Preserving natural outliers:** Confirm the distribution still naturally generates rare thrilling collapses (`<115`) and blistering totals (`>220`) when strong batters dominate `FlatRoad` or seamers shred collapses on `GreenSeam`.

---

## 10. 10,000-Match Monte Carlo Testing Plan

Target executable: `tests/balance_sim/test_match_monte_carlo.cpp` (registered as `balance_m04_t20_10k` in CTest — consider Release fast path or keeping full 10,000 in Release and checking execution budget carefully so Debug CTest stays comfortable on the 15.65 GB laptop!).
- **Recommended runtime policy:** Verify `10,000` full T20 matches run in **`<15 s` in Release** (`docs/06` §4); in Debug, either verify full `10,000` if `<30–40 s` or measure actual Debug runtime first during implementation and document clearly (never silently skip invariants!).
- **Test matrix (balanced across 10,000 matches):**
  - `2,500` matches each on `GreenSeam`, `FlatRoad`, `SpinTurner`, `Balanced`.
  - Mix of equal, slightly skewed, and strong-vs-weak 11-player rosters (distinct batting/bowling/power/spin/death/tailender roles).
  - Diverse bowling mixes (pace-heavy, spin-heavy, balanced attack).
  - Track & print: avg/median/p5/p95/min/max 1st-innings scores, avg `rpo`, per-pitch averages, extras %, boundary % (`4s` and `6s`), dot %, avg wickets, dismissal breakdown %, tie %, outlier count (`<115` and `>220`), **0 conservation/rule violations**, and **elapsed wall time**.
- **Target envelopes (diagnostic calibration targets — not hard clamping!):**
  - Avg 1st-innings score: `155–182` (`GreenSeam` < `Balanced` < `FlatRoad`, `SpinTurner` lower than `FlatRoad`).
  - Avg run rate: `7.75–9.10 rpo`.
  - Extras: `~4–7%` of total runs.
  - Dismissal split target (`docs/06` §4): Caught `~60–68%`, Bowled `~15–20%`, LBW `~8–12%`, Run-out `~4–7%`, Stumped `~1–3%`.
  - Natural ties: `~0.5–1.5%` (plus dedicated standalone Super Over stress test: `1,000` Super Overs verifying tie-repeat & lockout logic!).

---

## 11. Detailed Acceptance Criteria

### 11.1 `unit_m04_match_sim` (~80–110 meaningful checks)
- [ ] **Initialization & XI reuse:** Rejects missing/invalid teams, identical opposing teams, illegal XIs (delegated to `m06_career_world::TeamManager::validate_matchday_selection`), bad presets, invalid `ball_size`/`BoundaryDimensions`.
- [ ] **Lifecycle & toss:** Rejects stepping before toss; toss deterministic under fixed seed; winner's Bat/Bowl choice sets innings order accurately; rejects stepping after `Completed`.
- [ ] **Format support:** Plays complete `quick_2`, `quick_5`, `full_t20`, and `standalone_super_over`.
- [ ] **Legal progression & bowler rules:** Legal balls never increment on wides/no-balls; bowler never bowls consecutive overs or exceeds `max_overs_per_bowler`; over ends cleanly after 6 legal balls.
- [ ] **Free-hit & Law 18.11 propagation:** Verifies `m02` free-hit chains and Law 18.11 caught-crossing strike assignment propagate accurately through `m04` striker/non-striker IDs.
- [ ] **Scorecard & stats precision:**
  - Batter `balls_faced` counts legal balls + no-balls faced, **excludes wides**.
  - Bowler `runs_conceded` includes bat runs + wides + no-balls + bat-overthrows, **excludes byes & leg-byes**.
  - Bowler `maidens` increments ONLY on completed over with `0` runs charged to bowler (byes/leg-byes preserve maiden!).
  - Bowler `wickets` excludes `RunOut`.
  - Extras breakdown matches total extras with zero double-counting.
  - Fall of wickets & partnership sums match team totals exactly.
  - Current run rate & required run rate match exact legal-ball overs (`19.3` = `19.5` overs!).
- [ ] **Super Over integration:** Tied match automatically launches Super Over; `2` wickets ends Super Over innings immediately; repeat tie invokes Super Over #2 with prior-bowler & dismissed-batter lockouts verified via `m02`; standalone Super Over works end-to-end.
- [ ] **Determinism & zero-peeking:** Identical `(config, squads, seed)` yields **bit-for-bit identical** `MatchScorecard`, `event_log`, and `compute_state_digest()`. `MatchPublicSnapshot` exposes strictly public state.
- [ ] **Skill & role differentiation:** Over a controlled batch, strong batting vs. weak bowling outscores weak batting vs. strong bowling significantly; tailenders strike lower than specialist batters.
- [ ] **Event-log reconstruction audit:** Helper folds over `event_log_` from scratch and asserts **exact equality** against every field in `MatchScorecard` (runs, wickets, legal balls, batter cards, bowler cards, extras, FOW, partnerships).

### 11.2 `invariant_m04_match_audit` (200 Full T20 Matches + 500 Super Overs)
- [ ] Runs `200` full T20 matches + `500` standalone Super Overs across varied pitches/rosters.
- [ ] Asserts **0** scorecard-vs-event-log mismatches, **0** illegal bowler consecutive/cap violations, **0** illegal free-hit/no-ball wickets, **0** NaN/Inf values, **0** negative totals, **0** duplicate batters on crease, and exact Debug/Release digest parity.

### 11.3 `balance_m04_t20_10k` (10,000-Match Monte Carlo)
- [ ] Executes `10,000` full T20 matches (`<15 s` Release target).
- [ ] Reports full distribution table (avg/median/p5/p95/min/max, per-pitch splits, extras %, boundaries %, dismissal split %, ties %, outliers) with `0` rule/scorecard violations.

### 11.4 Regression, Compiler, Portability & Git Gates
- [ ] All `9` existing Sprint 1.1–1.5 CTests pass unchanged (`12/12` total in both Debug & Release).
- [ ] **0 warnings, 0 errors** under MSVC `/W4 /permissive- /utf-8`, `jobs: 4`.
- [ ] `core/` portability scan clean (zero `<windows.h>`, `<Engine.h>`, `UObject`, `AActor`, `<jni.h>`, `<iostream>`, `<random>`/`std::mt19937`).
- [ ] JSON validation `7/7` valid.
- [ ] Normal commit & push to `origin/main`, verified matching local/remote SHA, clean working tree.

---

## 12. Risks & Mitigations

| Risk | Severity | Mitigation |
| :--- | :---: | :--- |
| **Circular dependency `m04 <-> m07`** | High | Mirror `m05 → m07` pattern: `m04` defines read-only `MatchPublicSnapshot` + `ITacticalController` + `DefaultTacticalController`; `m04` never links `m07`. |
| **Miscalibrated scoring / dismissal split after realistic rosters** | High | Measure Stage A untouched first; if off-envelope, apply minimal physically-justified `m03` constant calibration (API unchanged, re-verify all `m03` unit tests) — zero score clamping! |
| **Scorecard drift vs. ball-by-ball event log** | High | Single atomic commit inside `step_ball` + mandatory automated event-fold reconstruction audit checking every single match in unit & invariant tests. |
| **Infinite Super Over / illegal-ball loops** | Medium | Bounded safety caps (`max_deliveries_safety` per over, `max_super_overs` parameter) returning honest status rather than hanging. |
| **Slow Debug execution of 10,000 T20 matches (~2.4M balls!)** | Medium | Profile Debug vs Release immediately; optimize zero-allocation hot path inside `step_ball` (pre-reserved vectors, no `std::map` churn inside inner ball loop). Report exact wall times in completion report. |
| **Over-broad `m04` scope creeping into `m08`/`m09`/UI** | Medium | Keep `m04` strictly headless simulation + snapshot/digest. Leave replay files (`m09`), saves (`m08`), and HTML/JS UI (`proto_2d_ui`) to later sprints. |
| **Sample JSON only has 23 men's players** | Low | Keep `data/sample/*.json` untouched; generate deterministic multi-tier fictional 11-player test rosters in test fixtures. |

---

## 13. Recommended Implementation Sequence (Inside Sprint 1.6)

1. Confirm `main` == `origin/main` == `d7b35ccf74c98036ee4ffb95b80d73dc86024d30` and user approval (including calibration & `m09` split decisions below).
2. Create `core/m04_match_sim/{CMakeLists.txt, include/cl/match/match_types.hpp, include/cl/match/tactical_controller.hpp, include/cl/match/match_sim.hpp, src/tactical_controller.cpp, src/match_sim.cpp}`.
3. Register `m04_match_sim` in `CMakeLists.txt` and add `unit_m04_match_sim`, `invariant_m04_match_audit`, and `balance_m04_t20_10k` (`tests/balance_sim/CMakeLists.txt`).
4. **Stage A Calibration Run:** Build & run `10,000`-match Monte Carlo with untouched `m03_ball_physics` and record exact baseline stats.
5. **Stage B Calibration (only if approved & needed):** Adjust minimal physical constants in `m03_ball_physics/src/ball_physics.cpp` (preserving API and `113/113` checks), re-run full `m03` + `m02` + `m04` suites, and compare before/after distributions.
6. Run full Debug & Release builds + all `12` CTests (`jobs: 4`), portability scan, and JSON validation (`7/7`).
7. Write `docs/19_SPRINT_1_6_COMPLETION_REPORT.md` (with exact metrics, distributions, outlier analysis, warnings/errors, limitations), commit (including `docs/18_SPRINT_1_6_PLAN.md`), push normally to `origin/main`, verify remote SHA, confirm clean tree, and **STOP before Sprint 1.7**.

---

## 14. Explicit Exclusions (Not In Sprint 1.6)

- **NO** Unreal Engine 5 integration, 3D rendering, shaders, animations, or audio/commentary voice.
- **NO** online multiplayer networking or matchmaking.
- **NO** changes to `m05_auction_engine` or `m07_ai_decision_core` (auction AI remains untouched).
- **NO** `m08_save_serializer` atomic save/load or backup ring → **Sprint 1.7**.
- **NO** `m09_replay_diag` replay files/UI or crash bundle export → **Sprint 1.6b / 1.7**.
- **NO** `cli_test_harness` or HTML/CSS/JS `proto_2d_ui` → **Sprint 1.8**.
- **NO** career progression, tournament brackets/fixtures, standings tables, `CL-10` Value Delivered ROI, or Player of the Match formula *(can be added cleanly in a later sprint if desired)*.
- **NO** DRS Hawk-Path, weather/rain/DLS-alternative math, Test-match follow-on/declarations, or modifying `data/sample/*.json` / `en_keys.json` / root PDFs.

---

## 15. Definition of Done

1. `core/m04_match_sim` compiles cleanly as pure C++20 linking `cl::m01_core_types`, `cl::m02_rules_engine`, `cl::m03_ball_physics`, and `cl::m06_career_world` (zero circular dependencies, zero link to `m05`/`m07`).
2. `12/12` CTests pass (`100%`) in both Debug and Release with **0 warnings and 0 errors** (`jobs: 4`).
3. Event-log-to-scorecard reconstruction audit reports **`0` mismatches** across unit and invariant suites.
4. `10,000`-match Monte Carlo calibration report documents actual distributions, before/after (if tuned), outliers, and wall time (`<15 s` Release target).
5. `core/` portability scan clean (zero forbidden headers/`<random>`) and JSON validation `7/7`.
6. `docs/19_SPRINT_1_6_COMPLETION_REPORT.md` created; `docs/18_SPRINT_1_6_PLAN.md` + Sprint 1.6 code committed and pushed normally to `origin/main` with verified matching SHA and clean tree.
7. **Stop after Sprint 1.6** — do **not** start Sprint 1.7 without explicit approval.

---

## 16. Open Questions for Approval Before Implementation

1. **`m03_ball_physics` calibration permission:** Confirm that Sprint 1.6 should first measure **untouched `m03`** inside realistic `m04` 10,000-match T20 sims, and authorize a **minimal physical-constant tuning pass inside `core/m03_ball_physics/src/ball_physics.cpp` only** (zero API changes, keeping `113/113` checks passing) **if** the realistic T20 simulation drifts outside `155–182` / `7.75–9.10 rpo` / `4–7%` extras.
2. **Tactical AI placement (`ITacticalController`):** Confirm keeping `MatchPublicSnapshot` + `ITacticalController` + `DefaultTacticalController` inside `m04_match_sim` (zero circular dependency, mirroring the `m05 → m07` pattern) so `m07_ai_decision_core` stays untouched in Sprint 1.6.
3. **`m09_replay_diag` timing:** Confirm keeping `m09_replay_diag` out of Sprint 1.6 (with `m04` emitting event logs + FNV-1a digest hash ready for `m09`), implementing `m09_replay_diag` in a subsequent sprint.
4. **Optional Player of the Match:** Confirm excluding PoM formula from Sprint 1.6 (as planned above) or explicitly opting it in.
