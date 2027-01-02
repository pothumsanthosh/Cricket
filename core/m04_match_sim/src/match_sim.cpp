#include "cl/match/match_sim.hpp"

#include <algorithm>
#include <cmath>
#include <map>

namespace cl::match {

namespace {

bool is_spin_style(cl::core::BowlingStyle s) noexcept {
    return s == cl::core::BowlingStyle::OffSpin ||
           s == cl::core::BowlingStyle::LeftArmOrth ||
           s == cl::core::BowlingStyle::WristSpin ||
           s == cl::core::BowlingStyle::LeftArmWrist;
}

double safe_rate(std::int32_t runs, std::int32_t balls, std::int32_t bpo) noexcept {
    if (balls <= 0 || bpo <= 0) return 0.0;
    return static_cast<double>(runs) / (static_cast<double>(balls) / static_cast<double>(bpo));
}

double safe_sr(std::int32_t runs, std::int32_t balls) noexcept {
    if (balls <= 0) return 0.0;
    return (static_cast<double>(runs) * 100.0) / static_cast<double>(balls);
}

std::int32_t compute_bowler_runs_charged(const cl::core::ExtraType extra_type,
                                         std::int32_t runs_off_bat,
                                         const cl::rules::DeliveryRuleResolution& rr,
                                         std::int32_t extra_runs,
                                         std::int32_t overthrow_runs) noexcept {
    if (extra_type == cl::core::ExtraType::Wide) {
        return rr.penalty_runs_added + extra_runs + overthrow_runs;
    }
    if (extra_type == cl::core::ExtraType::NoBall) {
        // When runs_off_bat > 0, rr.runs_added_to_batter already includes overthrow_runs.
        return rr.runs_added_to_batter + rr.penalty_runs_added + extra_runs +
               ((runs_off_bat == 0) ? overthrow_runs : 0);
    }
    // Normal ball: bat runs + overthrows credited to batter. Bye/LegBye: 0 charged to bowler!
    return rr.runs_added_to_batter;
}

} // namespace

std::string format_overs_display(std::int32_t legal_balls, std::int32_t balls_per_over) {
    if (balls_per_over <= 0 || legal_balls <= 0) return "0.0";
    return std::to_string(legal_balls / balls_per_over) + "." +
           std::to_string(legal_balls % balls_per_over);
}

std::int32_t MatchSimEngine::TeamRuntime::find_xi_index(const cl::core::PlayerId& id) const noexcept {
    for (std::size_t i = 0; i < xi_players.size(); ++i) {
        if (xi_players[i].id == id) return static_cast<std::int32_t>(i);
    }
    return -1;
}

MatchSimEngine::MatchSimEngine(const ITacticalController* external_controller) noexcept
    : external_controller_(external_controller) {}

const ITacticalController& MatchSimEngine::controller() const noexcept {
    return external_controller_ ? *external_controller_ : default_controller_;
}

std::uint64_t MatchSimEngine::fnv1a_mix(std::uint64_t h, std::uint64_t v) noexcept {
    for (int i = 0; i < 8; ++i) {
        h ^= (v & 0xFFULL);
        h *= 1099511628211ULL;
        v >>= 8;
    }
    return h;
}

std::uint64_t MatchSimEngine::fnv1a_str(std::uint64_t h, const std::string& s) noexcept {
    for (unsigned char c : s) {
        h ^= static_cast<std::uint64_t>(c);
        h *= 1099511628211ULL;
    }
    return h;
}

cl::core::Result<bool> MatchSimEngine::setup_teams_internal(
    const MatchConfig& config,
    const cl::career::TeamManager& team_mgr,
    const cl::core::TeamId& team_a_id,
    const cl::core::TeamId& team_b_id,
    cl::core::Seed seed) {
    if (team_a_id.empty() || team_b_id.empty() || team_a_id == team_b_id) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::InvalidValue,
            "Teams must be non-empty and distinct",
            "MATCH_INVALID_TEAMS");
    }
    if (config.preset.overs_per_innings <= 0 || config.preset.balls_per_over <= 0 ||
        config.preset.powerplay_overs < 0 || config.preset.powerplay_overs > config.preset.overs_per_innings ||
        config.preset.max_overs_per_bowler <= 0 || config.preset.max_wickets <= 0) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::InvalidValue,
            "MatchPreset contains invalid dimensions",
            "MATCH_INVALID_PRESET");
    }
    if (config.ball_size < 1 || config.ball_size > 3 ||
        config.boundary_m.straight_m <= 0 || config.boundary_m.square_m <= 0) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::OutOfRange,
            "Invalid ball_size or boundary dimensions",
            "MATCH_INVALID_ENV");
    }
    if (!std::isfinite(config.physics_dt_sec) || config.physics_dt_sec <= 0.0 ||
        config.physics_dt_sec > 0.1) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::OutOfRange,
            "Invalid physics_dt_sec",
            "MATCH_INVALID_DT");
    }

    auto load_one = [&](const cl::core::TeamId& tid, TeamRuntime& dst) -> cl::core::Result<bool> {
        const auto* team = team_mgr.find_team(tid);
        if (!team) {
            return cl::core::Result<bool>::fail(
                cl::core::ErrorCode::InvalidReference,
                "Team not found: " + tid,
                "MATCH_TEAM_NOT_FOUND");
        }
        const auto* sel = team_mgr.get_matchday_selection(tid);
        if (!sel) {
            return cl::core::Result<bool>::fail(
                cl::core::ErrorCode::InvalidReference,
                "Team has no stored MatchdaySelection: " + tid,
                "MATCH_XI_MISSING");
        }
        const auto report = team_mgr.validate_matchday_selection(
            tid, *sel, config.xi_rules, config.selection_limits, config.squad_policy);
        if (!report.valid()) {
            return cl::core::Result<bool>::fail(
                cl::core::ErrorCode::SchemaValidationError,
                "Invalid Playing XI for " + tid + ": " + report.issues.front().message,
                "MATCH_XI_INVALID");
        }

        dst = TeamRuntime{};
        dst.team = *team;
        dst.selection = *sel;
        // Order XI players in declared batting order.
        const auto& order = sel->xi.batting_order_ids.empty()
                                ? sel->xi.playing_xi_ids
                                : sel->xi.batting_order_ids;
        dst.xi_players.reserve(order.size());
        dst.dyn_states.reserve(order.size());
        for (const auto& pid : order) {
            const auto* p = team_mgr.find_player(pid);
            if (!p) {
                return cl::core::Result<bool>::fail(
                    cl::core::ErrorCode::InvalidReference,
                    "Player not found: " + pid,
                    "MATCH_PLAYER_NOT_FOUND");
            }
            dst.xi_players.push_back(*p);
            cl::core::PlayerDynamicState ds;
            ds.player_id = p->id;
            ds.current_form = 0.0f;
            ds.fatigue = 0.0f;
            ds.comfort_vs_pace = static_cast<float>(std::clamp(p->ratings.bat_pace * 0.65, 25.0, 80.0));
            ds.comfort_vs_spin = static_cast<float>(std::clamp(p->ratings.bat_spin * 0.65, 25.0, 80.0));
            dst.dyn_states.push_back(ds);
            if (p->id == sel->xi.wicketkeeper_id) {
                dst.keeper_idx = static_cast<std::int32_t>(dst.xi_players.size() - 1);
            }
        }
        dst.legal_balls_bowled.assign(dst.xi_players.size(), 0);
        dst.overs_completed.assign(dst.xi_players.size(), 0);
        return cl::core::Result<bool>::ok(true);
    };

    TeamRuntime tmp_a, tmp_b;
    auto ra = load_one(team_a_id, tmp_a);
    if (!ra) return ra;
    auto rb = load_one(team_b_id, tmp_b);
    if (!rb) return rb;

    config_ = config;
    team_a_ = std::move(tmp_a);
    team_b_ = std::move(tmp_b);
    rng_.reseed(seed);
    pitch_state_ = cl::physics::BallPhysicsKernel::make_initial_pitch_state(
        config_.pitch_profile, config_.boundary_m, config_.ball_size);
    event_log_.clear();
    next_event_seq_ = 0;
    super_overs_completed_ = 0;
    main_innings_2_batted_a_ = false;
    pending_so_second_nom_.reset();
    digest_hash_ = fnv1a_mix(14695981039346656037ULL, seed);

    scorecard_ = MatchScorecard{};
    scorecard_.match_id = config_.match_id;
    scorecard_.seed = seed;
    scorecard_.ruleset_id = config_.ruleset_id;
    scorecard_.team_a_id = team_a_id;
    scorecard_.team_b_id = team_b_id;
    return cl::core::Result<bool>::ok(true);
}

cl::core::Result<bool> MatchSimEngine::initialize_match(
    const MatchConfig& config,
    const cl::career::TeamManager& team_mgr,
    const cl::core::TeamId& team_a_id,
    const cl::core::TeamId& team_b_id,
    cl::core::Seed seed) {
    auto res = setup_teams_internal(config, team_mgr, team_a_id, team_b_id, seed);
    if (!res) return res;
    phase_ = MatchPhase::PreMatch;
    return cl::core::Result<bool>::ok(true);
}

