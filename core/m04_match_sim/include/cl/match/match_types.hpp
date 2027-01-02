#pragma once

#include "cl/career/team_manager.hpp"
#include "cl/core/enums.hpp"
#include "cl/core/models.hpp"
#include "cl/core/types.hpp"
#include "cl/physics/ball_physics.hpp"
#include "cl/rules/rules_engine.hpp"

#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace cl::match {

// Canonical localization keys emitted by m04_match_sim (kept inside m04; synced to en_keys.json in S1.8).
namespace loc {
inline constexpr const char* kTacDefendCollapse  = "AI_TAC_DEFEND_COLLAPSE";
inline constexpr const char* kTacNewBatterSettle = "AI_TAC_NEW_BATTER_SETTLE";
inline constexpr const char* kTacRotateMiddle    = "AI_TAC_ROTATE_MIDDLE";
inline constexpr const char* kTacPowerplayPush   = "AI_TAC_POWERPLAY_PUSH";
inline constexpr const char* kTacDeathSurge      = "AI_TAC_DEATH_SURGE";
inline constexpr const char* kTacChasePressure   = "AI_TAC_CHASE_PRESSURE";
inline constexpr const char* kTacFreeHitAttack   = "AI_TAC_FREE_HIT_ATTACK";
inline constexpr const char* kTacTailProtect     = "AI_TAC_TAIL_PROTECT";
inline constexpr const char* kTacBowlDeathYorker = "AI_TAC_BOWL_DEATH_YORKER";
inline constexpr const char* kTacBowlDeathCutter = "AI_TAC_BOWL_DEATH_CUTTER";
inline constexpr const char* kTacBowlSwingNew    = "AI_TAC_BOWL_SWING_NEW";
inline constexpr const char* kTacBowlSpinWear    = "AI_TAC_BOWL_SPIN_WEAR";
inline constexpr const char* kTacBowlStockPlan   = "AI_TAC_BOWL_STOCK_PLAN";
inline constexpr const char* kTossBat            = "TOSS_ELECT_BAT";
inline constexpr const char* kTossBowl           = "TOSS_ELECT_BOWL";
} // namespace loc

enum class MatchPhase : std::uint8_t {
    Uninitialized,
    PreMatch,
    TossComplete,
    Innings1,
    InningsBreak,
    Innings2,
    SuperOverSetup,
    SuperOverInnings1,
    SuperOverInnings2,
    Completed
};

enum class TossDecision : std::uint8_t {
    Bat,
    Bowl
};

struct TossResult {
    cl::core::TeamId caller_team_id;
    cl::core::TeamId winner_team_id;
    TossDecision decision = TossDecision::Bat;
    std::string decision_key;
};

struct MatchConfig {
    cl::core::MatchId match_id = "MT_0001";
    cl::core::RulesetId ruleset_id = "CL_PROTO1_DEFAULT";
    cl::core::MatchPreset preset{20, 6, 6, 4, 10};
    cl::core::SuperOverRules super_over_rules{1, 6, 2, true, true, true};
    cl::core::XIRestrictions xi_rules{11, 4, 1, 5};
    cl::career::MatchdaySelectionLimits selection_limits{};
    cl::career::SquadRulesPolicy squad_policy{};
    std::int32_t ball_size = 1; // MCC 2026: 1 (Men), 2 (Women), 3 (Junior)
    cl::core::PitchProfile pitch_profile = cl::core::PitchProfile::Balanced;
    cl::core::BoundaryDimensions boundary_m{72, 66};
    double physics_dt_sec = cl::physics::BallPhysicsKernel::kDefaultFixedDtSec;
    std::int32_t max_super_overs = 5;
    bool record_ball_events = true;
    bool record_trajectory_samples = true;
};

// Explicit delivery command provided by ITacticalController (or human override).
struct CaptainDeliveryCommand {
    cl::core::BatIntent bat_intent = cl::core::BatIntent::Rotate;
    double preferred_shot_angle_deg = -1.0;
    cl::core::PitchZone target_pitch_zone = cl::core::PitchZone::GoodLength;
    cl::core::LineZone target_line_zone = cl::core::LineZone::OffStump;
    cl::physics::DeliveryVariation variation = cl::physics::DeliveryVariation::Stock;
    double bowler_effort_level = 0.85;
    std::string batting_reason_key;
    std::string bowling_reason_key;
};

