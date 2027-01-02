#pragma once

#include "cl/career/team_manager.hpp"
#include "cl/core/seeded_rng.hpp"
#include "cl/core/types.hpp"
#include "cl/match/match_types.hpp"
#include "cl/match/tactical_controller.hpp"
#include "cl/physics/ball_physics.hpp"
#include "cl/rules/rules_engine.hpp"

#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace cl::match {

// Complete checkpoint of MatchSimEngine state for deterministic save/load/resume (M8).
struct MatchTeamCheckpoint {
    cl::core::Team team{};
    cl::career::MatchdaySelection selection{};
    std::vector<cl::core::Player> xi_players;
    std::vector<cl::core::PlayerDynamicState> dyn_states;
    std::vector<std::int32_t> legal_balls_bowled;
    std::vector<std::int32_t> overs_completed;
    std::set<cl::core::PlayerId> so_prior_bowlers;
    std::set<cl::core::PlayerId> so_dismissed_batters;
    std::int32_t keeper_idx = 0;
};

struct MatchActiveInningsCheckpoint {
    bool is_super_over = false;
    std::int32_t super_over_number = 0;
    std::int32_t innings_index = 0;
    bool batting_is_a = true;
    cl::core::MatchPreset preset{};
    cl::rules::InningsBallState rules_state{};
    InningsScorecard card{};
    std::vector<std::int32_t> batter_order_indices;
    std::vector<std::int32_t> bat_card_slot;
    std::vector<std::int32_t> bowl_card_slot;
    std::vector<std::int32_t> balls_faced_this_innings;
    std::int32_t striker_order_pos = 0;
    std::int32_t non_striker_order_pos = 1;
    std::int32_t next_batter_order_pos = 2;
    std::int32_t current_bowler_xi_idx = -1;
    bool need_new_bowler = true;
    std::int32_t current_over_bowler_runs = 0;
    PartnershipEntry active_partnership{};
    std::vector<std::int32_t> so_allowed_bowler_xi;
    std::int32_t so_max_wickets = 2;
    std::vector<std::int32_t> innings_overs_bowled_by_xi;
};

struct MatchCheckpointState {
    MatchConfig config{};
    MatchPhase phase = MatchPhase::Uninitialized;
    cl::core::Seed rng_initial_seed = 0;
    cl::core::SeededRng::State rng_state{};
    cl::physics::PitchConditionState pitch_state{};
    MatchTeamCheckpoint team_a{};
    MatchTeamCheckpoint team_b{};
    MatchActiveInningsCheckpoint active{};
    MatchScorecard scorecard{};
    std::vector<MatchEventRecord> event_log;
    std::uint32_t next_event_seq = 0;
    std::uint64_t digest_hash = 14695981039346656037ULL;
    std::int32_t super_overs_completed = 0;
    bool main_innings_2_batted_a = false;
    std::optional<cl::rules::SuperOverNomination> pending_so_second_nom;
};

// Independent, pure C++20 deterministic cricket match simulator (Layer B — M4).
// Links ONLY: m01_core_types, m02_rules_engine, m03_ball_physics, m06_career_world.
// Never links m05_auction_engine or m07_ai_decision_core (zero circular dependencies).
class MatchSimEngine {
public:
    explicit MatchSimEngine(const ITacticalController* external_controller = nullptr) noexcept;

    cl::core::Result<bool> initialize_match(const MatchConfig& config,
                                            const cl::career::TeamManager& team_mgr,
                                            const cl::core::TeamId& team_a_id,
                                            const cl::core::TeamId& team_b_id,
                                            cl::core::Seed seed);

    cl::core::Result<bool> initialize_standalone_super_over(
        const MatchConfig& config,
        const cl::career::TeamManager& team_mgr,
        const cl::core::TeamId& team_a_id,
        const cl::core::TeamId& team_b_id,
        cl::core::Seed seed);

    cl::core::Result<TossResult> perform_toss(
        std::optional<TossDecision> caller_decision_override = std::nullopt);

    cl::core::Result<bool> start_super_over(
        std::optional<cl::rules::SuperOverNomination> team_bat_first_nom = std::nullopt,
        std::optional<cl::rules::SuperOverNomination> team_bowl_first_nom = std::nullopt);

    cl::core::Result<MatchEventRecord> step_ball(
        const std::optional<CaptainDeliveryCommand>& command_override = std::nullopt);

    cl::core::Result<std::vector<MatchEventRecord>> simulate_over(
        std::int32_t max_deliveries_safety = 30);

    cl::core::Result<InningsScorecard> simulate_innings(
        std::int32_t max_deliveries_safety = 600);

    cl::core::Result<MatchScorecard> simulate_match();