cl::core::Result<bool> MatchSimEngine::initialize_standalone_super_over(
    const MatchConfig& config,
    const cl::career::TeamManager& team_mgr,
    const cl::core::TeamId& team_a_id,
    const cl::core::TeamId& team_b_id,
    cl::core::Seed seed) {
    auto res = setup_teams_internal(config, team_mgr, team_a_id, team_b_id, seed);
    if (!res) return res;
    scorecard_.is_standalone_super_over = true;
    main_innings_2_batted_a_ = true; // Team A bats first in standalone SO
    phase_ = MatchPhase::SuperOverSetup;
    return cl::core::Result<bool>::ok(true);
}

void MatchSimEngine::begin_innings(bool batting_is_a,
                                   bool is_super_over,
                                   std::int32_t super_over_number,
                                   std::int32_t innings_index,
                                   const cl::core::MatchPreset& preset,
                                   std::optional<std::int32_t> target_runs,
                                   const std::vector<std::int32_t>& order_xi_indices,
                                   std::int32_t so_bowler_xi_idx) {
    // New ball at start of every innings; progressive pitch wear persists across innings!
    pitch_state_.ball_age_balls = 0;

    TeamRuntime& bat_team = batting_is_a ? team_a_ : team_b_;
    TeamRuntime& bowl_team = batting_is_a ? team_b_ : team_a_;

    active_ = ActiveInnings{};
    active_.is_super_over = is_super_over;
    active_.super_over_number = super_over_number;
    active_.innings_index = innings_index;
    active_.batting_is_a = batting_is_a;
    active_.preset = preset;
    active_.so_max_wickets = preset.max_wickets;
    active_.rules_state.target_runs = target_runs;
    active_.batter_order_indices = order_xi_indices;
    active_.bat_card_slot.assign(bat_team.xi_players.size(), -1);
    active_.bowl_card_slot.assign(bowl_team.xi_players.size(), -1);
    active_.balls_faced_this_innings.assign(bat_team.xi_players.size(), 0);
    active_.innings_overs_bowled_by_xi.assign(bowl_team.xi_players.size(), 0);

    active_.card = InningsScorecard{};
    active_.card.batting_team_id = bat_team.team.id;
    active_.card.bowling_team_id = bowl_team.team.id;
    active_.card.is_super_over = is_super_over;
    active_.card.super_over_number = super_over_number;
    active_.card.innings_index = innings_index;
    active_.card.balls_per_over = preset.balls_per_over;
    active_.card.target_runs = target_runs;

    active_.card.batting_card.reserve(order_xi_indices.size());
    for (std::size_t pos = 0; pos < order_xi_indices.size(); ++pos) {
        const auto xi_i = order_xi_indices[pos];
        BatterScorecardEntry be;
        be.player_id = bat_team.xi_players[static_cast<std::size_t>(xi_i)].id;
        be.batting_position = static_cast<std::int32_t>(pos + 1);
        if (pos < 2) be.did_bat = true;
        active_.bat_card_slot[static_cast<std::size_t>(xi_i)] =
            static_cast<std::int32_t>(active_.card.batting_card.size());
        active_.card.batting_card.push_back(std::move(be));
    }

    active_.striker_order_pos = 0;
    active_.non_striker_order_pos = 1;
    active_.next_batter_order_pos = 2;
    active_.rules_state.striker_id = bat_team.xi_players[static_cast<std::size_t>(order_xi_indices[0])].id;
    active_.rules_state.non_striker_id = bat_team.xi_players[static_cast<std::size_t>(order_xi_indices[1])].id;

    active_.active_partnership = PartnershipEntry{
        0, active_.rules_state.striker_id, active_.rules_state.non_striker_id, 0, 0, true
    };

    if (is_super_over && so_bowler_xi_idx >= 0) {
        active_.so_allowed_bowler_xi = {so_bowler_xi_idx};
        active_.current_bowler_xi_idx = so_bowler_xi_idx;
        active_.need_new_bowler = false;
        BowlingScorecardEntry bwe;
        bwe.player_id = bowl_team.xi_players[static_cast<std::size_t>(so_bowler_xi_idx)].id;
        active_.bowl_card_slot[static_cast<std::size_t>(so_bowler_xi_idx)] = 0;
        active_.card.bowling_card.push_back(std::move(bwe));
    } else {
        active_.need_new_bowler = true;
    }
}

cl::core::Result<TossResult> MatchSimEngine::perform_toss(
    std::optional<TossDecision> caller_decision_override) {
    if (phase_ != MatchPhase::PreMatch) {
        return cl::core::Result<TossResult>::fail(
            cl::core::ErrorCode::InvalidValue,
            "perform_toss requires PreMatch phase",
            "MATCH_WRONG_PHASE");
    }

    const bool a_wins = rng_.chance(0.5);
    TossResult tr;
    tr.caller_team_id = team_a_.team.id;
    tr.winner_team_id = a_wins ? team_a_.team.id : team_b_.team.id;

    MatchPublicSnapshot toss_snap;
    toss_snap.match_id = config_.match_id;
    toss_snap.phase = MatchPhase::PreMatch;
    toss_snap.pitch_profile = config_.pitch_profile;
    toss_snap.ball_size = config_.ball_size;
    tr.decision = caller_decision_override.has_value()
                      ? *caller_decision_override
                      : controller().choose_toss_decision(toss_snap, rng_);
    tr.decision_key = (tr.decision == TossDecision::Bat) ? loc::kTossBat : loc::kTossBowl;
    scorecard_.toss = tr;

    const bool bat_first_a = (a_wins && tr.decision == TossDecision::Bat) ||
                             (!a_wins && tr.decision == TossDecision::Bowl);
    std::vector<std::int32_t> order;
    const auto& bat_team = bat_first_a ? team_a_ : team_b_;
    order.reserve(bat_team.xi_players.size());
    for (std::size_t i = 0; i < bat_team.xi_players.size(); ++i) {
        order.push_back(static_cast<std::int32_t>(i));
    }

    begin_innings(bat_first_a, false, 0, 0, config_.preset, std::nullopt, order, -1);
    phase_ = MatchPhase::Innings1;
    digest_hash_ = fnv1a_str(digest_hash_, tr.winner_team_id);
    digest_hash_ = fnv1a_mix(digest_hash_, static_cast<std::uint64_t>(tr.decision));
    return cl::core::Result<TossResult>::ok(tr);
}

cl::core::Result<bool> MatchSimEngine::start_super_over(
    std::optional<cl::rules::SuperOverNomination> team_bat_first_nom,
    std::optional<cl::rules::SuperOverNomination> team_bowl_first_nom) {
    if (phase_ != MatchPhase::SuperOverSetup) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::InvalidValue,
            "start_super_over requires SuperOverSetup phase",
            "MATCH_WRONG_PHASE");
    }

    const std::int32_t so_num = super_overs_completed_ + 1;
    // Standard rule: team batting second in main match bats first in SO #1; alternates thereafter.
    const bool bat_first_a = (so_num % 2 == 1) ? main_innings_2_batted_a_ : !main_innings_2_batted_a_;
    TeamRuntime& bat_team = bat_first_a ? team_a_ : team_b_;
    TeamRuntime& bowl_team = bat_first_a ? team_b_ : team_a_;

    auto gather_ids = [](const TeamRuntime& t) {
        std::vector<cl::core::PlayerId> ids;
        ids.reserve(t.xi_players.size());
        for (const auto& p : t.xi_players) ids.push_back(p.id);
        return ids;
    };

    const auto bat_squad_ids = gather_ids(bat_team);
    const auto bowl_squad_ids = gather_ids(bowl_team);

    auto nom_bat = team_bat_first_nom.has_value()
                       ? *team_bat_first_nom
                       : controller().nominate_super_over(bat_team.xi_players, config_.super_over_rules,
                                                          bat_team.so_prior_bowlers,
                                                          bat_team.so_dismissed_batters, rng_);
    auto nom_bowl = team_bowl_first_nom.has_value()
                        ? *team_bowl_first_nom
                        : controller().nominate_super_over(bowl_team.xi_players, config_.super_over_rules,
                                                           bowl_team.so_prior_bowlers,
                                                           bowl_team.so_dismissed_batters, rng_);

    const auto v_bat = cl::rules::RulesEngine::validate_super_over_nomination(
        nom_bat, config_.super_over_rules, bat_squad_ids,
        bat_team.so_prior_bowlers, bat_team.so_dismissed_batters);
    if (!v_bat.valid) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::InvalidValue, v_bat.message, v_bat.reason_key);
    }
    const auto v_bowl = cl::rules::RulesEngine::validate_super_over_nomination(
        nom_bowl, config_.super_over_rules, bowl_squad_ids,
        bowl_team.so_prior_bowlers, bowl_team.so_dismissed_batters);
    if (!v_bowl.valid) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::InvalidValue, v_bowl.message, v_bowl.reason_key);
    }

    pending_so_second_nom_ = nom_bowl;
    std::vector<std::int32_t> order_idx;
    for (const auto& pid : nom_bat.batter_ids) {
        order_idx.push_back(bat_team.find_xi_index(pid));
    }
    const std::int32_t bowler_xi_idx = bowl_team.find_xi_index(nom_bowl.bowler_id);
    bowl_team.so_prior_bowlers.insert(nom_bowl.bowler_id);

    cl::core::MatchPreset so_preset;
    so_preset.overs_per_innings = config_.super_over_rules.overs_per_innings;
    so_preset.balls_per_over = config_.super_over_rules.balls_per_over;
    so_preset.powerplay_overs = so_preset.overs_per_innings;
    so_preset.max_overs_per_bowler = so_preset.overs_per_innings;
    so_preset.max_wickets = config_.super_over_rules.max_wickets;

    SuperOverSummary summary;
    summary.super_over_number = so_num;
    scorecard_.super_overs.push_back(std::move(summary));

    begin_innings(bat_first_a, true, so_num, 0, so_preset, std::nullopt, order_idx, bowler_xi_idx);
    phase_ = MatchPhase::SuperOverInnings1;
    return cl::core::Result<bool>::ok(true);
}

