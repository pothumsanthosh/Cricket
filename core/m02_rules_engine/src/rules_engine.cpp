#include "cl/rules/rules_engine.hpp"

#include <algorithm>
#include <set>

namespace cl::rules {

namespace {

bool is_valid_preset(const cl::core::MatchPreset& p) noexcept {
    return p.overs_per_innings > 0 &&
           p.balls_per_over > 0 &&
           p.powerplay_overs >= 0 &&
           p.powerplay_overs <= p.overs_per_innings &&
           p.max_overs_per_bowler > 0 &&
           p.max_wickets > 0;
}

bool contains_id(const std::vector<cl::core::PlayerId>& vec, const cl::core::PlayerId& id) {
    return std::find(vec.begin(), vec.end(), id) != vec.end();
}

} // namespace

cl::core::Result<RulesMetadata> RulesEngine::validate_metadata(const cl::core::Ruleset& ruleset) {
    if (ruleset.mcc_edition.empty()) {
        return cl::core::Result<RulesMetadata>::fail(
            cl::core::ErrorCode::InvalidValue,
            "mcc_edition must be non-empty",
            "RULE_INVALID_MCC_EDITION");
    }
    if (ruleset.ball_size < 1 || ruleset.ball_size > 3) {
        return cl::core::Result<RulesMetadata>::fail(
            cl::core::ErrorCode::OutOfRange,
            "MCC 2026 ball_size must be 1, 2, or 3",
            "RULE_INVALID_BALL_SIZE");
    }
    return cl::core::Result<RulesMetadata>::ok(RulesMetadata{ruleset.mcc_edition, ruleset.ball_size});
}

cl::core::Result<DeliveryRuleResolution> RulesEngine::evaluate_delivery(
    const InningsBallState& state,
    const DeliveryRuleInput& input,
    const cl::core::MatchPreset& preset) {
    if (!is_valid_preset(preset)) {
        return cl::core::Result<DeliveryRuleResolution>::fail(
            cl::core::ErrorCode::InvalidValue,
            "MatchPreset contains invalid dimensions",
            "RULE_INVALID_PRESET");
    }
    if (state.legal_balls_in_innings < 0 || state.total_runs < 0 || state.wickets_lost < 0 ||
        state.over_number < 0 || state.ball_in_over < 0 || state.ball_in_over >= preset.balls_per_over) {
        return cl::core::Result<DeliveryRuleResolution>::fail(
            cl::core::ErrorCode::OutOfRange,
            "InningsBallState contains negative or out-of-range counters",
            "RULE_INVALID_STATE");
    }
    if (input.runs_off_bat < 0 || input.extra_runs < 0 || input.overthrow_runs < 0 ||
        input.wide_penalty_runs < 0 || input.no_ball_penalty_runs < 0) {
        return cl::core::Result<DeliveryRuleResolution>::fail(
            cl::core::ErrorCode::OutOfRange,
            "Delivery runs and penalty values must be non-negative",
            "RULE_NEGATIVE_RUNS");
    }

    const bool bat_allowed = (input.extra_type == cl::core::ExtraType::None ||
                              input.extra_type == cl::core::ExtraType::NoBall);
    if (!bat_allowed && input.runs_off_bat > 0) {
        return cl::core::Result<DeliveryRuleResolution>::fail(
            cl::core::ErrorCode::InvalidValue,
            "runs_off_bat must be 0 on Wide, Bye, or LegBye deliveries",
            "RULE_BAT_RUNS_ON_EXTRA");
    }
    if (input.extra_type == cl::core::ExtraType::None && input.extra_runs > 0) {
        return cl::core::Result<DeliveryRuleResolution>::fail(
            cl::core::ErrorCode::InvalidValue,
            "extra_runs must be 0 when extra_type is None",
            "RULE_EXTRA_RUNS_ON_NORMAL");
    }
    if (input.is_boundary_6 && (!bat_allowed || input.runs_off_bat < 6)) {
        return cl::core::Result<DeliveryRuleResolution>::fail(
            cl::core::ErrorCode::InvalidValue,
            "Boundary 6 requires bat runs >= 6 on a normal or no-ball delivery",
            "RULE_INVALID_SIX");
    }
    if (input.is_boundary_4 && input.is_boundary_6) {
        return cl::core::Result<DeliveryRuleResolution>::fail(
            cl::core::ErrorCode::InvalidValue,
            "Delivery cannot simultaneously be a boundary 4 and a boundary 6",
            "RULE_CONFLICTING_BOUNDARY");
    }
    if (input.dismissed_non_striker && input.dismissal != cl::core::DismissalType::RunOut) {
        return cl::core::Result<DeliveryRuleResolution>::fail(
            cl::core::ErrorCode::InvalidValue,
            "Non-striker can only be dismissed via RunOut",
            "RULE_INVALID_NON_STRIKER_DISMISSAL");
    }

    DeliveryRuleResolution out;
    const bool is_wide    = (input.extra_type == cl::core::ExtraType::Wide);
    const bool is_no_ball = (input.extra_type == cl::core::ExtraType::NoBall);
    const bool is_bye     = (input.extra_type == cl::core::ExtraType::Bye);
    const bool is_leg_bye = (input.extra_type == cl::core::ExtraType::LegBye);

    // Legality & free-hit carryover chain.
    out.is_legal_delivery = !(is_wide || is_no_ball);
    if (is_no_ball) {
        out.next_ball_is_free_hit = true;
    } else if (is_wide) {
        // Wide during an active free hit carries the free hit forward to the next legal ball.
        out.next_ball_is_free_hit = state.is_free_hit_active;
    } else {
        out.next_ball_is_free_hit = false;
    }

    // Runs accounting (overthrow tracked separately from base running/penalty; zero double-counting).
    out.overthrow_runs_added = input.overthrow_runs;
    out.is_misfield_recorded = input.is_misfield;
    out.is_boundary_4_recorded = input.is_boundary_4;
    out.is_boundary_6_recorded = input.is_boundary_6;

    if (is_wide) {
        out.penalty_runs_added   = input.wide_penalty_runs;
        out.credits_batter_runs  = false;
        out.runs_added_to_batter = 0;
        out.runs_added_to_extras = out.penalty_runs_added + input.extra_runs + input.overthrow_runs;
    } else if (is_no_ball) {
        out.penalty_runs_added   = input.no_ball_penalty_runs;
        const bool off_bat       = (input.runs_off_bat > 0);
        out.credits_batter_runs  = off_bat;
        if (off_bat) {
            out.runs_added_to_batter = input.runs_off_bat + input.overthrow_runs;
            out.runs_added_to_extras = out.penalty_runs_added + input.extra_runs;
        } else {
            out.runs_added_to_batter = 0;
            out.runs_added_to_extras = out.penalty_runs_added + input.extra_runs + input.overthrow_runs;
        }
    } else if (is_bye || is_leg_bye) {
        out.penalty_runs_added   = 0;
        out.credits_batter_runs  = false;
        out.runs_added_to_batter = 0;
        out.runs_added_to_extras = input.extra_runs + input.overthrow_runs;
    } else {
        out.penalty_runs_added   = 0;
        out.credits_batter_runs  = (input.runs_off_bat > 0 || input.overthrow_runs > 0);
        out.runs_added_to_batter = input.runs_off_bat + input.overthrow_runs;
        out.runs_added_to_extras = 0;
    }
    out.total_runs_added = out.runs_added_to_batter + out.runs_added_to_extras;

    // Dismissal validation under MCC Laws 2026.
    if (input.dismissal != cl::core::DismissalType::None) {
        const bool is_run_out = (input.dismissal == cl::core::DismissalType::RunOut);
        const bool is_stumped_or_hit_wicket =
            (input.dismissal == cl::core::DismissalType::Stumped ||
             input.dismissal == cl::core::DismissalType::HitWicket);

        if (is_run_out) {
            out.is_wicket_allowed    = true;
            out.final_dismissal      = cl::core::DismissalType::RunOut;
            out.credit_bowler_wicket = false;
        } else if (is_no_ball) {
            out.is_wicket_allowed    = false;
            out.final_dismissal      = cl::core::DismissalType::None;
            out.credit_bowler_wicket = false;
            out.violation_reason_key = loc::kRuleWicketBlockedNoBall;
        } else if (state.is_free_hit_active) {
            out.is_wicket_allowed    = false;
            out.final_dismissal      = cl::core::DismissalType::None;
            out.credit_bowler_wicket = false;
            out.violation_reason_key = loc::kRuleWicketBlockedFreeHit;
        } else if (is_wide) {
            if (is_stumped_or_hit_wicket) {
                out.is_wicket_allowed    = true;
                out.final_dismissal      = input.dismissal;
                out.credit_bowler_wicket = true;
            } else {
                out.is_wicket_allowed    = false;
                out.final_dismissal      = cl::core::DismissalType::None;
                out.credit_bowler_wicket = false;
                out.violation_reason_key = loc::kRuleWicketBlockedWide;
            }
        } else if (is_bye || is_leg_bye) {
            if (is_stumped_or_hit_wicket) {
                out.is_wicket_allowed    = true;
                out.final_dismissal      = input.dismissal;
                out.credit_bowler_wicket = true;
            } else {
                out.is_wicket_allowed    = false;
                out.final_dismissal      = cl::core::DismissalType::None;
                out.credit_bowler_wicket = false;
                out.violation_reason_key = loc::kRuleWicketBlockedBye;
            }
        } else {
            out.is_wicket_allowed    = true;
            out.final_dismissal      = input.dismissal;
            out.credit_bowler_wicket = true;
        }
    }

    // Over completion check.
    if (out.is_legal_delivery) {
        out.over_completed = ((state.ball_in_over + 1) >= preset.balls_per_over);
    } else {
        out.over_completed = false;
    }

    // Strike rotation (excludes penalty 1-run for Wide/NoBall; honours Law 18.11 on Caught).
    const std::int32_t completed_runs = input.runs_off_bat + input.extra_runs + input.overthrow_runs;
    const bool odd_completed_runs = (completed_runs % 2) != 0;

    if (!out.is_wicket_allowed) {
        out.swap_strike_after_ball = (odd_completed_runs != out.over_completed);
        out.new_batter_on_strike   = false;
    } else if (out.final_dismissal == cl::core::DismissalType::Caught) {
        // MCC 2022/2026 Law 18.11: new batter always takes strike regardless of crossing,
        // except when over ends (ends then swap so surviving non-striker faces next over).
        out.new_batter_on_strike   = !out.over_completed;
        out.swap_strike_after_ball = out.over_completed;
    } else if (out.final_dismissal == cl::core::DismissalType::RunOut) {
        bool new_at_striker_end = true;
        bool surviving_swapped  = false;
        if (!input.dismissed_non_striker) {
            // Striker dismissed.
            new_at_striker_end = !input.batters_crossed;
            surviving_swapped  = input.batters_crossed;
        } else {
            // Non-striker dismissed.
            new_at_striker_end = input.batters_crossed;
            surviving_swapped  = input.batters_crossed;
        }
        out.new_batter_on_strike   = (new_at_striker_end != out.over_completed);
        out.swap_strike_after_ball = (surviving_swapped != out.over_completed);
    } else {
        // Bowled / LBW / Stumped / HitWicket: striker dismissed at striker's end.
        out.new_batter_on_strike   = !out.over_completed;
        out.swap_strike_after_ball = out.over_completed;
    }

    return cl::core::Result<DeliveryRuleResolution>::ok(out);
}

bool RulesEngine::is_powerplay_over(std::int32_t over_number,
                                    const cl::core::MatchPreset& preset) noexcept {
    if (over_number < 0 || preset.powerplay_overs <= 0) return false;
    return over_number < preset.powerplay_overs;
}

bool RulesEngine::is_over_complete(std::int32_t legal_balls_in_over,
                                   const cl::core::MatchPreset& preset) noexcept {
    if (preset.balls_per_over <= 0) return false;
    return legal_balls_in_over >= preset.balls_per_over;
}

BowlerEligibilityResult RulesEngine::can_bowler_bowl_over(
    const cl::core::PlayerId& bowler_id,
    std::int32_t overs_bowled_by_bowler,
    const cl::core::PlayerId& previous_over_bowler_id,
    const cl::core::MatchPreset& preset) {
    if (!is_valid_preset(preset)) {
        return {false, "RULE_INVALID_PRESET", "MatchPreset contains invalid values"};
    }
    if (bowler_id.empty()) {
        return {false, "RULE_EMPTY_BOWLER_ID", "Bowler ID must not be empty"};
    }
    if (overs_bowled_by_bowler < 0) {
        return {false, "RULE_NEGATIVE_OVERS", "overs_bowled_by_bowler cannot be negative"};
    }
    if (overs_bowled_by_bowler >= preset.max_overs_per_bowler) {
        return {false, "RULE_BOWLER_MAX_OVERS", "Bowler has reached maximum overs allocation"};
    }
    if (!previous_over_bowler_id.empty() && bowler_id == previous_over_bowler_id) {
        return {false, "RULE_BOWLER_CONSECUTIVE_OVER", "Same bowler cannot bowl consecutive overs"};
    }
    return {true, {}, {}};
}

cl::core::Result<InningsEndResult> RulesEngine::check_innings_end(
    const InningsBallState& state,
    const cl::core::MatchPreset& preset) {
    if (!is_valid_preset(preset)) {
        return cl::core::Result<InningsEndResult>::fail(
            cl::core::ErrorCode::InvalidValue,
            "MatchPreset contains invalid dimensions",
            "RULE_INVALID_PRESET");
    }
    if (state.legal_balls_in_innings < 0 || state.total_runs < 0 || state.wickets_lost < 0) {
        return cl::core::Result<InningsEndResult>::fail(
            cl::core::ErrorCode::OutOfRange,
            "InningsBallState counters must be non-negative",
            "RULE_INVALID_STATE");
    }

    if (state.target_runs.has_value() && state.total_runs >= *state.target_runs) {
        return cl::core::Result<InningsEndResult>::ok({true, InningsEndReason::TargetChased});
    }
    if (state.wickets_lost >= preset.max_wickets) {
        return cl::core::Result<InningsEndResult>::ok({true, InningsEndReason::AllOut});
    }
    const std::int32_t max_legal_balls = preset.overs_per_innings * preset.balls_per_over;
    if (state.legal_balls_in_innings >= max_legal_balls) {
        return cl::core::Result<InningsEndResult>::ok({true, InningsEndReason::OversComplete});
    }
    return cl::core::Result<InningsEndResult>::ok({false, InningsEndReason::None});
}

cl::core::Result<MatchOutcomeResult> RulesEngine::evaluate_match_outcome(
    std::int32_t first_innings_runs,
    const InningsBallState& second_innings_state,
    const cl::core::MatchPreset& preset) {
    if (first_innings_runs < 0) {
        return cl::core::Result<MatchOutcomeResult>::fail(
            cl::core::ErrorCode::OutOfRange,
            "first_innings_runs must be non-negative",
            "RULE_NEGATIVE_RUNS");
    }
    InningsBallState eval_state = second_innings_state;
    eval_state.target_runs = first_innings_runs + 1;

    auto end_res = check_innings_end(eval_state, preset);
    if (!end_res) {
        return cl::core::Result<MatchOutcomeResult>::fail(
            end_res.error().code, end_res.error().message, end_res.error().key);
    }

    MatchOutcomeResult out;
    if (eval_state.total_runs > first_innings_runs) {
        out.status           = MatchOutcomeStatus::WinByWickets;
        out.winner_side      = WinningSide::BattingSecond;
        out.margin_wickets   = std::max(0, preset.max_wickets - eval_state.wickets_lost);
        out.localization_key = loc::kRuleWinByWickets;
        return cl::core::Result<MatchOutcomeResult>::ok(out);
    }
    if (!end_res.value().ended) {
        out.status      = MatchOutcomeStatus::InProgress;
        out.winner_side = WinningSide::None;
        return cl::core::Result<MatchOutcomeResult>::ok(out);
    }
    if (eval_state.total_runs == first_innings_runs) {
        out.status           = MatchOutcomeStatus::Tie;
        out.winner_side      = WinningSide::None;
        out.localization_key = loc::kRuleMatchTie;
        return cl::core::Result<MatchOutcomeResult>::ok(out);
    }

    out.status           = MatchOutcomeStatus::WinByRuns;
    out.winner_side      = WinningSide::BattingFirst;
    out.margin_runs      = first_innings_runs - eval_state.total_runs;
    out.localization_key = loc::kRuleWinByRuns;
    return cl::core::Result<MatchOutcomeResult>::ok(out);
}

SuperOverEligibilityResult RulesEngine::check_super_over_eligible(
    const MatchOutcomeResult& outcome,
    const cl::core::SuperOverRules& rules,
    std::int32_t super_overs_completed) noexcept {
    if (outcome.status != MatchOutcomeStatus::Tie) {
        return {false, false, {}};
    }
    if (super_overs_completed <= 0) {
        return {true, false, loc::kRuleMatchTie};
    }
    if (rules.repeat_on_tie) {
        return {true, true, loc::kRuleSuperOverRepeatTie};
    }
    return {false, false, {}};
}

SuperOverNominationResult RulesEngine::validate_super_over_nomination(
    const SuperOverNomination& nomination,
    const cl::core::SuperOverRules& rules,
    const std::vector<cl::core::PlayerId>& available_squad_ids,
    const std::set<cl::core::PlayerId>& prior_bowler_ids,
    const std::set<cl::core::PlayerId>& dismissed_batter_ids) {
    if (available_squad_ids.size() < 3) {
        return {false, false, "RULE_SO_SQUAD_TOO_SMALL", "Squad must contain at least 3 players for a Super Over"};
    }
    if (nomination.batter_ids.size() != 3) {
        return {false, false, "RULE_SO_BATTER_COUNT", "Super Over requires exactly 3 nominated batters"};
    }
    if (nomination.bowler_id.empty()) {
        return {false, false, "RULE_SO_EMPTY_BOWLER", "Super Over requires a nominated bowler"};
    }

    std::set<cl::core::PlayerId> unique_batters;
    for (const auto& pid : nomination.batter_ids) {
        if (pid.empty() || !contains_id(available_squad_ids, pid)) {
            return {false, false, "RULE_SO_BATTER_NOT_IN_SQUAD", "Nominated batter is not in the eligible squad"};
        }
        if (!unique_batters.insert(pid).second) {
            return {false, false, "RULE_SO_DUPLICATE_BATTER", "Duplicate batter in Super Over nomination"};
        }
    }
    if (!contains_id(available_squad_ids, nomination.bowler_id)) {
        return {false, false, "RULE_SO_BOWLER_NOT_IN_SQUAD", "Nominated bowler is not in the eligible squad"};
    }

    bool used_fallback = false;

    // Check prior-bowler lockout with safe fallback for tiny squads.
    if (rules.lock_previous_bowler_on_repeat && prior_bowler_ids.contains(nomination.bowler_id)) {
        bool unlocked_bowler_exists = false;
        for (const auto& pid : available_squad_ids) {
            if (!prior_bowler_ids.contains(pid)) {
                unlocked_bowler_exists = true;
                break;
            }
        }
        if (unlocked_bowler_exists) {
            return {false, false, "RULE_SO_BOWLER_LOCKED",
                    "Previous Super Over bowler cannot repeat when unlocked squad bowlers exist"};
        }
        used_fallback = true;
    }

    // Check dismissed-batter lockout with safe fallback when fewer than 3 unlocked batters exist.
    if (rules.lock_dismissed_batters_on_repeat) {
        std::int32_t unlocked_available = 0;
        for (const auto& pid : available_squad_ids) {
            if (!dismissed_batter_ids.contains(pid)) ++unlocked_available;
        }
        std::int32_t locked_nominated = 0;
        for (const auto& pid : nomination.batter_ids) {
            if (dismissed_batter_ids.contains(pid)) ++locked_nominated;
        }
        if (locked_nominated > 0) {
            const std::int32_t max_allowed_locked = std::max(0, 3 - unlocked_available);
            if (locked_nominated > max_allowed_locked) {
                return {false, false, "RULE_SO_BATTER_LOCKED",
                        "Dismissed Super Over batters cannot re-bat when unlocked batters are available"};
            }
            used_fallback = true;
        }
    }

    return {true, used_fallback, {}, {}};
}

cl::core::Result<double> RulesEngine::compute_nrr(const NrrTeamInput& input) {
    if (input.overs_per_innings <= 0 || input.balls_per_over <= 0) {
        return cl::core::Result<double>::fail(
            cl::core::ErrorCode::InvalidValue,
            "overs_per_innings and balls_per_over must be positive",
            "RULE_INVALID_NRR_FORMAT");
    }
    if (input.runs_scored < 0 || input.runs_conceded < 0 ||
        input.legal_balls_faced < 0 || input.legal_balls_bowled < 0) {
        return cl::core::Result<double>::fail(
            cl::core::ErrorCode::OutOfRange,
            "NRR runs and legal balls must be non-negative",
            "RULE_NEGATIVE_NRR_INPUT");
    }
    if (!input.is_all_out_batting && input.legal_balls_faced == 0) {
        return cl::core::Result<double>::fail(
            cl::core::ErrorCode::InvalidValue,
            "Cannot compute NRR with 0 balls faced when batting team is not all out",
            "RULE_NRR_DIV_ZERO_BAT");
    }
    if (!input.is_all_out_bowling && input.legal_balls_bowled == 0) {
        return cl::core::Result<double>::fail(
            cl::core::ErrorCode::InvalidValue,
            "Cannot compute NRR with 0 balls bowled when bowling team is not all out",
            "RULE_NRR_DIV_ZERO_BOWL");
    }

    const double full_overs = static_cast<double>(input.overs_per_innings);
    const double overs_faced = input.is_all_out_batting
                                   ? full_overs
                                   : static_cast<double>(input.legal_balls_faced) /
                                         static_cast<double>(input.balls_per_over);
    const double overs_bowled = input.is_all_out_bowling
                                    ? full_overs
                                    : static_cast<double>(input.legal_balls_bowled) /
                                          static_cast<double>(input.balls_per_over);

    const double for_rate     = static_cast<double>(input.runs_scored) / overs_faced;
    const double against_rate = static_cast<double>(input.runs_conceded) / overs_bowled;
    return cl::core::Result<double>::ok(for_rate - against_rate);
}

std::string_view RulesEngine::dismissal_localization_key(cl::core::DismissalType d) noexcept {
    switch (d) {
        case cl::core::DismissalType::None:      return "";
        case cl::core::DismissalType::Bowled:    return cl::core::loc::kEvtWicketBowled;
        case cl::core::DismissalType::Caught:    return cl::core::loc::kEvtWicketCaught;
        case cl::core::DismissalType::Lbw:       return cl::core::loc::kEvtWicketLbw;
        case cl::core::DismissalType::RunOut:    return cl::core::loc::kEvtWicketRunOut;
        case cl::core::DismissalType::Stumped:   return cl::core::loc::kEvtWicketStumped;
        case cl::core::DismissalType::HitWicket: return loc::kEvtWicketHitWicket;
    }
    return "";
}

} // namespace cl::rules
