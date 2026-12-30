# 05 — Complete Data Models, State Machines & Module Interfaces

> **Note:** Conceptual language-neutral interface contracts & data definitions (no implementation code). Companion JSON Schemas live in `data/schemas/`, fictional sample records live in `data/sample/`, and localization keys live in `data/localization/en_keys.json`.

---

## 1. Core Entity Data Models (`M1 CoreTypes`)

### 1.1 `Player` (Canonical Schema: `data/schemas/player.schema.json`)
| Field Group | Key Fields & Types | Constraints / Notes |
| :--- | :--- | :--- |
| **Identity** | `id` (`string`, immutable), `full_name` (`string`), `display_name` (`string`), `gender_pool` (`"men"\|"women"`), `nationality_code` (`string`), `is_overseas_in_default_league` (`bool`), `age` (`int 16–44`), `peak_age` (`int`) | Stable IDs prevent save corruption if names/kits are edited later. |
| **Classification** | `primary_role` (`enum`: Batter, Wicketkeeper, PaceBowler, SpinBowler, BattingAllRounder, BowlingAllRounder), `archetype_tags` (`array<string>`), `batting_hand` (`LHB\|RHB`), `bowling_style` (`enum`: None, Fast, FastMed, Med, OffSpin, LeftArmOrth, WristSpin, LeftArmWrist) | Archetypes power AI auction scarcity (e.g., `Finisher`, `DeathBowler`, `PP_Enforcer`). |
| **Ratings (0–100)** | `bat_pace`, `bat_spin`, `bat_power`, `bat_timing`, `bat_rotation`, `bat_temperament`, `bowl_speed_kph` (`number`), `bowl_accuracy`, `bowl_swing`, `bowl_seam`, `bowl_spin_turn`, `bowl_death`, `field_reflex`, `field_throw`, `keeping` | Separate calibrated baseline distributions for `men` vs `women` pools. |
| **Auction & Contract** | `cap_status` (`uncapped\|capped\|marquee`), `base_price` (`int64`), `potential_ceiling` (`int 0–100`), `previous_team_id` (`string\|null`), `retained_salary` (`int64\|null`), `clutch_rating` (`int 0–100`) | `potential_ceiling` stays hidden behind scouting bands in v1.0+, visible in Proto 1. |
| **Dynamic State** *(runtime)* | `current_form` (`float -15..+15`), `fatigue` (`float 0..100`), `comfort_vs_pace` (`0..100`), `comfort_vs_spin` (`0..100`), `career_memory_ref` (`id`) | Separated from immutable database template inside Save state. |

### 1.2 `Team / Franchise` (Canonical Schema: `data/schemas/team.schema.json`)
- **Fields:** `id`, `name`, `short_code` (3–4 chars), `city`, `primary_color_hex`, `secondary_color_hex`, `home_pitch_profile` (`green_seam\|flat_road\|spin_turner\|balanced`), `home_boundary_m` (`{straight, square}`), `is_human_controlled` (`bool`), `ai_personality` (`planner\|star_hunter\|value_analyst\|youth_builder\|rival\|none`).
- **Runtime Auction State:** `starting_purse`, `remaining_purse`, `retained_player_ids[]`, `squad_player_ids[]`, `rtm_cards_remaining`, `overseas_count`, `role_fill_counts{}` (computed live).
- **Runtime Playing XI State:** `playing_xi_ids[11]`, `captain_id`, `wicketkeeper_id`, `batting_order_ids[11]`, `bowling_priority_ids[]`.

### 1.3 `Ruleset` (Canonical Schema: `data/schemas/ruleset.schema.json`)
- **Fields:** `ruleset_id`, `ruleset_version`, `mcc_edition` (`"2026"`), `ball_size` (`1\|2\|3`), `format` (`t20\|quick_5\|quick_2\|super_over`), `overs_per_innings`, `balls_per_over` (`6`), `powerplay_overs`, `max_overs_per_bowler`, `super_over_enabled` (`bool`), `auction_rules` (`purse`, `min_squad`, `max_squad`, `max_overseas_squad`, `max_overseas_xi`, `max_retentions`, `retention_slabs[]`, `max_rtm_cards`, `increment_tiers[]`, `base_price_bands[]`).