MatchPublicSnapshot MatchSimEngine::get_public_snapshot() const {
    MatchPublicSnapshot snap;
    snap.match_id = config_.match_id;
    snap.phase = phase_;
    snap.pitch_profile = config_.pitch_profile;
    snap.ball_size = config_.ball_size;
    snap.ball_age_balls = pitch_state_.ball_age_balls;
    snap.good_length_wear_01 =
        pitch_state_.zones[static_cast<std::size_t>(cl::core::PitchZone::GoodLength)].wear_01;

    if (phase_ == MatchPhase::Innings1 || phase_ == MatchPhase::Innings2 ||
        phase_ == MatchPhase::SuperOverInnings1 || phase_ == MatchPhase::SuperOverInnings2) {
        const TeamRuntime& bat_team = active_.batting_is_a ? team_a_ : team_b_;
        const TeamRuntime& bowl_team = active_.batting_is_a ? team_b_ : team_a_;
        const auto max_balls = active_.preset.overs_per_innings * active_.preset.balls_per_over;

        snap.is_super_over = active_.is_super_over;
        snap.super_over_number = active_.super_over_number;
        snap.innings_index = active_.innings_index;
        snap.batting_team_id = bat_team.team.id;
        snap.bowling_team_id = bowl_team.team.id;
        snap.total_runs = active_.rules_state.total_runs;
        snap.total_wickets = active_.rules_state.wickets_lost;
        snap.legal_balls = active_.rules_state.legal_balls_in_innings;
        snap.max_legal_balls = max_balls;
        snap.max_wickets = active_.preset.max_wickets;
        snap.over_number = active_.rules_state.over_number;
        snap.ball_in_over = active_.rules_state.ball_in_over;
        snap.is_powerplay = cl::rules::RulesEngine::is_powerplay_over(
            active_.rules_state.over_number, active_.preset);
        snap.is_free_hit_active = active_.rules_state.is_free_hit_active;
        snap.target_runs = active_.rules_state.target_runs;
        snap.current_run_rate = safe_rate(snap.total_runs, snap.legal_balls, active_.preset.balls_per_over);
        if (snap.target_runs.has_value() && snap.total_runs < *snap.target_runs) {
            const auto rem = max_balls - snap.legal_balls;
            snap.required_run_rate = safe_rate(*snap.target_runs - snap.total_runs, rem,
                                               active_.preset.balls_per_over);
        }

        const auto s_xi = active_.batter_order_indices[static_cast<std::size_t>(active_.striker_order_pos)];
        const auto ns_xi = active_.batter_order_indices[static_cast<std::size_t>(active_.non_striker_order_pos)];
        snap.striker_id = bat_team.xi_players[static_cast<std::size_t>(s_xi)].id;
        snap.striker_ratings = bat_team.xi_players[static_cast<std::size_t>(s_xi)].ratings;
        snap.striker_balls_faced = active_.balls_faced_this_innings[static_cast<std::size_t>(s_xi)];
        snap.striker_comfort_pace = bat_team.dyn_states[static_cast<std::size_t>(s_xi)].comfort_vs_pace;
        snap.striker_comfort_spin = bat_team.dyn_states[static_cast<std::size_t>(s_xi)].comfort_vs_spin;
        snap.non_striker_id = bat_team.xi_players[static_cast<std::size_t>(ns_xi)].id;
        snap.previous_over_bowler_id = active_.rules_state.previous_over_bowler_id;

        if (active_.current_bowler_xi_idx >= 0) {
            const auto bi = static_cast<std::size_t>(active_.current_bowler_xi_idx);
            snap.current_bowler_id = bowl_team.xi_players[bi].id;
            snap.current_bowler_style = bowl_team.xi_players[bi].bowling_style;
            snap.current_bowler_fatigue = bowl_team.dyn_states[bi].fatigue;
        }

        snap.bowling_options.reserve(bowl_team.xi_players.size());
        for (std::size_t i = 0; i < bowl_team.xi_players.size(); ++i) {
            const auto& p = bowl_team.xi_players[i];
            const std::int32_t ov = active_.innings_overs_bowled_by_xi[i];
            const auto elig = cl::rules::RulesEngine::can_bowler_bowl_over(
                p.id, ov, active_.rules_state.previous_over_bowler_id, active_.preset);
            BowlerSnapshotOption opt;
            opt.player_id = p.id;
            opt.bowling_style = p.bowling_style;
            opt.legal_balls_bowled = bowl_team.legal_balls_bowled[i];
            opt.overs_completed = ov;
            opt.fatigue = bowl_team.dyn_states[i].fatigue;
            opt.bowl_accuracy = p.ratings.bowl_accuracy;
            opt.bowl_swing = p.ratings.bowl_swing;
            opt.bowl_seam = p.ratings.bowl_seam;
            opt.bowl_spin_turn = p.ratings.bowl_spin_turn;
            opt.bowl_death = p.ratings.bowl_death;
            opt.eligible_this_over = elig.allowed;
            snap.bowling_options.push_back(std::move(opt));
        }
    }
    return snap;
}

void MatchSimEngine::ensure_bowler_selected() {
    if (!active_.need_new_bowler) return;
    TeamRuntime& bowl_team = active_.batting_is_a ? team_b_ : team_a_;
    const auto snap = get_public_snapshot();
    cl::core::PlayerId chosen = controller().choose_next_bowler(snap, rng_);
    std::int32_t idx = bowl_team.find_xi_index(chosen);

    auto valid_idx = [&](std::int32_t candidate) {
        if (candidate < 0 || static_cast<std::size_t>(candidate) >= bowl_team.xi_players.size()) {
            return false;
        }
        return cl::rules::RulesEngine::can_bowler_bowl_over(
                   bowl_team.xi_players[static_cast<std::size_t>(candidate)].id,
                   active_.innings_overs_bowled_by_xi[static_cast<std::size_t>(candidate)],
                   active_.rules_state.previous_over_bowler_id,
                   active_.preset)
            .allowed;
    };

    if (!valid_idx(idx)) {
        for (std::size_t i = 0; i < bowl_team.xi_players.size(); ++i) {
            if (valid_idx(static_cast<std::int32_t>(i))) {
                idx = static_cast<std::int32_t>(i);
                break;
            }
        }
    }

    active_.current_bowler_xi_idx = idx;
    active_.current_over_bowler_runs = 0;
    active_.need_new_bowler = false;

    const auto ui = static_cast<std::size_t>(idx);
    if (active_.bowl_card_slot[ui] < 0) {
        BowlingScorecardEntry bwe;
        bwe.player_id = bowl_team.xi_players[ui].id;
        active_.bowl_card_slot[ui] = static_cast<std::int32_t>(active_.card.bowling_card.size());
        active_.card.bowling_card.push_back(std::move(bwe));
    }
}

cl::core::PlayerId MatchSimEngine::choose_fielder_id(const TeamRuntime& bowling_team,
                                                     cl::core::DismissalType dismissal) noexcept {
    if (dismissal == cl::core::DismissalType::Stumped) {
        return bowling_team.xi_players[static_cast<std::size_t>(bowling_team.keeper_idx)].id;
    }
    if (dismissal == cl::core::DismissalType::Caught || dismissal == cl::core::DismissalType::RunOut) {
        const auto pick = static_cast<std::size_t>(
            rng_.uniform_int(0, static_cast<std::int64_t>(bowling_team.xi_players.size() - 1)));
        return bowling_team.xi_players[pick].id;
    }
    return {};
}