    MatchPhase phase() const noexcept { return phase_; }
    const MatchConfig& config() const noexcept { return config_; }
    MatchPublicSnapshot get_public_snapshot() const;
    const MatchScorecard& get_scorecard() const noexcept { return scorecard_; }
    const std::vector<MatchEventRecord>& get_event_log() const noexcept { return event_log_; }
    std::uint64_t compute_state_digest() const noexcept { return digest_hash_; }

    // Persistence checkpoint export/import (atomic validation before replace)
    MatchCheckpointState export_checkpoint() const;
    cl::core::Result<bool> import_checkpoint(const MatchCheckpointState& checkpoint);

    // Automated audit helper: reconstructs scorecard totals solely from emitted event_log.
    static cl::core::ValidationReport audit_event_log_against_scorecard(
        const MatchScorecard& scorecard,
        const std::vector<MatchEventRecord>& events);

private:
    struct TeamRuntime {
        cl::core::Team team{};
        cl::career::MatchdaySelection selection{};
        std::vector<cl::core::Player> xi_players; // Indexed [0..xi_size-1] in batting order
        std::vector<cl::core::PlayerDynamicState> dyn_states;
        std::vector<std::int32_t> legal_balls_bowled;
        std::vector<std::int32_t> overs_completed;
        std::set<cl::core::PlayerId> so_prior_bowlers;
        std::set<cl::core::PlayerId> so_dismissed_batters;
        std::int32_t keeper_idx = 0;

        std::int32_t find_xi_index(const cl::core::PlayerId& id) const noexcept;
    };

    struct ActiveInnings {
        bool is_super_over = false;
        std::int32_t super_over_number = 0;
        std::int32_t innings_index = 0;
        bool batting_is_a = true;
        cl::core::MatchPreset preset{};
        cl::rules::InningsBallState rules_state{};
        InningsScorecard card{};
        std::vector<std::int32_t> batter_order_indices; // Index into batting TeamRuntime::xi_players
        std::vector<std::int32_t> bat_card_slot;        // Maps xi_idx -> card.batting_card index
        std::vector<std::int32_t> bowl_card_slot;       // Maps xi_idx -> card.bowling_card index
        std::vector<std::int32_t> balls_faced_this_innings;
        std::int32_t striker_order_pos = 0;
        std::int32_t non_striker_order_pos = 1;
        std::int32_t next_batter_order_pos = 2;
        std::int32_t current_bowler_xi_idx = -1;
        bool need_new_bowler = true;
        std::int32_t current_over_bowler_runs = 0;
        PartnershipEntry active_partnership{};
        std::vector<std::int32_t> so_allowed_bowler_xi;
        std::int32_t so_max_wickets = 2;
        std::vector<std::int32_t> innings_overs_bowled_by_xi;
    };

    const ITacticalController& controller() const noexcept;
    cl::core::Result<bool> setup_teams_internal(const MatchConfig& config,
                                                const cl::career::TeamManager& team_mgr,
                                                const cl::core::TeamId& team_a_id,
                                                const cl::core::TeamId& team_b_id,
                                                cl::core::Seed seed);
    void begin_innings(bool batting_is_a,
                       bool is_super_over,
                       std::int32_t super_over_number,
                       std::int32_t innings_index,
                       const cl::core::MatchPreset& preset,
                       std::optional<std::int32_t> target_runs,
                       const std::vector<std::int32_t>& order_xi_indices,
                       std::int32_t so_bowler_xi_idx);
    void finalize_current_innings();
    void update_digest_with_event(const MatchEventRecord& ev) noexcept;
    void ensure_bowler_selected();
    cl::core::PlayerId choose_fielder_id(const TeamRuntime& bowling_team,
                                         cl::core::DismissalType dismissal) noexcept;
    static std::uint64_t fnv1a_mix(std::uint64_t h, std::uint64_t v) noexcept;
    static std::uint64_t fnv1a_str(std::uint64_t h, const std::string& s) noexcept;

    DefaultTacticalController default_controller_{};
    const ITacticalController* external_controller_ = nullptr;

    MatchConfig config_{};
    MatchPhase phase_ = MatchPhase::Uninitialized;
    cl::core::SeededRng rng_{};
    cl::physics::PitchConditionState pitch_state_{};
    TeamRuntime team_a_{};
    TeamRuntime team_b_{};
    ActiveInnings active_{};
    MatchScorecard scorecard_{};
    std::vector<MatchEventRecord> event_log_;
    std::uint32_t next_event_seq_ = 0;
    std::uint64_t digest_hash_ = 14695981039346656037ULL;
    std::int32_t super_overs_completed_ = 0;
    bool main_innings_2_batted_a_ = false;
    std::optional<cl::rules::SuperOverNomination> pending_so_second_nom_;
};

} // namespace cl::match