### 1.4 Key Match & Auction Value Structs
- **`BallOutcomeEvent` (emitted by `M3`/`M4`):** `innings_index`, `over_number`, `ball_in_over`, `is_legal_delivery`, `striker_id`, `non_striker_id`, `bowler_id`, `pitch_zone` (`full_yorker\|good_length\|back_of_length\|short`), `line_zone` (`wide_off\|off_stump\|middle\|leg_stump\|wide_leg`), `delivery_type`, `bat_intent` (`defend\|rotate\|attack`), `contact_quality` (`0..100`), `timing_delta_ms` (`float`), `runs_off_bat`, `extra_type` (`none\|wide\|no_ball\|bye\|leg_bye`), `extra_runs`, `is_boundary_4`, `is_boundary_6`, `is_wicket`, `dismissal_type` (`none\|bowled\|caught\|lbw\|run_out\|stumped\|hit_wicket`), `fielder_id`, `shot_angle_deg` (`0..360`), `distance_m`, `why_card` (`WhyItHappenedRecord`), `localization_key`.
- **`WhyItHappenedRecord` (`CL-03`):** `primary_cause_key`, `timing_label`, `pitch_zone`, `ball_movement_deg`, `batter_comfort_pct`, `shot_risk_factor`, `fielder_reflex_margin_ms` (populated on catches/run-outs), `summary_tokens{}`.
- **`AuctionLotRecord`:** `lot_index`, `set_name`, `player_id`, `base_price`, `status` (`pending\|active\|sold\|unsold\|rtm_matched`), `winning_team_id`, `final_price`, `bid_history[]` (`{team_id, amount, timestamp_seq, is_rtm}`), `ai_exit_reasons[]` (`{team_id, max_valuation, reason_code, explanation_tokens}`).
- **`MatchScorecard`:** `match_id`, `seed`, `ruleset_id`, `innings[]` (`batting_entries[]`, `bowling_entries[]`, `fall_of_wickets[]`, `partnerships[]`, `extras_breakdown`, `total_runs`, `total_wickets`, `legal_balls`), `super_overs[]`, `winner_team_id`, `win_margin_key`, `player_of_match_id`, `pom_impact_score`, `is_tie`.

---

## 2. Core State Machines

### 2.1 Auction State Machine (`M5`)
```text
INIT_RETENTION  ──>  BUILD_SETS  ──>  PRESENT_LOT  <──┐
                                           │          │ (Next Lot)
                                     BID / PASS       │
                                           │          │
                                    [Timer / All Pass]│
                                      ├── No Bids ──> MARK_UNSOLD ──┐
                                      └── High Bid ─> CHECK_RTM ──> AWARD_LOT
                                                                       │
                       (End of Primary Sets) ──────────────────────────┘
                                 │
                   ACCELERATED_NOMINATE  ──>  ACCELERATED_LOTS  ──>  VALIDATE_SQUADS  ──>  COMPLETE
```
**Invariant:** On every `SUBMIT_BID`, verify:
1. `lot.status == active` and `team_id != current_high_bidder_id`
2. `bid_amount >= required_next_bid`
3. `bid_amount <= team.remaining_purse`
4. `bid_amount <= CalculateMaxSafeBid(team, ruleset)`
5. `player.is_overseas` ⇒ `team.overseas_count < ruleset.max_overseas_squad`
6. `team.squad_size < ruleset.max_squad`

### 2.2 Match & Super Over State Machine (`M4`)
```text
PRE_MATCH (Validate XIs) ─> TOSS ─> INNINGS_1 ─> INNINGS_BREAK ─> INNINGS_2
                                                                      │
                                      ┌─── Scores Unequal ────────────┴─── Scores Level ───┐
                                      v                                                    v
                                FINALIZE_RESULT  <─── Winner Decided ───  SUPER_OVER_LOOP (1 ov, 2 wkts)
```