void MatchSimEngine::update_digest_with_event(const MatchEventRecord& ev) noexcept {
    digest_hash_ = fnv1a_mix(digest_hash_, ev.sequence_index);
    digest_hash_ = fnv1a_mix(digest_hash_, static_cast<std::uint64_t>(ev.total_runs_added));
    digest_hash_ = fnv1a_mix(digest_hash_, static_cast<std::uint64_t>(ev.post_total_runs));
    digest_hash_ = fnv1a_mix(digest_hash_, static_cast<std::uint64_t>(ev.post_total_wickets));
    digest_hash_ = fnv1a_mix(digest_hash_, static_cast<std::uint64_t>(ev.post_legal_balls));
    digest_hash_ = fnv1a_mix(digest_hash_, static_cast<std::uint64_t>(ev.ball.extra_type));
    digest_hash_ = fnv1a_mix(digest_hash_, static_cast<std::uint64_t>(ev.ball.dismissal_type));
    digest_hash_ = fnv1a_mix(digest_hash_, static_cast<std::uint64_t>(ev.bowler_runs_charged));
}

void MatchSimEngine::finalize_current_innings() {
    auto& card = active_.card;
    card.total_runs = active_.rules_state.total_runs;
    card.total_wickets = active_.rules_state.wickets_lost;
    card.legal_balls = active_.rules_state.legal_balls_in_innings;
    card.overs_display = format_overs_display(card.legal_balls, active_.preset.balls_per_over);
    card.is_all_out = (card.total_wickets >= active_.preset.max_wickets);
    card.current_run_rate = safe_rate(card.total_runs, card.legal_balls, active_.preset.balls_per_over);
    if (card.target_runs.has_value() && card.total_runs < *card.target_runs) {
        const auto rem = active_.preset.overs_per_innings * active_.preset.balls_per_over - card.legal_balls;
        card.required_run_rate = safe_rate(*card.target_runs - card.total_runs, rem,
                                           active_.preset.balls_per_over);
    } else {
        card.required_run_rate = 0.0;
    }

    for (auto& b : card.batting_card) {
        b.strike_rate = safe_sr(b.runs, b.balls_faced);
    }
    for (auto& bw : card.bowling_card) {
        bw.economy = safe_rate(bw.runs_conceded, bw.legal_balls_bowled, active_.preset.balls_per_over);
    }
    if (active_.active_partnership.runs > 0 || active_.active_partnership.legal_balls > 0 ||
        card.partnerships.empty()) {
        active_.active_partnership.is_unbroken = true;
        card.partnerships.push_back(active_.active_partnership);
    }

    if (phase_ == MatchPhase::Innings1) {
        scorecard_.innings_1 = card;
        const bool next_bat_a = !active_.batting_is_a;
        main_innings_2_batted_a_ = next_bat_a;
        const auto& next_team = next_bat_a ? team_a_ : team_b_;
        std::vector<std::int32_t> order;
        order.reserve(next_team.xi_players.size());
        for (std::size_t i = 0; i < next_team.xi_players.size(); ++i) {
            order.push_back(static_cast<std::int32_t>(i));
        }
        begin_innings(next_bat_a, false, 0, 1, config_.preset, card.total_runs + 1, order, -1);
        phase_ = MatchPhase::Innings2;
    } else if (phase_ == MatchPhase::Innings2) {
        scorecard_.innings_2 = card;
        const auto outcome = cl::rules::RulesEngine::evaluate_match_outcome(
                                 scorecard_.innings_1.total_runs, active_.rules_state, active_.preset)
                                 .take_value();
        scorecard_.outcome_status = outcome.status;
        scorecard_.margin_runs = outcome.margin_runs;
        scorecard_.margin_wickets = outcome.margin_wickets;
        scorecard_.win_margin_key = outcome.localization_key;
        if (outcome.status == cl::rules::MatchOutcomeStatus::Tie) {
            scorecard_.is_tie = true;
            const auto so_elig = cl::rules::RulesEngine::check_super_over_eligible(
                outcome, config_.super_over_rules, super_overs_completed_);
            phase_ = (so_elig.eligible && super_overs_completed_ < config_.max_super_overs)
                         ? MatchPhase::SuperOverSetup
                         : MatchPhase::Completed;
        } else {
            scorecard_.is_tie = false;
            scorecard_.winner_team_id = (outcome.winner_side == cl::rules::WinningSide::BattingFirst)
                                            ? scorecard_.innings_1.batting_team_id
                                            : scorecard_.innings_2.batting_team_id;
            phase_ = MatchPhase::Completed;
        }
    } else if (phase_ == MatchPhase::SuperOverInnings1) {
        auto& so = scorecard_.super_overs.back();
        so.innings_1 = card;
        const bool next_bat_a = !active_.batting_is_a;
        TeamRuntime& next_bat = next_bat_a ? team_a_ : team_b_;
        TeamRuntime& next_bowl = next_bat_a ? team_b_ : team_a_;
        const auto nom_bat = pending_so_second_nom_.value_or(
            controller().nominate_super_over(next_bat.xi_players, config_.super_over_rules,
                                             next_bat.so_prior_bowlers,
                                             next_bat.so_dismissed_batters, rng_));
        pending_so_second_nom_.reset();
        const auto nom_bowl = controller().nominate_super_over(
            next_bowl.xi_players, config_.super_over_rules,
            next_bowl.so_prior_bowlers, next_bowl.so_dismissed_batters, rng_);
        std::vector<std::int32_t> order_idx;
        for (const auto& pid : nom_bat.batter_ids) order_idx.push_back(next_bat.find_xi_index(pid));
        const std::int32_t bowler_xi_idx = next_bowl.find_xi_index(nom_bowl.bowler_id);
        next_bowl.so_prior_bowlers.insert(nom_bowl.bowler_id);

        begin_innings(next_bat_a, true, so.super_over_number, 1, active_.preset,
                      card.total_runs + 1, order_idx, bowler_xi_idx);
        phase_ = MatchPhase::SuperOverInnings2;
    } else if (phase_ == MatchPhase::SuperOverInnings2) {
        auto& so = scorecard_.super_overs.back();
        so.innings_2 = card;
        const auto outcome = cl::rules::RulesEngine::evaluate_match_outcome(
                                 so.innings_1.total_runs, active_.rules_state, active_.preset)
                                 .take_value();
        so.outcome = outcome;
        ++super_overs_completed_;
        scorecard_.outcome_status = outcome.status;
        scorecard_.margin_runs = outcome.margin_runs;
        scorecard_.margin_wickets = outcome.margin_wickets;
        scorecard_.win_margin_key = outcome.localization_key;

        if (outcome.status == cl::rules::MatchOutcomeStatus::Tie) {
            scorecard_.is_tie = true;
            const auto elig = cl::rules::RulesEngine::check_super_over_eligible(
                outcome, config_.super_over_rules, super_overs_completed_);
            phase_ = (elig.eligible && super_overs_completed_ < config_.max_super_overs)
                         ? MatchPhase::SuperOverSetup
                         : MatchPhase::Completed;
        } else {
            scorecard_.is_tie = false;
            scorecard_.winner_team_id = (outcome.winner_side == cl::rules::WinningSide::BattingFirst)
                                            ? so.innings_1.batting_team_id
                                            : so.innings_2.batting_team_id;
            phase_ = MatchPhase::Completed;
        }
    }
    scorecard_.event_digest_hash = digest_hash_;
}

