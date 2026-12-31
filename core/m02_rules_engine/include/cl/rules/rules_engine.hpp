#pragma once

#include "cl/core/enums.hpp"
#include "cl/core/models.hpp"
#include "cl/core/types.hpp"

#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace cl::rules {

// Canonical rules-engine localization / diagnostic keys (kept inside m02 so m01/en_keys.json remain untouched).
namespace loc {
inline constexpr const char* kRuleWicketBlockedNoBall  = "RULE_WICKET_BLOCKED_NO_BALL";
inline constexpr const char* kRuleWicketBlockedFreeHit = "RULE_WICKET_BLOCKED_FREE_HIT";
inline constexpr const char* kRuleWicketBlockedWide    = "RULE_WICKET_BLOCKED_WIDE";
inline constexpr const char* kRuleWicketBlockedBye     = "RULE_WICKET_BLOCKED_BYE";
inline constexpr const char* kEvtWicketHitWicket       = "EVT_WICKET_HIT_WICKET";
inline constexpr const char* kRuleWinByRuns            = "MATCH_WIN_BY_RUNS";
inline constexpr const char* kRuleWinByWickets         = "MATCH_WIN_BY_WICKETS";
inline constexpr const char* kRuleMatchTie             = "MATCH_SUPER_OVER_TRIGGER";
inline constexpr const char* kRuleSuperOverRepeatTie   = "MATCH_SUPER_OVER_REPEAT_TIE";
} // namespace loc

// MCC Laws edition metadata tracked by the rules interpreter.
struct RulesMetadata {
    std::string mcc_edition = "2026";
    std::int32_t ball_size  = 1; // MCC 2026: 1 (Men), 2 (Women), 3 (Junior)
};

// Minimal immutable snapshot of innings progression required for per-ball rule decisions.
struct InningsBallState {
    std::int32_t legal_balls_in_innings = 0;
    std::int32_t total_runs             = 0;
    std::int32_t wickets_lost           = 0;
    std::int32_t over_number            = 0; // 0-indexed current over
    std::int32_t ball_in_over           = 0; // legal balls bowled in current over [0..balls_per_over-1]
    bool is_free_hit_active             = false;
    cl::core::PlayerId striker_id;
    cl::core::PlayerId non_striker_id;
    cl::core::PlayerId previous_over_bowler_id;
    std::optional<std::int32_t> target_runs; // Set in 2nd innings (1st innings total + 1)
};

// Raw candidate delivery events proposed by m03_ball_physics (or manual tests).
// RulesEngine independently validates legality ("physics proposes; rules dispose").
struct DeliveryRuleInput {
    cl::core::ExtraType extra_type       = cl::core::ExtraType::None;
    std::int32_t runs_off_bat            = 0; // Valid only for None / NoBall
    std::int32_t extra_runs              = 0; // Non-penalty running/boundary extras (Wide/NoBall/Bye/LegBye)
    std::int32_t overthrow_runs          = 0; // Tracked separately from base running/misfield (MCC 2026)
    bool is_misfield                     = false; // Separate from overthrow flag (MCC 2026)
    bool is_boundary_4                   = false;
    bool is_boundary_6                   = false;
    cl::core::DismissalType dismissal    = cl::core::DismissalType::None;
    bool batters_crossed                 = false; // Used for RunOut end placement; ignored on Caught (Law 18.11)
    bool dismissed_non_striker           = false; // True only when non-striker is RunOut
    std::int32_t wide_penalty_runs       = 1;
    std::int32_t no_ball_penalty_runs    = 1;
};

struct DeliveryRuleResolution {
    bool is_legal_delivery            = true;
    bool credits_batter_runs          = false;
    std::int32_t runs_added_to_batter = 0;
    std::int32_t runs_added_to_extras = 0;
    std::int32_t penalty_runs_added   = 0;
    std::int32_t overthrow_runs_added = 0;
    bool is_misfield_recorded         = false;
    std::int32_t total_runs_added     = 0;
    bool is_boundary_4_recorded       = false;
    bool is_boundary_6_recorded       = false;
    bool is_wicket_allowed            = false;
    cl::core::DismissalType final_dismissal = cl::core::DismissalType::None;
    bool credit_bowler_wicket         = false;
    bool next_ball_is_free_hit        = false;
    bool over_completed               = false;
    bool swap_strike_after_ball       = false; // Net end swap relative to pre-ball ends
    bool new_batter_on_strike         = false; // Meaningful when is_wicket_allowed == true
    std::string violation_reason_key;          // Populated when a proposed dismissal was suppressed by rules
};

