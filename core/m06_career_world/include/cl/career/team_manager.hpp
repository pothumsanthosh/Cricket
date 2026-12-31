#pragma once

#include "cl/core/models.hpp"
#include "cl/core/types.hpp"

#include <cstdint>
#include <map>
#include <optional>
#include <vector>

namespace cl::career {

// Optional substitute & reserve limits applied on top of core Ruleset/AuctionPreset.
// Set max_substitutes = 0 to represent rulesets that do not permit named substitutes.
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

// Helper predicates (single consistent definition across squad & XI validation)
bool is_wicketkeeper_option(const cl::core::Player& player) noexcept;
bool is_bowling_option(const cl::core::Player& player) noexcept;

// m06_career_world Lite: Team Creation, Squad Registration & Playing XI Validation.
// Pure C++20, zero Unreal Engine / OS dependencies; reuses m01_core_types directly.
class TeamManager {
public:
    // --- Team creation & editing ---
    cl::core::Result<bool> create_team(const cl::core::Team& team);
    cl::core::Result<bool> register_teams(const std::vector<cl::core::Team>& teams);
    cl::core::Result<bool> update_team(const cl::core::Team& updated);
    cl::core::Result<bool> remove_team(const cl::core::TeamId& team_id);

    const cl::core::Team* find_team(const cl::core::TeamId& team_id) const noexcept;
    std::vector<cl::core::Team> teams() const;
    std::size_t team_count() const noexcept { return teams_.size(); }

    // --- Player pool registration ---
    cl::core::Result<bool> register_player(const cl::core::Player& player);
    cl::core::Result<bool> register_players(const std::vector<cl::core::Player>& players);
    const cl::core::Player* find_player(const cl::core::PlayerId& player_id) const noexcept;
    std::size_t player_count() const noexcept { return players_.size(); }

    // --- Squad registration & player assignment ---
    cl::core::Result<bool> assign_player_to_team(const cl::core::TeamId& team_id,
                                                 const cl::core::PlayerId& player_id,
                                                 const cl::core::AuctionPreset& preset);
    cl::core::Result<bool> unassign_player_from_team(const cl::core::TeamId& team_id,
                                                     const cl::core::PlayerId& player_id);

    std::vector<cl::core::PlayerId> get_squad_ids(const cl::core::TeamId& team_id) const;
    std::vector<cl::core::PlayerId> get_unassigned_player_ids() const;
    std::optional<cl::core::TeamId> find_player_team(const cl::core::PlayerId& player_id) const;
    SquadSummary summarize_squad(const cl::core::TeamId& team_id) const;

    // --- Squad validation ---
    cl::core::ValidationReport validate_squad(const cl::core::TeamId& team_id,
                                              const cl::core::AuctionPreset& auction_preset,
                                              const cl::core::XIRestrictions& xi_rules) const;

    // --- Playing XI, substitute & reserve validation and storage ---
    cl::core::ValidationReport validate_matchday_selection(
        const cl::core::TeamId& team_id,
        const MatchdaySelection& selection,
        const cl::core::XIRestrictions& xi_rules,
        const MatchdaySelectionLimits& limits = {}) const;

    cl::core::Result<bool> set_matchday_selection(
        const cl::core::TeamId& team_id,
        const MatchdaySelection& selection,
        const cl::core::XIRestrictions& xi_rules,
        const MatchdaySelectionLimits& limits = {});

    const MatchdaySelection* get_matchday_selection(const cl::core::TeamId& team_id) const noexcept;
    std::vector<cl::core::PlayerId> get_unselected_squad_ids(const cl::core::TeamId& team_id) const;

private:
    std::map<cl::core::TeamId, cl::core::Team> teams_;
    std::map<cl::core::PlayerId, cl::core::Player> players_;
    std::map<cl::core::TeamId, std::vector<cl::core::PlayerId>> squads_;
    std::map<cl::core::PlayerId, cl::core::TeamId> player_to_team_;
    std::map<cl::core::TeamId, MatchdaySelection> selections_;
};

} // namespace cl::career