cl::core::Result<MatchEventRecord> MatchSimEngine::step_ball(
    const std::optional<CaptainDeliveryCommand>& command_override) {
    if (phase_ != MatchPhase::Innings1 && phase_ != MatchPhase::Innings2 &&
        phase_ != MatchPhase::SuperOverInnings1 && phase_ != MatchPhase::SuperOverInnings2) {
        return cl::core::Result<MatchEventRecord>::fail(
            cl::core::ErrorCode::InvalidValue,
            "Cannot step delivery outside an active innings phase",
            "MATCH_NO_ACTIVE_INNINGS");
    }

    ensure_bowler_selected();

    TeamRuntime& bat_team = active_.batting_is_a ? team_a_ : team_b_;
    TeamRuntime& bowl_team = active_.batting_is_a ? team_b_ : team_a_;
    const auto s_xi = static_cast<std::size_t>(active_.batter_order_indices[static_cast<std::size_t>(active_.striker_order_pos)]);
    const auto ns_xi = static_cast<std::size_t>(active_.batter_order_indices[static_cast<std::size_t>(active_.non_striker_order_pos)]);
    const auto b_xi = static_cast<std::size_t>(active_.current_bowler_xi_idx);

    const auto snap = get_public_snapshot();
    const CaptainDeliveryCommand cmd = command_override.has_value()
                                           ? *command_override
                                           : controller().choose_delivery_command(snap, rng_);

    cl::physics::DeliveryInput phys_d;
    phys_d.bowler_ratings = bowl_team.xi_players[b_xi].ratings;
    phys_d.bowling_style = bowl_team.xi_players[b_xi].bowling_style;
    phys_d.bowler_state = bowl_team.dyn_states[b_xi];
    phys_d.target_pitch_zone = cmd.target_pitch_zone;
    phys_d.target_line_zone = cmd.target_line_zone;
    phys_d.variation = cmd.variation;
    phys_d.effort_level = cmd.bowler_effort_level;

    cl::physics::BatterActionInput phys_b;
    phys_b.batter_ratings = bat_team.xi_players[s_xi].ratings;
    phys_b.batting_hand = bat_team.xi_players[s_xi].batting_hand;
    phys_b.batter_state = bat_team.dyn_states[s_xi];
    phys_b.intent = cmd.bat_intent;
    phys_b.balls_faced_this_innings = active_.balls_faced_this_innings[s_xi];
    phys_b.preferred_shot_angle_deg = cmd.preferred_shot_angle_deg;

    cl::physics::FieldContext field;
    field.is_powerplay = snap.is_powerplay;
    field.boundary_protection_01 = snap.is_powerplay ? 0.28f : 0.62f;

    // 1. Physics proposes
    const auto phys = cl::physics::BallPhysicsKernel::step_delivery_fixed(
        phys_d, phys_b, pitch_state_, field, rng_, config_.physics_dt_sec);
    if (!phys.is_valid_input) {
        return cl::core::Result<MatchEventRecord>::fail(
            cl::core::ErrorCode::InvalidValue, phys.error_message, phys.error_key);
    }

    // 2. Rules dispose
    cl::rules::DeliveryRuleInput rule_in;
    rule_in.extra_type = phys.candidate_extra;
    rule_in.runs_off_bat = phys.candidate_runs_off_bat;
    rule_in.extra_runs = phys.candidate_extra_runs;
    rule_in.overthrow_runs = phys.candidate_overthrow_runs;
    rule_in.is_misfield = phys.candidate_is_misfield;
    rule_in.is_boundary_4 = phys.candidate_is_boundary_4;
    rule_in.is_boundary_6 = phys.candidate_is_boundary_6;
    rule_in.dismissal = phys.candidate_dismissal;
    rule_in.batters_crossed = phys.candidate_batters_crossed;
    rule_in.dismissed_non_striker = false;

    const auto rule_res = cl::rules::RulesEngine::evaluate_delivery(
        active_.rules_state, rule_in, active_.preset);
    if (!rule_res.is_ok()) {
        return cl::core::Result<MatchEventRecord>::fail(
            rule_res.error().code, rule_res.error().message, rule_res.error().key);
    }
    const auto& rr = rule_res.value();

    // 3. Atomic commit of pitch wear, dynamic state, rules state, scorecard & event record
    if (phys.candidate_extra != cl::core::ExtraType::Wide) {
        cl::physics::BallPhysicsKernel::update_pitch_wear(
            pitch_state_, phys.actual_pitch_zone, cmd.variation);
    } else {
        ++pitch_state_.ball_age_balls;
    }

    const std::int32_t bowler_runs = compute_bowler_runs_charged(
        phys.candidate_extra, phys.candidate_runs_off_bat, rr,
        phys.candidate_extra_runs, phys.candidate_overthrow_runs);

    MatchEventRecord ev;
    ev.sequence_index = next_event_seq_++;
    ev.is_super_over = active_.is_super_over;
    ev.super_over_number = active_.super_over_number;
    ev.is_powerplay = snap.is_powerplay;
    ev.is_free_hit = active_.rules_state.is_free_hit_active;
    ev.next_ball_is_free_hit = rr.next_ball_is_free_hit;
    ev.over_completed = rr.over_completed;
    ev.credit_bowler_wicket = rr.credit_bowler_wicket;
    ev.dismissed_non_striker = rule_in.dismissed_non_striker;
    ev.runs_added_to_batter = rr.runs_added_to_batter;
    ev.runs_added_to_extras = rr.runs_added_to_extras;
    ev.penalty_runs_added = rr.penalty_runs_added;
    ev.overthrow_runs_added = rr.overthrow_runs_added;
    ev.bowler_runs_charged = bowler_runs;
    ev.total_runs_added = rr.total_runs_added;
    ev.is_misfield = rr.is_misfield_recorded;
    ev.batting_reason_key = cmd.batting_reason_key;
    ev.bowling_reason_key = cmd.bowling_reason_key;
    ev.rule_violation_key = rr.violation_reason_key;

    auto& bo = ev.ball;
    bo.innings_index = active_.innings_index;
    bo.over_number = active_.rules_state.over_number;
    bo.ball_in_over = active_.rules_state.ball_in_over;
    bo.is_legal_delivery = rr.is_legal_delivery;
    bo.striker_id = bat_team.xi_players[s_xi].id;
    bo.non_striker_id = bat_team.xi_players[ns_xi].id;
    bo.bowler_id = bowl_team.xi_players[b_xi].id;
    bo.pitch_zone = phys.actual_pitch_zone;
    bo.line_zone = phys.actual_line_zone;
    bo.delivery_type = std::string(cl::physics::to_string(cmd.variation));
    bo.bat_intent = cmd.bat_intent;
    bo.contact_quality = static_cast<float>(phys.contact_quality);
    bo.timing_delta_ms = static_cast<float>(phys.timing_delta_ms);
    bo.runs_off_bat = rr.runs_added_to_batter;
    bo.extra_type = phys.candidate_extra;
    bo.extra_runs = rr.runs_added_to_extras;
    bo.is_boundary_4 = rr.is_boundary_4_recorded;
    bo.is_boundary_6 = rr.is_boundary_6_recorded;
    bo.is_wicket = rr.is_wicket_allowed;
    bo.dismissal_type = rr.final_dismissal;
    bo.shot_angle_deg = static_cast<float>(phys.shot_angle_deg);
    bo.distance_m = static_cast<float>(phys.distance_m);
    bo.why_card = phys.why_card;
    bo.localization_key = rr.is_wicket_allowed
                              ? std::string(cl::rules::RulesEngine::dismissal_localization_key(rr.final_dismissal))
                              : phys.why_card.primary_cause_key;
    if (config_.record_trajectory_samples) {
        ev.trajectory_samples = phys.trajectory_samples;
    }

    // Update team totals & rules state
    active_.rules_state.total_runs += rr.total_runs_added;
    active_.rules_state.is_free_hit_active = rr.next_ball_is_free_hit;
    if (rr.is_legal_delivery) {
        ++active_.rules_state.legal_balls_in_innings;
        ++active_.rules_state.ball_in_over;
    }

    // Update batter stats (Wide does NOT count as a ball faced; NoBall DOES!)
    auto& bat_entry = active_.card.batting_card[static_cast<std::size_t>(active_.bat_card_slot[s_xi])];
    bat_entry.did_bat = true;
    bat_entry.runs += rr.runs_added_to_batter;
    if (phys.candidate_extra != cl::core::ExtraType::Wide) {
        ++bat_entry.balls_faced;
        ++active_.balls_faced_this_innings[s_xi];
    }
    if (rr.is_boundary_4_recorded) ++bat_entry.fours;
    if (rr.is_boundary_6_recorded) ++bat_entry.sixes;

    // Update comfort / confidence slightly with settled contact & boundaries
    const bool bowled_spin = is_spin_style(bowl_team.xi_players[b_xi].bowling_style);
    float& comfort_ref = bowled_spin ? bat_team.dyn_states[s_xi].comfort_vs_spin
                                     : bat_team.dyn_states[s_xi].comfort_vs_pace;
    if (rr.is_boundary_4_recorded || rr.is_boundary_6_recorded) {
        comfort_ref = std::clamp(comfort_ref + 1.8f, 15.0f, 95.0f);
    } else if (rr.runs_added_to_batter > 0) {
        comfort_ref = std::clamp(comfort_ref + 0.6f, 15.0f, 95.0f);
    }

    // Update bowler stats & fatigue
    auto& bowl_entry = active_.card.bowling_card[static_cast<std::size_t>(active_.bowl_card_slot[b_xi])];
    bowl_entry.runs_conceded += bowler_runs;
    active_.current_over_bowler_runs += bowler_runs;
    if (rr.is_legal_delivery) {
        ++bowl_entry.legal_balls_bowled;
        ++bowl_team.legal_balls_bowled[b_xi];
        if (rr.total_runs_added == 0) ++bowl_entry.dot_balls;
    }
    if (phys.candidate_extra == cl::core::ExtraType::Wide) ++bowl_entry.wides;
    if (phys.candidate_extra == cl::core::ExtraType::NoBall) ++bowl_entry.no_balls;
    bowl_team.dyn_states[b_xi].fatigue = std::clamp(
        bowl_team.dyn_states[b_xi].fatigue + static_cast<float>(1.6 * cmd.bowler_effort_level),
        0.0f, 100.0f);

    // Update extras breakdown (zero double counting!)
    auto& ex = active_.card.extras;
    ex.total_extras += rr.runs_added_to_extras;
    ex.penalties += rr.penalty_runs_added;
    ex.overthrows += rr.overthrow_runs_added;
    if (phys.candidate_extra == cl::core::ExtraType::Wide) ex.wides += rr.runs_added_to_extras;
    else if (phys.candidate_extra == cl::core::ExtraType::NoBall) ex.no_balls += rr.runs_added_to_extras;
    else if (phys.candidate_extra == cl::core::ExtraType::Bye) ex.byes += rr.runs_added_to_extras;
    else if (phys.candidate_extra == cl::core::ExtraType::LegBye) ex.leg_byes += rr.runs_added_to_extras;

    // Update live partnership
    active_.active_partnership.runs += rr.total_runs_added;
    if (rr.is_legal_delivery) ++active_.active_partnership.legal_balls;

    // Handle legal wicket dismissal & replacement
    if (rr.is_wicket_allowed) {
        ++active_.rules_state.wickets_lost;
        if (rr.credit_bowler_wicket) ++bowl_entry.wickets;

        const std::size_t out_xi = rule_in.dismissed_non_striker ? ns_xi : s_xi;
        const auto out_slot = static_cast<std::size_t>(active_.bat_card_slot[out_xi]);
        auto& out_entry = active_.card.batting_card[out_slot];
        out_entry.did_bat = true;
        out_entry.is_out = true;
        out_entry.dismissal_type = rr.final_dismissal;
        out_entry.dismissal_bowler_id = rr.credit_bowler_wicket ? bowl_team.xi_players[b_xi].id : "";
        out_entry.dismissal_fielder_id = choose_fielder_id(bowl_team, rr.final_dismissal);
        out_entry.dismissal_key =
            std::string(cl::rules::RulesEngine::dismissal_localization_key(rr.final_dismissal));

        ev.batter_out_id = out_entry.player_id;
        bo.fielder_id = out_entry.dismissal_fielder_id;

        if (active_.is_super_over) {
            bat_team.so_dismissed_batters.insert(out_entry.player_id);
        }

        FallOfWicket fow;
        fow.wicket_number = active_.rules_state.wickets_lost;
        fow.runs_at_fall = active_.rules_state.total_runs;
        fow.legal_balls_at_fall = active_.rules_state.legal_balls_in_innings;
        fow.batter_out_id = out_entry.player_id;
        fow.dismissal_type = rr.final_dismissal;
        fow.bowler_id = out_entry.dismissal_bowler_id;
        active_.card.fall_of_wickets.push_back(std::move(fow));

        active_.active_partnership.is_unbroken = false;
        active_.card.partnerships.push_back(active_.active_partnership);

        // Replace dismissed batter if more batters remain and innings not ended yet.
        const bool has_next = active_.next_batter_order_pos <
                              static_cast<std::int32_t>(active_.batter_order_indices.size());
        const std::int32_t surviving_pos = rule_in.dismissed_non_striker
                                               ? active_.striker_order_pos
                                               : active_.non_striker_order_pos;
        if (has_next && active_.rules_state.wickets_lost < active_.preset.max_wickets) {
            const std::int32_t incoming_pos = active_.next_batter_order_pos++;
            const auto inc_xi = static_cast<std::size_t>(
                active_.batter_order_indices[static_cast<std::size_t>(incoming_pos)]);
            active_.card.batting_card[static_cast<std::size_t>(active_.bat_card_slot[inc_xi])].did_bat = true;

            if (rr.new_batter_on_strike) {
                active_.striker_order_pos = incoming_pos;
                active_.non_striker_order_pos = surviving_pos;
            } else {
                active_.striker_order_pos = surviving_pos;
                active_.non_striker_order_pos = incoming_pos;
            }
            active_.rules_state.striker_id =
                bat_team.xi_players[static_cast<std::size_t>(
                    active_.batter_order_indices[static_cast<std::size_t>(active_.striker_order_pos)])]
                    .id;
            active_.rules_state.non_striker_id =
                bat_team.xi_players[static_cast<std::size_t>(
                    active_.batter_order_indices[static_cast<std::size_t>(active_.non_striker_order_pos)])]
                    .id;
            active_.active_partnership = PartnershipEntry{
                active_.rules_state.wickets_lost,
                active_.rules_state.striker_id,
                active_.rules_state.non_striker_id,
                0, 0, true
            };
        } else {
            active_.active_partnership = PartnershipEntry{};
        }
    } else if (rr.swap_strike_after_ball) {
        std::swap(active_.striker_order_pos, active_.non_striker_order_pos);
        std::swap(active_.rules_state.striker_id, active_.rules_state.non_striker_id);
    }

    // End-of-over accounting (maiden check: 0 runs charged to bowler over the completed over!)
    if (rr.over_completed) {
        if (active_.current_over_bowler_runs == 0) {
            ++bowl_entry.maidens;
        }
        ++bowl_team.overs_completed[b_xi];
        ++active_.innings_overs_bowled_by_xi[b_xi];
        active_.rules_state.previous_over_bowler_id = bowl_team.xi_players[b_xi].id;
        active_.rules_state.ball_in_over = 0;
        ++active_.rules_state.over_number;
        active_.need_new_bowler = true;
        active_.current_over_bowler_runs = 0;
    }

    ev.post_total_runs = active_.rules_state.total_runs;
    ev.post_total_wickets = active_.rules_state.wickets_lost;
    ev.post_legal_balls = active_.rules_state.legal_balls_in_innings;

    update_digest_with_event(ev);
    if (config_.record_ball_events) {
        event_log_.push_back(ev);
    }

    // Innings end check
    const auto end_res = cl::rules::RulesEngine::check_innings_end(active_.rules_state, active_.preset);
    if (end_res.is_ok() && end_res.value().ended) {
        finalize_current_innings();
    }

    return cl::core::Result<MatchEventRecord>::ok(ev);
}