// Public read-only view of one available bowler inside MatchPublicSnapshot.
struct BowlerSnapshotOption {
    cl::core::PlayerId player_id;
    cl::core::BowlingStyle bowling_style = cl::core::BowlingStyle::None;
    std::int32_t legal_balls_bowled = 0;
    std::int32_t overs_completed = 0;
    float fatigue = 0.0f;
    std::int32_t bowl_accuracy = 0;
    std::int32_t bowl_swing = 0;
    std::int32_t bowl_seam = 0;
    std::int32_t bowl_spin_turn = 0;
    std::int32_t bowl_death = 0;
    bool eligible_this_over = false;
};

// Strictly public, read-only match state snapshot exposed to UI and ITacticalController.
// Contains ZERO private human plans or hidden upcoming RNG values.
struct MatchPublicSnapshot {
    cl::core::MatchId match_id;
    MatchPhase phase = MatchPhase::Uninitialized;
    bool is_super_over = false;
    std::int32_t super_over_number = 0;
    std::int32_t innings_index = 0; // 0 = 1st, 1 = 2nd (or SO1/SO2)
    cl::core::TeamId batting_team_id;
    cl::core::TeamId bowling_team_id;
    cl::core::PitchProfile pitch_profile = cl::core::PitchProfile::Balanced;
    std::int32_t ball_size = 1;
    std::int32_t ball_age_balls = 0;
    float good_length_wear_01 = 0.0f;
    std::int32_t total_runs = 0;
    std::int32_t total_wickets = 0;
    std::int32_t legal_balls = 0;
    std::int32_t max_legal_balls = 120;
    std::int32_t max_wickets = 10;
    std::int32_t over_number = 0;
    std::int32_t ball_in_over = 0;
    bool is_powerplay = false;
    bool is_free_hit_active = false;
    std::optional<std::int32_t> target_runs;
    double current_run_rate = 0.0;
    double required_run_rate = 0.0;
    cl::core::PlayerId striker_id;
    cl::core::PlayerRatings striker_ratings{};
    std::int32_t striker_balls_faced = 0;
    float striker_comfort_pace = 50.0f;
    float striker_comfort_spin = 50.0f;
    cl::core::PlayerId non_striker_id;
    cl::core::PlayerId current_bowler_id;
    cl::core::BowlingStyle current_bowler_style = cl::core::BowlingStyle::None;
    float current_bowler_fatigue = 0.0f;
    cl::core::PlayerId previous_over_bowler_id;
    std::vector<BowlerSnapshotOption> bowling_options;
};

struct BatterScorecardEntry {
    cl::core::PlayerId player_id;
    std::int32_t batting_position = 0; // 1..11
    bool did_bat = false;
    bool is_out = false;
    std::int32_t runs = 0;
    std::int32_t balls_faced = 0; // Excludes wides; includes no-balls & legal deliveries faced
    std::int32_t fours = 0;
    std::int32_t sixes = 0;
    double strike_rate = 0.0;
    cl::core::DismissalType dismissal_type = cl::core::DismissalType::None;
    cl::core::PlayerId dismissal_bowler_id; // Empty for RunOut
    cl::core::PlayerId dismissal_fielder_id;
    std::string dismissal_key;
};

struct BowlingScorecardEntry {
    cl::core::PlayerId player_id;
    std::int32_t legal_balls_bowled = 0;
    std::int32_t maidens = 0;       // Completed over with 0 runs charged to bowler
    std::int32_t runs_conceded = 0; // Excludes byes/leg-byes & bye-overthrows
    std::int32_t wickets = 0;       // Excludes RunOut
    double economy = 0.0;
    std::int32_t wides = 0;         // Count of wide deliveries bowled
    std::int32_t no_balls = 0;      // Count of no-ball deliveries bowled
    std::int32_t dot_balls = 0;     // Legal deliveries with 0 total runs added
};