---

## 3. Public Module Interface Contracts (Conceptual Signatures)

| Module Interface | Primary Operations (Commands) | Read Outputs / Events |
| :--- | :--- | :--- |
| **`IRulesEngine` (`M2`)** | `ValidateXI()`, `EvaluateBallLegality()`, `ResolveExtras()`, `CheckInningsEnd()`, `CheckSuperOverEligible()`, `ComputeNRR()` | Pure deterministic structs & error codes (no side effects). |
| **`IBallPhysicsKernel` (`M3`)** | `StepDeliveryFixed(deliveryInput, pitchZoneState, ballState, dt)` *(Proto 1 uses single-step geometric equivalent)* | `TrajectorySamples[]`, `ImpactTelemetry`, `WhyItHappenedRecord`. |
| **`IMatchSimEngine` (`M4`)** | `InitializeMatch(seed, ruleset, teamA, teamB)`, `StartSuperOver()`, `SubmitCaptainDecision()`, `PlayNextBall()`, `SimulateOver()`, `SimulateRemainingInnings()` | `BallOutcomeEvent`, `MatchPublicSnapshot` (read-only), `MatchScorecard`. |
| **`IAuctionEngine` (`M5`)** | `ConfigureRetentions()`, `StartAuction()`, `SubmitBid(teamId, amount)`, `PassLot(teamId)`, `ExerciseRTM(teamId, accept)`, `AdvanceToNextLot()`, `NominateUnsold(playerIds)` | `AuctionPublicSnapshot` (zero private user notes!), `BidResultCode`, `AuctionLotRecord`, `AuctionHistoryReport`. |
| **`ICareerWorld` (`M6`)** | `CreateCustomTeam()`, `UpdatePlayingXI()`, `ApplyAuctionResults()`, `RecordMatchResult()`, `ComputeValueDeliveredROI()` | `Team`, `StandingsTable`, `PlayerSeasonStats`, `ValueDeliveredReport`. |
| **`IAIDecisionCore` (`M7`)** | `DecideAuctionAction(AuctionPublicSnapshot, aiTeamId, rng)`, `ExplainExitBid()`, `ChooseBowlerAndField(MatchPublicSnapshot)`, `ChooseBattingIntent(MatchPublicSnapshot)` | `AIDecision` + `AIExitReason` (strictly read-only inputs!). |
| **`ISaveSerializer` (`M8`)** | `SaveAtomic(slotId, gameState)`, `LoadValidated(slotId)`, `ExportDiagnostics()`, `MigrateSchema(fromVer, toVer)` | `Result<GameState, SaveError>`, backup rotation status. |
| **`IReplayDiag` (`M9`)** | `BeginRecording(seed, rulesetHash)`, `AppendCommand(cmd)`, `VerifyReplayMatch(expectedHash)` | `ReplayBundle`, `DeterminismDiffReport`. |

---

## 4. Phase 0 Sample Data Assets Created

- `data/schemas/player.schema.json` — Player JSON schema (validates all Phase 1+ rosters).
- `data/schemas/team.schema.json` — Franchise JSON schema.
- `data/schemas/ruleset.schema.json` — Competition & auction rules JSON schema.
- `data/sample/fictional_teams.json` — **8 completely original fictional franchises** (distinct cities, hex colours, home pitch profiles & AI bidder personas).
- `data/sample/fictional_players_sample.json` — **24 balanced fictional sample players** across all 6 roles, domestic & overseas, men’s baseline *(100% invented names — zero real-world players)*.
- `data/sample/prototype1_ruleset.json` — Locked Prototype 1 ruleset (`quick_test_preset` + `full_mega_preset` + `super_over` settings).
- `data/localization/en_keys.json` — Initial English localization string keys (`E6`).