cl::core::Result<std::vector<MatchEventRecord>> MatchSimEngine::simulate_over(
    std::int32_t max_deliveries_safety) {
    if (phase_ != MatchPhase::Innings1 && phase_ != MatchPhase::Innings2 &&
        phase_ != MatchPhase::SuperOverInnings1 && phase_ != MatchPhase::SuperOverInnings2) {
        return cl::core::Result<std::vector<MatchEventRecord>>::fail(
            cl::core::ErrorCode::InvalidValue,
            "No active innings for simulate_over",
            "MATCH_NO_ACTIVE_INNINGS");
    }
    std::vector<MatchEventRecord> out;
    const auto start_phase = phase_;
    for (std::int32_t i = 0; i < max_deliveries_safety; ++i) {
        auto r = step_ball();
        if (!r) return cl::core::Result<std::vector<MatchEventRecord>>::fail(
            r.error().code, r.error().message, r.error().key);
        const bool finished_over = r.value().over_completed;
        out.push_back(std::move(r.value()));
        if (finished_over || phase_ != start_phase) break;
    }
    return cl::core::Result<std::vector<MatchEventRecord>>::ok(std::move(out));
}

cl::core::Result<InningsScorecard> MatchSimEngine::simulate_innings(
    std::int32_t max_deliveries_safety) {
    if (phase_ != MatchPhase::Innings1 && phase_ != MatchPhase::Innings2 &&
        phase_ != MatchPhase::SuperOverInnings1 && phase_ != MatchPhase::SuperOverInnings2) {
        return cl::core::Result<InningsScorecard>::fail(
            cl::core::ErrorCode::InvalidValue,
            "No active innings for simulate_innings",
            "MATCH_NO_ACTIVE_INNINGS");
    }
    const auto start_phase = phase_;
    for (std::int32_t i = 0; i < max_deliveries_safety; ++i) {
        auto r = step_ball();
        if (!r) return cl::core::Result<InningsScorecard>::fail(
            r.error().code, r.error().message, r.error().key);
        if (phase_ != start_phase) break;
    }
    if (start_phase == MatchPhase::Innings1) return cl::core::Result<InningsScorecard>::ok(scorecard_.innings_1);
    if (start_phase == MatchPhase::Innings2) return cl::core::Result<InningsScorecard>::ok(scorecard_.innings_2);
    if (start_phase == MatchPhase::SuperOverInnings1) {
        return cl::core::Result<InningsScorecard>::ok(scorecard_.super_overs.back().innings_1);
    }
    return cl::core::Result<InningsScorecard>::ok(scorecard_.super_overs.back().innings_2);
}