struct ExtrasBreakdown {
    std::int32_t wides = 0;
    std::int32_t no_balls = 0;
    std::int32_t byes = 0;
    std::int32_t leg_byes = 0;
    std::int32_t penalties = 0;  // Audit subset of wide/no-ball penalty runs
    std::int32_t overthrows = 0; // Audit subset of overthrow runs (bat + extra)
    std::int32_t total_extras = 0; // Exact sum of rr.runs_added_to_extras (== wides+no_balls+byes+leg_byes)
};

struct FallOfWicket {
    std::int32_t wicket_number = 0;
    std::int32_t runs_at_fall = 0;
    std::int32_t legal_balls_at_fall = 0;
    cl::core::PlayerId batter_out_id;
    cl::core::DismissalType dismissal_type = cl::core::DismissalType::None;
    cl::core::PlayerId bowler_id;
};

struct PartnershipEntry {
    std::int32_t wicket_index = 0; // 0 = opening stand
    cl::core::PlayerId batter_a_id;
    cl::core::PlayerId batter_b_id;
    std::int32_t runs = 0;
    std::int32_t legal_balls = 0;
    bool is_unbroken = false;
};

struct InningsScorecard {
    cl::core::TeamId batting_team_id;
    cl::core::TeamId bowling_team_id;
    bool is_super_over = false;
    std::int32_t super_over_number = 0;
    std::int32_t innings_index = 0;
    std::int32_t total_runs = 0;
    std::int32_t total_wickets = 0;
    std::int32_t legal_balls = 0;
    std::int32_t balls_per_over = 6;
    std::string overs_display = "0.0";
    bool is_all_out = false;
    std::optional<std::int32_t> target_runs;
    double current_run_rate = 0.0;
    double required_run_rate = 0.0;
    ExtrasBreakdown extras{};
    std::vector<BatterScorecardEntry> batting_card;
    std::vector<BowlingScorecardEntry> bowling_card;
    std::vector<FallOfWicket> fall_of_wickets;
    std::vector<PartnershipEntry> partnerships;
};

struct SuperOverSummary {
    std::int32_t super_over_number = 0;
    InningsScorecard innings_1{};
    InningsScorecard innings_2{};
    cl::rules::MatchOutcomeResult outcome{};
};

struct MatchScorecard {
    cl::core::MatchId match_id;
    cl::core::Seed seed = 0;
    cl::core::RulesetId ruleset_id;
    cl::core::TeamId team_a_id;
    cl::core::TeamId team_b_id;
    TossResult toss{};
    InningsScorecard innings_1{};
    InningsScorecard innings_2{};
    std::vector<SuperOverSummary> super_overs;
    cl::core::TeamId winner_team_id;
    cl::rules::MatchOutcomeStatus outcome_status = cl::rules::MatchOutcomeStatus::InProgress;
    std::int32_t margin_runs = 0;
    std::int32_t margin_wickets = 0;
    std::string win_margin_key;
    bool is_tie = false;
    bool is_standalone_super_over = false;
    std::uint64_t event_digest_hash = 0;
};

// Presentation-ready per-delivery event log record (reconstructable into MatchScorecard).
struct MatchEventRecord {
    std::uint32_t sequence_index = 0;
    bool is_super_over = false;
    std::int32_t super_over_number = 0;
    cl::core::BallOutcomeEvent ball{};
    bool is_powerplay = false;
    bool is_free_hit = false;
    bool next_ball_is_free_hit = false;
    bool over_completed = false;
    bool credit_bowler_wicket = false;
    bool dismissed_non_striker = false;
    cl::core::PlayerId batter_out_id;
    std::int32_t runs_added_to_batter = 0;
    std::int32_t runs_added_to_extras = 0;
    std::int32_t penalty_runs_added = 0;
    std::int32_t overthrow_runs_added = 0;
    std::int32_t bowler_runs_charged = 0;
    std::int32_t total_runs_added = 0;
    bool is_misfield = false;
    std::int32_t post_total_runs = 0;
    std::int32_t post_total_wickets = 0;
    std::int32_t post_legal_balls = 0;
    std::string batting_reason_key;
    std::string bowling_reason_key;
    std::string rule_violation_key;
    std::vector<cl::physics::TrajectorySample> trajectory_samples;
};

// Helper: formats legal balls as "O.B" (e.g., 117 balls @ 6/over -> "19.3").
std::string format_overs_display(std::int32_t legal_balls, std::int32_t balls_per_over);

} // namespace cl::match
