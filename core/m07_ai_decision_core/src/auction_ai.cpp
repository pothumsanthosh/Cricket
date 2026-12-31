#include "cl/ai/auction_ai.hpp"

#include <algorithm>
#include <cmath>
#include <set>

namespace cl::ai {

namespace {

cl::core::Credits round_to_step(double value, cl::core::Credits step) noexcept {
    if (step <= 0) step = 50000;
    const double rounded = std::floor(value / static_cast<double>(step)) * static_cast<double>(step);
    return static_cast<cl::core::Credits>(std::max(0.0, rounded));
}

cl::core::PrimaryRole find_top_missing_role(
    const cl::core::TeamAuctionState& st,
    const std::map<cl::core::PrimaryRole, std::int32_t>& targets) {
    cl::core::PrimaryRole best = cl::core::PrimaryRole::Batter;
    std::int32_t max_deficit = -1;
    for (const auto& [role, target] : targets) {
        std::int32_t have = 0;
        if (auto it = st.role_fill_counts.find(role); it != st.role_fill_counts.end()) {
            have = it->second;
        }
        const std::int32_t deficit = target - have;
        if (deficit > max_deficit) {
            max_deficit = deficit;
            best = role;
        }
    }
    return best;
}

std::int32_t count_role_have(const cl::core::TeamAuctionState& st,
                             cl::core::PrimaryRole role) noexcept {
    auto it = st.role_fill_counts.find(role);
    return (it == st.role_fill_counts.end()) ? 0 : it->second;
}

cl::core::AIExitReason make_exit(const cl::core::TeamId& team_id,
                                 cl::core::Credits max_val,
                                 cl::core::AIExitReasonCode code,
                                 const cl::core::Player& player,
                                 const BidderPersonalityProfile& profile,
                                 const std::string& needed_role = {}) {
    cl::core::AIExitReason r;
    r.team_id = team_id;
    r.max_valuation = max_val;
    r.reason_code = code;
    r.explanation_tokens.insert_or_assign("role_tag", std::string(cl::core::to_string(player.primary_role)));
    r.explanation_tokens.insert_or_assign("max_val", std::to_string(max_val));
    r.explanation_tokens.insert_or_assign("personality", std::string(to_string(profile.archetype)));
    if (!needed_role.empty()) {
        r.explanation_tokens.insert_or_assign("needed_role", needed_role);
    }
    return r;
}

const cl::core::TeamAuctionState* find_team_state(const cl::auction::AuctionPublicSnapshot& snap,
                                                  const cl::core::TeamId& team_id) noexcept {
    for (const auto& ts : snap.team_states) {
        if (ts.team_id == team_id) return &ts;
    }
    return nullptr;
}

bool has_team_passed(const cl::auction::AuctionPublicSnapshot& snap,
                     const cl::core::TeamId& team_id) noexcept {
    return std::find(snap.passed_team_ids.begin(), snap.passed_team_ids.end(), team_id) !=
           snap.passed_team_ids.end();
}

} // namespace

std::string_view to_string(BidderArchetype archetype) noexcept {
    switch (archetype) {
        case BidderArchetype::Conservative:  return "conservative";
        case BidderArchetype::Aggressive:    return "aggressive";
        case BidderArchetype::Analytical:    return "analytical";
        case BidderArchetype::Balanced:      return "balanced";
        case BidderArchetype::Opportunistic: return "opportunistic";
    }
    return "balanced";
}

BidderArchetype default_archetype_from_core(cl::core::AIPersonality p) noexcept {
    switch (p) {
        case cl::core::AIPersonality::YouthBuilder: return BidderArchetype::Conservative;
        case cl::core::AIPersonality::StarHunter:   return BidderArchetype::Aggressive;
        case cl::core::AIPersonality::ValueAnalyst: return BidderArchetype::Analytical;
        case cl::core::AIPersonality::Planner:      return BidderArchetype::Balanced;
        case cl::core::AIPersonality::Rival:        return BidderArchetype::Opportunistic;
        case cl::core::AIPersonality::None:         return BidderArchetype::Balanced;
    }
    return BidderArchetype::Balanced;
}

BidderPersonalityProfile make_personality_profile(BidderArchetype archetype) noexcept {
    BidderPersonalityProfile p;
    p.archetype = archetype;
    switch (archetype) {
        case BidderArchetype::Conservative:
            p.base_value_multiplier         = 0.80;
            p.need_urgency_weight           = 0.90;
            p.star_premium_weight           = 0.75;
            p.youth_potential_weight        = 0.55;
            p.form_weight                   = 0.40;
            p.purse_preservation_ratio      = 0.22;
            p.bargain_discount_threshold    = 0.80;
            p.max_single_player_purse_share = 0.20;
            p.noise_fraction                = 0.02;
            break;
        case BidderArchetype::Aggressive:
            p.base_value_multiplier         = 1.24;
            p.need_urgency_weight           = 1.15;
            p.star_premium_weight           = 1.40;
            p.youth_potential_weight        = 0.45;
            p.form_weight                   = 0.70;
            p.purse_preservation_ratio      = 0.05;
            p.bargain_discount_threshold    = 0.95;
            p.max_single_player_purse_share = 0.42;
            p.noise_fraction                = 0.04;
            break;
        case BidderArchetype::Analytical:
            p.base_value_multiplier         = 1.00;
            p.need_urgency_weight           = 1.05;
            p.star_premium_weight           = 0.95;
            p.youth_potential_weight        = 0.70;
            p.form_weight                   = 0.65;
            p.purse_preservation_ratio      = 0.14;
            p.bargain_discount_threshold    = 0.92;
            p.max_single_player_purse_share = 0.28;
            p.noise_fraction                = 0.01;
            break;
        case BidderArchetype::Balanced:
            p.base_value_multiplier         = 1.00;
            p.need_urgency_weight           = 1.00;
            p.star_premium_weight           = 1.00;
            p.youth_potential_weight        = 0.50;
            p.form_weight                   = 0.50;
            p.purse_preservation_ratio      = 0.12;
            p.bargain_discount_threshold    = 0.86;
            p.max_single_player_purse_share = 0.30;
            p.noise_fraction                = 0.03;
            break;
        case BidderArchetype::Opportunistic:
            p.base_value_multiplier         = 0.90;
            p.need_urgency_weight           = 0.85;
            p.star_premium_weight           = 0.90;
            p.youth_potential_weight        = 0.80;
            p.form_weight                   = 0.85;
            p.purse_preservation_ratio      = 0.15;
            p.bargain_discount_threshold    = 0.82;
            p.max_single_player_purse_share = 0.26;
            p.noise_fraction                = 0.03;
            break;
    }
    return p;
}

std::map<cl::core::PrimaryRole, std::int32_t> AuctionAIDecisionCore::effective_role_targets(
    const AuctionAIContext& ctx) const {
    if (!ctx.target_role_counts.empty()) {
        return ctx.target_role_counts;
    }
    const std::int32_t min_sq = (ctx.config) ? ctx.config->preset.min_squad : 12;
    const double scale = std::max(0.5, static_cast<double>(min_sq) / 12.0);
    return {
        {cl::core::PrimaryRole::Batter,            std::max(2, static_cast<std::int32_t>(std::lround(3 * scale)))},
        {cl::core::PrimaryRole::Wicketkeeper,      std::max(1, static_cast<std::int32_t>(std::lround(2 * scale)))},
        {cl::core::PrimaryRole::PaceBowler,        std::max(2, static_cast<std::int32_t>(std::lround(2 * scale)))},
        {cl::core::PrimaryRole::SpinBowler,        std::max(1, static_cast<std::int32_t>(std::lround(2 * scale)))},
        {cl::core::PrimaryRole::BattingAllRounder, std::max(1, static_cast<std::int32_t>(std::lround(2 * scale)))},
        {cl::core::PrimaryRole::BowlingAllRounder, std::max(1, static_cast<std::int32_t>(std::lround(1 * scale)))}
    };
}

double AuctionAIDecisionCore::compute_skill_score(const cl::core::Player& p) const noexcept {
    const auto& r = p.ratings;
    const double bat = 0.24 * r.bat_pace + 0.20 * r.bat_spin + 0.20 * r.bat_power +
                       0.20 * r.bat_timing + 0.10 * r.bat_rotation + 0.06 * r.bat_temperament;
    const double pace_bowl = 0.35 * r.bowl_accuracy + 0.25 * r.bowl_death +
                             0.20 * r.bowl_swing + 0.20 * r.bowl_seam;
    const double spin_bowl = 0.40 * r.bowl_accuracy + 0.35 * r.bowl_spin_turn + 0.25 * r.bowl_death;
    const bool is_spin = (p.bowling_style == cl::core::BowlingStyle::OffSpin ||
                          p.bowling_style == cl::core::BowlingStyle::LeftArmOrth ||
                          p.bowling_style == cl::core::BowlingStyle::WristSpin ||
                          p.bowling_style == cl::core::BowlingStyle::LeftArmWrist);
    const double bowl = is_spin ? spin_bowl : pace_bowl;
    const double field = 0.5 * r.field_reflex + 0.5 * r.field_throw;

    double core = bat;
    switch (p.primary_role) {
        case cl::core::PrimaryRole::Batter:
            core = 0.85 * bat + 0.10 * field + 0.05 * p.clutch_rating;
            break;
        case cl::core::PrimaryRole::Wicketkeeper:
            core = 0.55 * bat + 0.35 * r.keeping + 0.05 * field + 0.05 * p.clutch_rating;
            break;
        case cl::core::PrimaryRole::PaceBowler:
        case cl::core::PrimaryRole::SpinBowler:
            core = 0.80 * bowl + 0.08 * bat + 0.07 * field + 0.05 * p.clutch_rating;
            break;
        case cl::core::PrimaryRole::BattingAllRounder:
            core = 0.55 * bat + 0.32 * bowl + 0.08 * field + 0.05 * p.clutch_rating;
            break;
        case cl::core::PrimaryRole::BowlingAllRounder:
            core = 0.32 * bat + 0.55 * bowl + 0.08 * field + 0.05 * p.clutch_rating;
            break;
    }
    return std::clamp(core, 0.0, 100.0);
}

double AuctionAIDecisionCore::compute_stats_factor(const cl::core::Player& player,
                                                   const PlayerPerformanceStats* st) const noexcept {
    if (!st || st->matches_played < 3) return 1.0;
    double adj = 0.0;
    const bool is_batter_focus = (player.primary_role == cl::core::PrimaryRole::Batter ||
                                  player.primary_role == cl::core::PrimaryRole::Wicketkeeper ||
                                  player.primary_role == cl::core::PrimaryRole::BattingAllRounder);
    if (is_batter_focus) {
        if (st->strike_rate > 140.0) adj += 0.06;
        else if (st->strike_rate > 0.0 && st->strike_rate < 115.0) adj -= 0.06;
        if (st->batting_average > 35.0) adj += 0.05;
        else if (st->batting_average > 0.0 && st->batting_average < 18.0) adj -= 0.05;
    } else {
        if (st->bowling_economy > 0.0 && st->bowling_economy < 7.2) adj += 0.07;
        else if (st->bowling_economy > 9.5) adj -= 0.06;
        const double wpm = static_cast<double>(st->wickets) / static_cast<double>(st->matches_played);
        if (wpm >= 1.4) adj += 0.05;
    }
    return std::clamp(1.0 + adj, 0.85, 1.18);
}

double AuctionAIDecisionCore::compute_role_need_multiplier(
    const cl::core::TeamAuctionState& team_state,
    const cl::core::Player& player,
    const std::map<cl::core::PrimaryRole, std::int32_t>& targets,
    const BidderPersonalityProfile& profile) const noexcept {
    std::int32_t target = 2;
    if (auto it = targets.find(player.primary_role); it != targets.end()) {
        target = it->second;
    }
    const std::int32_t have = count_role_have(team_state, player.primary_role);
    const std::int32_t deficit = target - have;

    double raw = 1.0;
    if (deficit >= 2) {
        raw = 1.24;
    } else if (deficit == 1) {
        raw = 1.12;
    } else if (deficit == 0) {
        raw = 0.86;
    } else {
        raw = 0.68; // already surplus at this role
    }
    // Scale urgency deviation around 1.0 by personality weight
    return std::clamp(1.0 + (raw - 1.0) * profile.need_urgency_weight, 0.55, 1.45);
}

double AuctionAIDecisionCore::compute_scarcity_multiplier(
    const AuctionAIContext& ctx,
    const cl::core::Player& player) const noexcept {
    if (!ctx.snapshot || !ctx.public_players) return 1.0;
    std::int32_t similar_left = 0;
    for (const auto& pid : ctx.snapshot->remaining_pool_ids) {
        if (auto it = ctx.public_players->find(pid); it != ctx.public_players->end()) {
            if (it->second.primary_role == player.primary_role) {
                ++similar_left;
            }
        }
    }
    if (similar_left == 0) return 1.18;
    if (similar_left <= 1) return 1.10;
    if (similar_left <= 2) return 1.04;
    return 0.96;
}

ValuationBreakdown AuctionAIDecisionCore::evaluate_player(
    const AuctionAIContext& ctx,
    const cl::core::TeamAuctionState& team_state,
    const cl::core::Player& player,
    const BidderPersonalityProfile& profile,
    cl::core::SeededRng* rng) const {
    ValuationBreakdown out;
    out.skill_score = compute_skill_score(player);

    // Anchor intrinsic scale directly to team starting purse & min_squad so valuations scale cleanly
    // across ANY ruleset (e.g., 15M WPL-style, 50M quick-test, or 100M mega auction).
    const double start_purse = static_cast<double>(std::max<cl::core::Credits>(1, team_state.starting_purse));
    const double min_sq = (ctx.config) ? static_cast<double>(std::max(1, ctx.config->preset.min_squad)) : 12.0;
    const double avg_slot_budget = start_purse / min_sq;

    // Normalized quadratic curve rewards elite difference-makers realistically
    const double norm = std::clamp((out.skill_score - 55.0) / 38.0, 0.0, 1.15);
    const double curve = 0.25 + 1.55 * norm * norm;
    double intrinsic = std::max(static_cast<double>(player.base_price), avg_slot_budget * curve);

    // Marquee / star multiplier
    if (player.cap_status == cl::core::CapStatus::Marquee) {
        intrinsic *= 1.0 + 0.16 * profile.star_premium_weight;
    } else if (player.cap_status == cl::core::CapStatus::Capped) {
        intrinsic *= 1.0 + 0.04 * profile.star_premium_weight;
    }

    // Age & potential ceiling
    const double upside = std::max(0.0, static_cast<double>(player.potential_ceiling) - out.skill_score);
    const double age_bonus = (player.age <= 24) ? (0.08 + 0.008 * upside)
                                                : ((player.age >= 32) ? -0.10 : 0.0);
    out.age_potential_factor = std::clamp(1.0 + age_bonus * profile.youth_potential_weight, 0.80, 1.30);

    // Optional dynamic form
    out.form_factor = 1.0;
    if (ctx.dynamic_states) {
        if (auto it = ctx.dynamic_states->find(player.id); it != ctx.dynamic_states->end()) {
            const double form_norm = std::clamp(static_cast<double>(it->second.current_form) / 15.0, -1.0, 1.0);
            out.form_factor = std::clamp(1.0 + form_norm * 0.12 * profile.form_weight, 0.82, 1.22);
        }
    }

    // Optional historical performance stats
    const PlayerPerformanceStats* st_ptr = nullptr;
    if (ctx.stats) {
        if (auto it = ctx.stats->find(player.id); it != ctx.stats->end()) {
            st_ptr = &it->second;
        }
    }
    out.stats_factor = compute_stats_factor(player, st_ptr);

    const auto targets = effective_role_targets(ctx);
    out.role_need_multiplier = compute_role_need_multiplier(team_state, player, targets, profile);
    out.scarcity_multiplier = compute_scarcity_multiplier(ctx, player);

    const double base_val = intrinsic * out.age_potential_factor * out.form_factor * out.stats_factor;
    out.intrinsic_value = static_cast<cl::core::Credits>(
        std::max(static_cast<double>(player.base_price), base_val));

    // Apply explicit personality willingness + bounded deterministic variance
    double noise = 1.0;
    if (rng && profile.noise_fraction > 0.0) {
        const double u = rng->next_double() * 2.0 - 1.0; // [-1, +1)
        noise = 1.0 + u * profile.noise_fraction;
    }
    const double raw_ceiling = base_val * out.role_need_multiplier * out.scarcity_multiplier *
                               profile.base_value_multiplier * noise;
    out.personality_ceiling = static_cast<cl::core::Credits>(std::max(0.0, raw_ceiling));

    // Hard affordability, reserve & anti-irrationality caps
    cl::core::Credits max_safe = team_state.remaining_purse;
    if (ctx.snapshot) {
        if (auto it = ctx.snapshot->team_max_safe_bids.find(team_state.team_id);
            it != ctx.snapshot->team_max_safe_bids.end()) {
            max_safe = it->second;
        }
    }

    const auto per_player_cap = static_cast<cl::core::Credits>(
        start_purse * std::clamp(profile.max_single_player_purse_share, 0.05, 1.0));

    // Strategic purse preservation when multiple critical role gaps remain
    const std::int32_t squad_sz = static_cast<std::int32_t>(team_state.squad_player_ids.size());
    const std::int32_t min_squad = (ctx.config) ? ctx.config->preset.min_squad : 12;
    const std::int32_t slots_remaining = std::max(0, min_squad - squad_sz - 1);
    cl::core::Credits strategic_limit = max_safe;
    if (slots_remaining >= 2 && profile.purse_preservation_ratio > 0.0) {
        const auto strategic_cushion = static_cast<cl::core::Credits>(
            static_cast<double>(team_state.remaining_purse) * profile.purse_preservation_ratio);
        strategic_limit = std::max<cl::core::Credits>(0, team_state.remaining_purse - strategic_cushion);
    }

    const cl::core::Credits step =
        (ctx.config && !ctx.config->increment_tiers.empty()) ? ctx.config->increment_tiers.front().step : 50000;
    const cl::core::Credits hard_cap = std::min({out.personality_ceiling, max_safe, per_player_cap, strategic_limit});
    out.budget_capped_ceiling = round_to_step(static_cast<double>(hard_cap), step);
    return out;
}

AuctionAIDecision AuctionAIDecisionCore::decide_action(
    const AuctionAIContext& ctx,
    const cl::core::TeamId& ai_team_id,
    const BidderPersonalityProfile& profile,
    cl::core::SeededRng& rng) const {
    AuctionAIDecision d;
    d.team_id = ai_team_id;

    // Validate snapshot & inputs strictly (never crash or fabricate bids on bad snapshots)
    if (!ctx.snapshot || !ctx.config || !ctx.public_players || !ctx.snapshot->current_lot.has_value()) {
        d.is_valid_context = false;
        d.action = AuctionAIActionType::Pass;
        d.exit_reason.team_id = ai_team_id;
        d.exit_reason.reason_code = cl::core::AIExitReasonCode::None;
        return d;
    }

    const auto& snap = *ctx.snapshot;
    const auto* st = find_team_state(snap, ai_team_id);
    if (!st) {
        d.is_valid_context = false;
        d.action = AuctionAIActionType::Pass;
        return d;
    }

    const auto& lot = *snap.current_lot;
    auto pit = ctx.public_players->find(lot.player_id);
    if (pit == ctx.public_players->end()) {
        d.is_valid_context = false;
        d.action = AuctionAIActionType::Pass;
        return d;
    }
    const auto& player = pit->second;
    d.is_valid_context = true;

    // --- RTM decision path ---
    if (snap.phase == cl::auction::AuctionPhase::AwaitingRtm) {
        d.valuation = evaluate_player(ctx, *st, player, profile, &rng);
        const bool eligible = snap.rtm_eligible_team_id.has_value() &&
                              *snap.rtm_eligible_team_id == ai_team_id &&
                              st->rtm_cards_remaining > 0;
        const bool legal_fit =
            static_cast<std::int32_t>(st->squad_player_ids.size()) < ctx.config->preset.max_squad &&
            (!player.is_overseas_in_default_league ||
             st->overseas_count < ctx.config->preset.max_overseas_squad);
        if (eligible && legal_fit && snap.current_high_bid <= d.valuation.budget_capped_ceiling) {
            d.action = AuctionAIActionType::RtmAccept;
            d.bid_amount = snap.current_high_bid;
        } else {
            d.action = AuctionAIActionType::RtmDecline;
            d.exit_reason = make_exit(ai_team_id, d.valuation.budget_capped_ceiling,
                                      legal_fit ? cl::core::AIExitReasonCode::ValuationExceeded
                                                : cl::core::AIExitReasonCode::SquadFull,
                                      player, profile);
        }
        return d;
    }

    // --- Live lot bidding path ---
    if (snap.phase != cl::auction::AuctionPhase::LiveLot) {
        d.action = AuctionAIActionType::Pass;
        d.exit_reason = make_exit(ai_team_id, 0, cl::core::AIExitReasonCode::None, player, profile);
        return d;
    }
    if (snap.current_high_bidder_id == ai_team_id || has_team_passed(snap, ai_team_id)) {
        d.action = AuctionAIActionType::Pass;
        d.exit_reason = make_exit(ai_team_id, 0, cl::core::AIExitReasonCode::None, player, profile);
        return d;
    }

    // Hard roster eligibility checks before valuation
    if (static_cast<std::int32_t>(st->squad_player_ids.size()) >= ctx.config->preset.max_squad) {
        d.action = AuctionAIActionType::Pass;
        d.exit_reason = make_exit(ai_team_id, 0, cl::core::AIExitReasonCode::SquadFull, player, profile);
        return d;
    }
    if (player.is_overseas_in_default_league &&
        st->overseas_count >= ctx.config->preset.max_overseas_squad) {
        d.action = AuctionAIActionType::Pass;
        d.exit_reason = make_exit(ai_team_id, 0, cl::core::AIExitReasonCode::OverseasLimit, player, profile);
        return d;
    }

    const cl::core::Credits req = snap.required_next_bid;
    cl::core::Credits max_safe = st->remaining_purse;
    if (auto it = snap.team_max_safe_bids.find(ai_team_id); it != snap.team_max_safe_bids.end()) {
        max_safe = it->second;
    }

    d.valuation = evaluate_player(ctx, *st, player, profile, &rng);
    const auto targets = effective_role_targets(ctx);
    const auto top_needed = find_top_missing_role(*st, targets);
    const std::string needed_str(cl::core::to_string(top_needed));

    if (req <= 0 || req > st->remaining_purse || req > max_safe) {
        d.action = AuctionAIActionType::Pass;
        d.exit_reason = make_exit(ai_team_id, max_safe,
                                  cl::core::AIExitReasonCode::InsufficientReserve,
                                  player, profile, needed_str);
        return d;
    }

    // Opportunistic bargain jump-in check (only if still below budget & squad-safe caps!)
    const double bargain_ratio = static_cast<double>(req) /
                                 static_cast<double>(std::max<cl::core::Credits>(1, d.valuation.intrinsic_value));
    const bool is_bargain = (bargain_ratio <= profile.bargain_discount_threshold) &&
                            (req <= d.valuation.budget_capped_ceiling ||
                             (profile.archetype == BidderArchetype::Opportunistic && req <= max_safe &&
                              req <= static_cast<cl::core::Credits>(
                                         static_cast<double>(st->starting_purse) *
                                         profile.max_single_player_purse_share)));

    if (req <= d.valuation.budget_capped_ceiling || is_bargain) {
        d.action = AuctionAIActionType::Bid;
        d.bid_amount = req;
        return d;
    }

    // Explainable withdrawal / pass reason (CL-09)
    const std::int32_t have_role = count_role_have(*st, player.primary_role);
    const std::int32_t target_role = targets.count(player.primary_role) ? targets.at(player.primary_role) : 2;
    cl::core::AIExitReasonCode code = cl::core::AIExitReasonCode::ValuationExceeded;
    if (have_role >= target_role) {
        code = cl::core::AIExitReasonCode::RoleFilled;
    } else if (d.valuation.personality_ceiling >= req && d.valuation.budget_capped_ceiling < req) {
        code = cl::core::AIExitReasonCode::SavingPurse;
    } else if (d.valuation.scarcity_multiplier < 1.0) {
        code = cl::core::AIExitReasonCode::BackupAvailable;
    }

    d.action = AuctionAIActionType::Pass;
    d.exit_reason = make_exit(ai_team_id, d.valuation.budget_capped_ceiling, code,
                              player, profile, needed_str);
    return d;
}

cl::core::Result<std::int32_t> run_ai_controlled_lot(
    cl::auction::AuctionEngine& engine,
    const AuctionAIDecisionCore& ai_core,
    const std::map<cl::core::TeamId, BidderPersonalityProfile>& profiles,
    const std::map<cl::core::PlayerId, cl::core::Player>& public_players,
    cl::core::SeededRng& rng,
    const std::set<cl::core::TeamId>& human_team_ids,
    const std::map<cl::core::PlayerId, cl::core::PlayerDynamicState>* dynamic_states,
    const std::map<cl::core::PlayerId, PlayerPerformanceStats>* stats,
    std::int32_t max_bidding_rounds) {
    if (engine.phase() != cl::auction::AuctionPhase::LiveLot) {
        return cl::core::Result<std::int32_t>::fail(
            cl::core::ErrorCode::InvalidValue,
            "Engine is not in LiveLot phase",
            "AUCTION_WRONG_PHASE"
        );
    }

    std::int32_t bids_placed = 0;
    for (std::int32_t round = 0; round < max_bidding_rounds; ++round) {
        const auto snap = engine.get_public_snapshot();
        if (snap.phase != cl::auction::AuctionPhase::LiveLot) break;

        AuctionAIContext ctx;
        ctx.snapshot = &snap;
        ctx.config = &engine.config();
        ctx.public_players = &public_players;
        ctx.dynamic_states = dynamic_states;
        ctx.stats = stats;

        bool any_bid_this_round = false;
        for (const auto& ts : snap.team_states) {
            if (human_team_ids.contains(ts.team_id)) continue;
            const auto latest_snap = engine.get_public_snapshot();
            if (latest_snap.current_high_bidder_id == ts.team_id) continue;
            if (has_team_passed(latest_snap, ts.team_id)) continue;

            ctx.snapshot = &latest_snap;
            auto pit = profiles.find(ts.team_id);
            const BidderPersonalityProfile profile = (pit != profiles.end())
                                                         ? pit->second
                                                         : make_personality_profile(BidderArchetype::Balanced);
            const auto decision = ai_core.decide_action(ctx, ts.team_id, profile, rng);
            if (decision.action == AuctionAIActionType::Bid) {
                const auto tx = engine.submit_bid(ts.team_id, decision.bid_amount);
                if (tx.accepted()) {
                    ++bids_placed;
                    any_bid_this_round = true;
                } else {
                    engine.pass_lot(ts.team_id);
                    cl::core::AIExitReason er = decision.exit_reason;
                    er.team_id = ts.team_id;
                    if (er.reason_code == cl::core::AIExitReasonCode::None) {
                        er.reason_code = cl::core::AIExitReasonCode::InsufficientReserve;
                    }
                    engine.record_ai_exit_reason(er);
                }
            } else {
                engine.pass_lot(ts.team_id);
                if (decision.exit_reason.reason_code != cl::core::AIExitReasonCode::None) {
                    engine.record_ai_exit_reason(decision.exit_reason);
                }
            }
        }
        if (!any_bid_this_round) break;
    }

    auto close_res = engine.close_current_lot();
    if (!close_res) {
        return cl::core::Result<std::int32_t>::fail(
            close_res.error().code, close_res.error().message, close_res.error().key);
    }

    if (engine.phase() == cl::auction::AuctionPhase::AwaitingRtm) {
        const auto rtm_snap = engine.get_public_snapshot();
        if (rtm_snap.rtm_eligible_team_id.has_value() &&
            !human_team_ids.contains(*rtm_snap.rtm_eligible_team_id)) {
            const auto& rtm_team = *rtm_snap.rtm_eligible_team_id;
            AuctionAIContext ctx;
            ctx.snapshot = &rtm_snap;
            ctx.config = &engine.config();
            ctx.public_players = &public_players;
            ctx.dynamic_states = dynamic_states;
            ctx.stats = stats;
            auto pit = profiles.find(rtm_team);
            const BidderPersonalityProfile profile = (pit != profiles.end())
                                                         ? pit->second
                                                         : make_personality_profile(BidderArchetype::Balanced);
            const auto dec = ai_core.decide_action(ctx, rtm_team, profile, rng);
            const bool accept = (dec.action == AuctionAIActionType::RtmAccept);
            if (!accept && dec.exit_reason.reason_code != cl::core::AIExitReasonCode::None) {
                engine.record_ai_exit_reason(dec.exit_reason);
            }
            engine.exercise_rtm(rtm_team, accept);
        }
    }

    return cl::core::Result<std::int32_t>::ok(bids_placed);
}

} // namespace cl::ai