enum class InningsEndReason : std::uint8_t {
    None,
    AllOut,
    OversComplete,
    TargetChased
};

struct InningsEndResult {
    bool ended              = false;
    InningsEndReason reason = InningsEndReason::None;
};

enum class MatchOutcomeStatus : std::uint8_t {
    InProgress,
    WinByRuns,
    WinByWickets,
    Tie
};

enum class WinningSide : std::uint8_t {
    None,
    BattingFirst,
    BattingSecond
};

struct MatchOutcomeResult {
    MatchOutcomeStatus status  = MatchOutcomeStatus::InProgress;
    WinningSide winner_side    = WinningSide::None;
    std::int32_t margin_runs   = 0;
    std::int32_t margin_wickets = 0;
    std::string localization_key;
};

struct BowlerEligibilityResult {
    bool allowed = false;
    std::string reason_key;
    std::string message;
};

struct SuperOverEligibilityResult {
    bool eligible = false;
    bool is_repeat_super_over = false;
    std::string localization_key;
};

struct SuperOverNomination {
    std::vector<cl::core::PlayerId> batter_ids; // Exactly 3 nominated batters (2 on-field + 1 reserve)
    cl::core::PlayerId bowler_id;               // Exactly 1 nominated bowler
};

struct SuperOverNominationResult {
    bool valid = false;
    bool used_repeat_fallback = false; // True only when tiny squad lacked enough unlocked replacements
    std::string reason_key;
    std::string message;
};

struct NrrTeamInput {
    std::int32_t runs_scored        = 0;
    std::int32_t legal_balls_faced  = 0;
    bool is_all_out_batting         = false;
    std::int32_t runs_conceded      = 0;
    std::int32_t legal_balls_bowled = 0;
    bool is_all_out_bowling         = false;
    std::int32_t overs_per_innings  = 20;
    std::int32_t balls_per_over     = 6;
};

// Pure, stateless, deterministic MCC 2026 in-match rules interpreter (Layer A — M2).
// Deliberately does NOT duplicate m06_career_world squad/Playing XI/substitute validation.
class RulesEngine {
public:
    static cl::core::Result<RulesMetadata> validate_metadata(const cl::core::Ruleset& ruleset);

    static cl::core::Result<DeliveryRuleResolution> evaluate_delivery(
        const InningsBallState& state,
        const DeliveryRuleInput& input,
        const cl::core::MatchPreset& preset);

    // 0-indexed over_number check against preset.powerplay_overs.
    static bool is_powerplay_over(std::int32_t over_number,
                                  const cl::core::MatchPreset& preset) noexcept;

    static bool is_over_complete(std::int32_t legal_balls_in_over,
                                 const cl::core::MatchPreset& preset) noexcept;

    static BowlerEligibilityResult can_bowler_bowl_over(
        const cl::core::PlayerId& bowler_id,
        std::int32_t overs_bowled_by_bowler,
        const cl::core::PlayerId& previous_over_bowler_id,
        const cl::core::MatchPreset& preset);

    static cl::core::Result<InningsEndResult> check_innings_end(
        const InningsBallState& state,
        const cl::core::MatchPreset& preset);

    static cl::core::Result<MatchOutcomeResult> evaluate_match_outcome(
        std::int32_t first_innings_runs,
        const InningsBallState& second_innings_state,
        const cl::core::MatchPreset& preset);

    static SuperOverEligibilityResult check_super_over_eligible(
        const MatchOutcomeResult& outcome,
        const cl::core::SuperOverRules& rules,
        std::int32_t super_overs_completed) noexcept;

    static SuperOverNominationResult validate_super_over_nomination(
        const SuperOverNomination& nomination,
        const cl::core::SuperOverRules& rules,
        const std::vector<cl::core::PlayerId>& available_squad_ids,
        const std::set<cl::core::PlayerId>& prior_bowler_ids,
        const std::set<cl::core::PlayerId>& dismissed_batter_ids);

    // Computes NRR using legal-ball fractional overs and full-overs denominator when all out.
    static cl::core::Result<double> compute_nrr(const NrrTeamInput& input);

    static std::string_view dismissal_localization_key(cl::core::DismissalType d) noexcept;
};

} // namespace cl::rules