cl::core::Result<MatchScorecard> MatchSimEngine::simulate_match() {
    if (phase_ == MatchPhase::PreMatch) {
        auto t = perform_toss();
        if (!t) return cl::core::Result<MatchScorecard>::fail(
            t.error().code, t.error().message, t.error().key);
    }
    if (phase_ == MatchPhase::Uninitialized) {
        return cl::core::Result<MatchScorecard>::fail(
            cl::core::ErrorCode::InvalidValue,
            "MatchSimEngine is not initialized",
            "MATCH_NOT_INITIALIZED");
    }

    std::int32_t safety = 0;
    while (phase_ != MatchPhase::Completed && safety < 2500) {
        ++safety;
        if (phase_ == MatchPhase::SuperOverSetup) {
            auto sr = start_super_over();
            if (!sr) return cl::core::Result<MatchScorecard>::fail(
                sr.error().code, sr.error().message, sr.error().key);
            continue;
        }
        auto br = step_ball();
        if (!br) return cl::core::Result<MatchScorecard>::fail(
            br.error().code, br.error().message, br.error().key);
    }
    scorecard_.event_digest_hash = digest_hash_;
    return cl::core::Result<MatchScorecard>::ok(scorecard_);
}

cl::core::ValidationReport MatchSimEngine::audit_event_log_against_scorecard(
    const MatchScorecard& scorecard,
    const std::vector<MatchEventRecord>& events) {
    cl::core::ValidationReport rep;

    auto audit_innings = [&](const InningsScorecard& card,
                             bool is_so,
                             std::int32_t so_num,
                             std::int32_t inn_idx,
                             const std::string& tag) {
        std::int32_t runs = 0, wkts = 0, legal = 0, ex_tot = 0;
        std::int32_t ex_w = 0, ex_nb = 0, ex_b = 0, ex_lb = 0;
        std::map<cl::core::PlayerId, std::int32_t> bat_runs, bat_balls, bat_4, bat_6;
        std::map<cl::core::PlayerId, std::int32_t> bowl_balls, bowl_runs, bowl_wkts, bowl_w, bowl_nb, bowl_dots;
        std::map<cl::core::PlayerId, std::int32_t> bowl_maidens;
        std::int32_t over_runs = 0;
        std::int32_t fow_count = 0;

        for (const auto& ev : events) {
            if (ev.is_super_over != is_so || ev.super_over_number != so_num ||
                ev.ball.innings_index != inn_idx) {
                continue;
            }
            runs += ev.total_runs_added;
            ex_tot += ev.runs_added_to_extras;
            if (ev.ball.is_legal_delivery) ++legal;
            if (ev.ball.is_wicket) {
                ++wkts;
                ++fow_count;
            }

            if (ev.ball.extra_type == cl::core::ExtraType::Wide) ex_w += ev.runs_added_to_extras;
            else if (ev.ball.extra_type == cl::core::ExtraType::NoBall) ex_nb += ev.runs_added_to_extras;
            else if (ev.ball.extra_type == cl::core::ExtraType::Bye) ex_b += ev.runs_added_to_extras;
            else if (ev.ball.extra_type == cl::core::ExtraType::LegBye) ex_lb += ev.runs_added_to_extras;

            bat_runs[ev.ball.striker_id] += ev.runs_added_to_batter;
            if (ev.ball.extra_type != cl::core::ExtraType::Wide) {
                bat_balls[ev.ball.striker_id] += 1;
            }
            if (ev.ball.is_boundary_4) bat_4[ev.ball.striker_id] += 1;
            if (ev.ball.is_boundary_6) bat_6[ev.ball.striker_id] += 1;

            bowl_runs[ev.ball.bowler_id] += ev.bowler_runs_charged;
            if (ev.ball.is_legal_delivery) {
                bowl_balls[ev.ball.bowler_id] += 1;
                if (ev.total_runs_added == 0) bowl_dots[ev.ball.bowler_id] += 1;
            }
            if (ev.ball.extra_type == cl::core::ExtraType::Wide) bowl_w[ev.ball.bowler_id] += 1;
            if (ev.ball.extra_type == cl::core::ExtraType::NoBall) bowl_nb[ev.ball.bowler_id] += 1;
            if (ev.ball.is_wicket && ev.credit_bowler_wicket) bowl_wkts[ev.ball.bowler_id] += 1;

            over_runs += ev.bowler_runs_charged;
            if (ev.over_completed) {
                if (over_runs == 0) bowl_maidens[ev.ball.bowler_id] += 1;
                over_runs = 0;
            }
        }

        if (runs != card.total_runs) rep.add(cl::core::ErrorCode::InvalidValue, tag, "Total runs mismatch");
        if (wkts != card.total_wickets) rep.add(cl::core::ErrorCode::InvalidValue, tag, "Total wickets mismatch");
        if (legal != card.legal_balls) rep.add(cl::core::ErrorCode::InvalidValue, tag, "Legal balls mismatch");
        if (ex_tot != card.extras.total_extras) rep.add(cl::core::ErrorCode::InvalidValue, tag, "Extras total mismatch");
        if (ex_w != card.extras.wides || ex_nb != card.extras.no_balls ||
            ex_b != card.extras.byes || ex_lb != card.extras.leg_byes) {
            rep.add(cl::core::ErrorCode::InvalidValue, tag, "Extras breakdown mismatch");
        }
        if (ex_w + ex_nb + ex_b + ex_lb != card.extras.total_extras) {
            rep.add(cl::core::ErrorCode::InvalidValue, tag, "Extras components do not sum to total_extras");
        }
        if (static_cast<std::int32_t>(card.fall_of_wickets.size()) != fow_count) {
            rep.add(cl::core::ErrorCode::InvalidValue, tag, "Fall of wickets count mismatch");
        }

        std::int32_t p_runs = 0, p_balls = 0;
        for (const auto& p : card.partnerships) {
            p_runs += p.runs;
            p_balls += p.legal_balls;
        }
        if (p_runs != card.total_runs) rep.add(cl::core::ErrorCode::InvalidValue, tag, "Partnership runs sum mismatch");
        if (p_balls != card.legal_balls) rep.add(cl::core::ErrorCode::InvalidValue, tag, "Partnership balls sum mismatch");

        for (const auto& b : card.batting_card) {
            if (b.runs != bat_runs[b.player_id] || b.balls_faced != bat_balls[b.player_id] ||
                b.fours != bat_4[b.player_id] || b.sixes != bat_6[b.player_id]) {
                rep.add(cl::core::ErrorCode::InvalidValue, tag + ":" + b.player_id, "Batter card mismatch");
            }
        }
        for (const auto& bw : card.bowling_card) {
            if (bw.legal_balls_bowled != bowl_balls[bw.player_id] ||
                bw.runs_conceded != bowl_runs[bw.player_id] ||
                bw.wickets != bowl_wkts[bw.player_id] ||
                bw.maidens != bowl_maidens[bw.player_id] ||
                bw.wides != bowl_w[bw.player_id] ||
                bw.no_balls != bowl_nb[bw.player_id] ||
                bw.dot_balls != bowl_dots[bw.player_id]) {
                rep.add(cl::core::ErrorCode::InvalidValue, tag + ":" + bw.player_id, "Bowling card mismatch");
            }
        }
    };

    if (!scorecard.is_standalone_super_over) {
        audit_innings(scorecard.innings_1, false, 0, 0, "INN1");
        audit_innings(scorecard.innings_2, false, 0, 1, "INN2");
    }
    for (const auto& so : scorecard.super_overs) {
        const std::string pfx = "SO" + std::to_string(so.super_over_number);
        audit_innings(so.innings_1, true, so.super_over_number, 0, pfx + "_INN1");
        audit_innings(so.innings_2, true, so.super_over_number, 1, pfx + "_INN2");
    }
    return rep;
}

MatchCheckpointState MatchSimEngine::export_checkpoint() const {
    auto copy_team = [](const TeamRuntime& t) {
        return MatchTeamCheckpoint{
            t.team, t.selection, t.xi_players, t.dyn_states, t.legal_balls_bowled,
            t.overs_completed, t.so_prior_bowlers, t.so_dismissed_batters, t.keeper_idx
        };
    };
    MatchActiveInningsCheckpoint ac{
        active_.is_super_over,
        active_.super_over_number,
        active_.innings_index,
        active_.batting_is_a,
        active_.preset,
        active_.rules_state,
        active_.card,
        active_.batter_order_indices,
        active_.bat_card_slot,
        active_.bowl_card_slot,
        active_.balls_faced_this_innings,
        active_.striker_order_pos,
        active_.non_striker_order_pos,
        active_.next_batter_order_pos,
        active_.current_bowler_xi_idx,
        active_.need_new_bowler,
        active_.current_over_bowler_runs,
        active_.active_partnership,
        active_.so_allowed_bowler_xi,
        active_.so_max_wickets,
        active_.innings_overs_bowled_by_xi
    };
    return MatchCheckpointState{
        config_,
        phase_,
        rng_.initial_seed(),
        rng_.state(),
        pitch_state_,
        copy_team(team_a_),
        copy_team(team_b_),
        std::move(ac),
        scorecard_,
        event_log_,
        next_event_seq_,
        digest_hash_,
        super_overs_completed_,
        main_innings_2_batted_a_,
        pending_so_second_nom_
    };
}

