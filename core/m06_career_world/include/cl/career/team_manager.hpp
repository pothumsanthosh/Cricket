#pragma once

#include "cl/core/models.hpp"
#include "cl/core/types.hpp"

#include <cstdint>
#include <map>
#include <optional>
#include <vector>

namespace cl::career {

// Supported team categories (kept in m06_career_world so m01_core_types remains unchanged).
enum class TeamCategory : std::uint8_t {
    Franchise,
    National,
    Custom
};

// Configurable squad & role qualification rules (zero hardcoded format-only thresholds).
struct SquadRulesPolicy {
    std::int32_t min_keeper_rating   = 60;
    std::int32_t min_bowler_accuracy = 0; // 0 = any BowlingStyle != None qualifies
    bool enforce_gender_pool         = false;
    cl::core::GenderPool required_gender_pool = cl::core::GenderPool::Men;
};

// Optional substitute & reserve limits applied on top of core Ruleset/AuctionPreset.
// Set allow_substitutes = false or max_substitutes = 0 when substitutes are not permitted.
struct MatchdaySelectionLimits {
    std::int32_t max_substitutes = 4;
    std::int32_t max_reserves    = 10;
    bool allow_substitutes       = true;
    bool allow_reserves          = true;
};

// Complete matchday lineup extending m01_core_types TeamPlayingXIState without modifying it.
struct MatchdaySelection {
    cl::core::TeamPlayingXIState xi{};
    std::vector<cl::core::PlayerId> substitute_ids;
    std::vector<cl::core::PlayerId> reserve_ids;
};

struct SquadSummary {
    cl::core::TeamId team_id;
    std::int32_t total_players     = 0;
    std::int32_t overseas_players  = 0;
    std::int32_t domestic_players  = 0;
    std::int32_t wicketkeepers     = 0;
    std::int32_t bowling_options   = 0;
    std::map<cl::core::PrimaryRole, std::int32_t> role_counts;
};

// Helper predicates (single consistent definition driven by configurable SquadRulesPolicy)
bool is_wicketkeeper_option(const cl::core::Player& player,
                            const SquadRulesPolicy& policy = {}) noexcept;
bool is_bowling_option(const cl::core::Player& player,
                       const SquadRulesPolicy& policy = {}) noexcept;

// Complete immutable snapshot of TeamManager state for versioned persistence (M8).
struct CareerWorldSnapshot {
    std::map<cl::core::TeamId, cl::core::Team> teams;
    std::map<cl::core::TeamId, TeamCategory> team_categories;
    std::map<cl::core::PlayerId, cl::core::Player> players;
    std::map<cl::core::TeamId, std::vector<cl::core::PlayerId>> squads;
    std::map<cl::core::TeamId, MatchdaySelection> selections;
};

// m06_career_world Lite: Team Creation, Squad Registration, Transfers & Playing XI Validation.
// Pure C++20, zero Unreal Engine / OS dependencies; reuses m01_core_types directly.
class TeamManager {
public:
    // --- Team creation, category & editing ---
    cl::core::Result<bool> create_team(const cl::core::Team& team,
                                       TeamCategory category = TeamCategory::Franchise);
    cl::core::Result<bool> register_teams(const std::vector<cl::core::Team>& teams,
                                          TeamCategory default_category = TeamCategory::Franchise);
    cl::core::Result<bool> update_team(const cl::core::Team& updated);
    cl::core::Result<bool> set_team_category(const cl::core::TeamId& team_id, TeamCategory category);
    std::optional<TeamCategory> get_team_category(const cl::core::TeamId& team_id) const noexcept;
    cl::core::Result<bool> remove_team(const cl::core::TeamId& team_id);

    const cl::core::Team* find_team(const cl::core::TeamId& team_id) const noexcept;
    std::vector<cl::core::Team> teams() const;
    std::size_t team_count() const noexcept { return teams_.size(); }

    // --- Player pool registration ---
    cl::core::Result<bool> register_player(const cl::core::Player& player);
    cl::core::Result<bool> register_players(const std::vector<cl::core::Player>& players);
    const cl::core::Player* find_player(const cl::core::PlayerId& player_id) const noexcept;
    std::size_t player_count() const noexcept { return players_.size(); }

    // --- Squad registration, assignment & atomic player transfer ---
    cl::core::Result<bool> assign_player_to_team(const cl::core::TeamId& team_id,
                                                 const cl::core::PlayerId& player_id,
                                                 const cl::core::AuctionPreset& preset,
                                                 const SquadRulesPolicy& policy = {});
    cl::core::Result<bool> unassign_player_from_team(const cl::core::TeamId& team_id,
                                                     const cl::core::PlayerId& player_id);
    cl::core::Result<bool> transfer_player(const cl::core::TeamId& from_team_id,
                                           const cl::core::TeamId& to_team_id,
                                           const cl::core::PlayerId& player_id,
                                           const cl::core::AuctionPreset& target_preset,
                                           const SquadRulesPolicy& target_policy = {});

    std::vector<cl::core::PlayerId> get_squad_ids(const cl::core::TeamId& team_id) const;
    std::vector<cl::core::PlayerId> get_unassigned_player_ids() const;
    std::optional<cl::core::TeamId> find_player_team(const cl::core::PlayerId& player_id) const;
    SquadSummary summarize_squad(const cl::core::TeamId& team_id,
                                 const SquadRulesPolicy& policy = {}) const;

    // --- Squad validation ---
    cl::core::ValidationReport validate_squad(const cl::core::TeamId& team_id,
                                              const cl::core::AuctionPreset& auction_preset,
                                              const cl::core::XIRestrictions& xi_rules,
                                              const SquadRulesPolicy& policy = {}) const;

    // --- Playing XI, substitute & reserve validation and storage ---
    cl::core::ValidationReport validate_matchday_selection(
        const cl::core::TeamId& team_id,
        const MatchdaySelection& selection,
        const cl::core::XIRestrictions& xi_rules,
        const MatchdaySelectionLimits& limits = {},
        const SquadRulesPolicy& policy = {}) const;

    cl::core::Result<bool> set_matchday_selection(
        const cl::core::TeamId& team_id,
        const MatchdaySelection& selection,
        const cl::core::XIRestrictions& xi_rules,
        const MatchdaySelectionLimits& limits = {},
        const SquadRulesPolicy& policy = {});

    const MatchdaySelection* get_matchday_selection(const cl::core::TeamId& team_id) const noexcept;
    std::vector<cl::core::PlayerId> get_unselected_squad_ids(const cl::core::TeamId& team_id) const;

    // --- Persistence checkpoint export/import (atomic validation before replace) ---
    CareerWorldSnapshot export_snapshot() const;
    cl::core::Result<bool> import_snapshot(const CareerWorldSnapshot& snapshot);

private:
    std::map<cl::core::TeamId, cl::core::Team> teams_;
    std::map<cl::core::TeamId, TeamCategory> team_categories_;
    std::map<cl::core::PlayerId, cl::core::Player> players_;
    std::map<cl::core::TeamId, std::vector<cl::core::PlayerId>> squads_;
    std::map<cl::core::PlayerId, cl::core::TeamId> player_to_team_;
    std::map<cl::core::TeamId, MatchdaySelection> selections_;
};

} // namespace cl::career