cl::core::Result<bool> MatchSimEngine::import_checkpoint(const MatchCheckpointState& cp) {
    if (cp.phase == MatchPhase::Uninitialized) {
        config_ = cp.config;
        phase_ = MatchPhase::Uninitialized;
        return cl::core::Result<bool>::ok(true);
    }

    // Reject degenerate all-zero xoshiro256** RNG state.
    if (cp.rng_state[0] == 0 && cp.rng_state[1] == 0 &&
        cp.rng_state[2] == 0 && cp.rng_state[3] == 0) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::InvalidValue,
            "Degenerate all-zero RNG state in match checkpoint",
            "MATCH_CP_ZERO_RNG");
    }

    if (!std::isfinite(cp.config.physics_dt_sec) || cp.config.physics_dt_sec <= 0.0 ||
        cp.config.physics_dt_sec > 0.1 || cp.config.ball_size < 1 || cp.config.ball_size > 3 ||
        cp.config.boundary_m.straight_m <= 0 || cp.config.boundary_m.square_m <= 0) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::InvalidValue, "Invalid match config dimensions", "MATCH_CP_BAD_CONFIG");
    }

    // Validate pitch floats are finite & non-negative
    if (!std::isfinite(cp.pitch_state.hardness) || !std::isfinite(cp.pitch_state.grass_cover) ||
        !std::isfinite(cp.pitch_state.moisture) || cp.pitch_state.ball_age_balls < 0 ||
        cp.pitch_state.ball_size < 1 || cp.pitch_state.ball_size > 3 ||
        cp.pitch_state.boundary_m.straight_m <= 0 || cp.pitch_state.boundary_m.square_m <= 0) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::InvalidValue, "Invalid or non-finite pitch state", "MATCH_CP_BAD_PITCH");
    }
    for (const auto& z : cp.pitch_state.zones) {
        if (!std::isfinite(z.wear_01) || !std::isfinite(z.rough_01) ||
            !std::isfinite(z.crack_01) || z.deliveries_pitched < 0) {
            return cl::core::Result<bool>::fail(
                cl::core::ErrorCode::InvalidValue, "Invalid pitch zone wear", "MATCH_CP_BAD_WEAR");
        }
    }

    auto validate_team_cp = [](const MatchTeamCheckpoint& t) -> bool {
        if (t.team.id.empty() || t.xi_players.size() < 3) return false;
        const std::size_t n = t.xi_players.size();
        if (t.dyn_states.size() != n || t.legal_balls_bowled.size() != n ||
            t.overs_completed.size() != n) return false;
        if (t.keeper_idx < 0 || static_cast<std::size_t>(t.keeper_idx) >= n) return false;
        for (const auto& ds : t.dyn_states) {
            if (!std::isfinite(ds.current_form) || !std::isfinite(ds.fatigue) ||
                !std::isfinite(ds.comfort_vs_pace) || !std::isfinite(ds.comfort_vs_spin)) {
                return false;
            }
        }
        return true;
    };
    if (!validate_team_cp(cp.team_a) || !validate_team_cp(cp.team_b) ||
        cp.team_a.team.id == cp.team_b.team.id) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::InvalidValue, "Invalid team checkpoint state", "MATCH_CP_BAD_TEAM");
    }

    // Active-innings bounds checks
    const bool in_active = (cp.phase == MatchPhase::Innings1 || cp.phase == MatchPhase::Innings2 ||
                            cp.phase == MatchPhase::SuperOverInnings1 ||
                            cp.phase == MatchPhase::SuperOverInnings2);
    if (in_active) {
        const auto& a = cp.active;
        const auto& bat_t = a.batting_is_a ? cp.team_a : cp.team_b;
        const auto& bowl_t = a.batting_is_a ? cp.team_b : cp.team_a;
        const auto max_balls = a.preset.overs_per_innings * a.preset.balls_per_over;
        if (a.preset.overs_per_innings <= 0 || a.preset.balls_per_over <= 0 ||
            a.preset.max_wickets <= 0 || a.rules_state.total_runs < 0 ||
            a.rules_state.wickets_lost < 0 || a.rules_state.wickets_lost > a.preset.max_wickets ||
            a.rules_state.legal_balls_in_innings < 0 ||
            a.rules_state.legal_balls_in_innings > max_balls ||
            a.rules_state.ball_in_over < 0 || a.rules_state.ball_in_over >= a.preset.balls_per_over) {
            return cl::core::Result<bool>::fail(
                cl::core::ErrorCode::OutOfRange, "Impossible active innings state", "MATCH_CP_BAD_INNINGS");
        }
        if (a.batter_order_indices.size() < 2 ||
            a.bat_card_slot.size() != bat_t.xi_players.size() ||
            a.bowl_card_slot.size() != bowl_t.xi_players.size() ||
            a.balls_faced_this_innings.size() != bat_t.xi_players.size() ||
            a.innings_overs_bowled_by_xi.size() != bowl_t.xi_players.size()) {
            return cl::core::Result<bool>::fail(
                cl::core::ErrorCode::InvalidValue, "Active innings array sizing mismatch", "MATCH_CP_SIZING");
        }
        const auto ord_sz = static_cast<std::int32_t>(a.batter_order_indices.size());
        if (a.striker_order_pos < 0 || a.striker_order_pos >= ord_sz ||
            a.non_striker_order_pos < 0 || a.non_striker_order_pos >= ord_sz ||
            a.striker_order_pos == a.non_striker_order_pos) {
            return cl::core::Result<bool>::fail(
                cl::core::ErrorCode::OutOfRange, "Invalid striker/non-striker positions", "MATCH_CP_BATTERS");
        }
        if (a.current_bowler_xi_idx < -1 ||
            a.current_bowler_xi_idx >= static_cast<std::int32_t>(bowl_t.xi_players.size())) {
            return cl::core::Result<bool>::fail(
                cl::core::ErrorCode::OutOfRange, "Invalid current bowler index", "MATCH_CP_BOWLER");
        }
        for (auto xi : a.batter_order_indices) {
            if (xi < 0 || xi >= static_cast<std::int32_t>(bat_t.xi_players.size())) {
                return cl::core::Result<bool>::fail(
                    cl::core::ErrorCode::OutOfRange, "Batter order index out of range", "MATCH_CP_ORDER_IDX");
            }
        }
    }

    // Validate completed match scorecard bounds & event consistency when Completed with full event log
    if (cp.scorecard.innings_1.total_runs < 0 || cp.scorecard.innings_2.total_runs < 0 ||
        cp.scorecard.innings_1.total_wickets < 0 || cp.scorecard.innings_2.total_wickets < 0) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::OutOfRange, "Negative scorecard totals", "MATCH_CP_BAD_SCORECARD");
    }
    if (cp.phase == MatchPhase::Completed && cp.config.record_ball_events && !cp.event_log.empty()) {
        const auto rep = audit_event_log_against_scorecard(cp.scorecard, cp.event_log);
        if (!rep.valid()) {
            return cl::core::Result<bool>::fail(
                cl::core::ErrorCode::InvalidValue,
                "Event log does not match scorecard: " + rep.issues.front().message,
                "MATCH_CP_AUDIT_MISMATCH");
        }
    }

    // Atomic commit into live engine state
    auto restore_team = [](const MatchTeamCheckpoint& src) {
        return TeamRuntime{
            src.team, src.selection, src.xi_players, src.dyn_states, src.legal_balls_bowled,
            src.overs_completed, src.so_prior_bowlers, src.so_dismissed_batters, src.keeper_idx
        };
    };

    config_ = cp.config;
    phase_ = cp.phase;
    rng_.reseed(cp.rng_initial_seed);
    rng_.set_state(cp.rng_state);
    pitch_state_ = cp.pitch_state;
    team_a_ = restore_team(cp.team_a);
    team_b_ = restore_team(cp.team_b);
    active_ = ActiveInnings{
        cp.active.is_super_over,
        cp.active.super_over_number,
        cp.active.innings_index,
        cp.active.batting_is_a,
        cp.active.preset,
        cp.active.rules_state,
        cp.active.card,
        cp.active.batter_order_indices,
        cp.active.bat_card_slot,
        cp.active.bowl_card_slot,
        cp.active.balls_faced_this_innings,
        cp.active.striker_order_pos,
        cp.active.non_striker_order_pos,
        cp.active.next_batter_order_pos,
        cp.active.current_bowler_xi_idx,
        cp.active.need_new_bowler,
        cp.active.current_over_bowler_runs,
        cp.active.active_partnership,
        cp.active.so_allowed_bowler_xi,
        cp.active.so_max_wickets,
        cp.active.innings_overs_bowled_by_xi
    };
    scorecard_ = cp.scorecard;
    event_log_ = cp.event_log;
    next_event_seq_ = cp.next_event_seq;
    digest_hash_ = cp.digest_hash;
    super_overs_completed_ = cp.super_overs_completed;
    main_innings_2_batted_a_ = cp.main_innings_2_batted_a;
    pending_so_second_nom_ = cp.pending_so_second_nom;
    return cl::core::Result<bool>::ok(true);
}

} // namespace cl::match
