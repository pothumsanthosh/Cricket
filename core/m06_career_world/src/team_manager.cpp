#include "cl/career/team_manager.hpp"

#include "cl/core/data_loader.hpp"

#include <algorithm>
#include <set>
#include <sstream>

namespace cl::career {

namespace {

std::string join_issues(const cl::core::ValidationReport& report) {
    std::ostringstream oss;
    for (std::size_t i = 0; i < report.issues.size(); ++i) {
        if (i > 0) oss << "; ";
        oss << report.issues[i].path << ": " << report.issues[i].message;
    }
    return oss.str();
}

void erase_id(std::vector<cl::core::PlayerId>& vec, const cl::core::PlayerId& id) {
    vec.erase(std::remove(vec.begin(), vec.end(), id), vec.end());
}

} // namespace

bool is_wicketkeeper_option(const cl::core::Player& player,
                            const SquadRulesPolicy& policy) noexcept {
    if (player.ratings.keeping >= policy.min_keeper_rating) {
        return true;
    }
    return player.primary_role == cl::core::PrimaryRole::Wicketkeeper &&
           policy.min_keeper_rating <= 60;
}

bool is_bowling_option(const cl::core::Player& player,
                       const SquadRulesPolicy& policy) noexcept {
    if (player.bowling_style == cl::core::BowlingStyle::None) {
        return false;
    }
    return player.ratings.bowl_accuracy >= policy.min_bowler_accuracy;
}

// ---------------- Team creation, category & editing ----------------
cl::core::Result<bool> TeamManager::create_team(const cl::core::Team& team,
                                                TeamCategory category) {
    if (teams_.contains(team.id)) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::DuplicateId,
            "Team already exists: " + team.id,
            "TEAM_DUPLICATE_ID"
        );
    }
    const auto rep = cl::core::validate_teams({team});
    if (!rep.valid()) {
        return cl::core::Result<bool>::fail(
            rep.issues.front().code,
            join_issues(rep),
            "TEAM_VALIDATION_FAILED"
        );
    }
    teams_.insert_or_assign(team.id, team);
    team_categories_.insert_or_assign(team.id, category);
    squads_.try_emplace(team.id);
    return cl::core::Result<bool>::ok(true);
}

cl::core::Result<bool> TeamManager::register_teams(const std::vector<cl::core::Team>& teams,
                                                   TeamCategory default_category) {
    const auto rep = cl::core::validate_teams(teams);
    if (!rep.valid()) {
        return cl::core::Result<bool>::fail(
            rep.issues.front().code,
            join_issues(rep),
            "TEAM_VALIDATION_FAILED"
        );
    }
    for (const auto& t : teams) {
        if (teams_.contains(t.id)) {
            return cl::core::Result<bool>::fail(
                cl::core::ErrorCode::DuplicateId,
                "Team already registered: " + t.id,
                "TEAM_DUPLICATE_ID"
            );
        }
    }
    for (const auto& t : teams) {
        teams_.insert_or_assign(t.id, t);
        team_categories_.insert_or_assign(t.id, default_category);
        squads_.try_emplace(t.id);
    }
    return cl::core::Result<bool>::ok(true);
}

cl::core::Result<bool> TeamManager::update_team(const cl::core::Team& updated) {
    auto it = teams_.find(updated.id);
    if (it == teams_.end()) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::InvalidReference,
            "Cannot update unknown team: " + updated.id,
            "TEAM_NOT_FOUND"
        );
    }
    const auto rep = cl::core::validate_teams({updated});
    if (!rep.valid()) {
        return cl::core::Result<bool>::fail(
            rep.issues.front().code,
            join_issues(rep),
            "TEAM_VALIDATION_FAILED"
        );
    }
    it->second = updated;
    return cl::core::Result<bool>::ok(true);
}

cl::core::Result<bool> TeamManager::set_team_category(const cl::core::TeamId& team_id,
                                                      TeamCategory category) {
    if (!teams_.contains(team_id)) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::InvalidReference,
            "Unknown team: " + team_id,
            "TEAM_NOT_FOUND"
        );
    }
    team_categories_.insert_or_assign(team_id, category);
    return cl::core::Result<bool>::ok(true);
}

std::optional<TeamCategory> TeamManager::get_team_category(
    const cl::core::TeamId& team_id) const noexcept {
    auto it = team_categories_.find(team_id);
    if (it == team_categories_.end()) return std::nullopt;
    return it->second;
}

cl::core::Result<bool> TeamManager::remove_team(const cl::core::TeamId& team_id) {
    auto it = teams_.find(team_id);
    if (it == teams_.end()) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::InvalidReference,
            "Cannot remove unknown team: " + team_id,
            "TEAM_NOT_FOUND"
        );
    }
    if (auto sq = squads_.find(team_id); sq != squads_.end()) {
        for (const auto& pid : sq->second) {
            player_to_team_.erase(pid);
        }
        squads_.erase(sq);
    }
    selections_.erase(team_id);
    team_categories_.erase(team_id);
    teams_.erase(it);
    return cl::core::Result<bool>::ok(true);
}

const cl::core::Team* TeamManager::find_team(const cl::core::TeamId& team_id) const noexcept {
    auto it = teams_.find(team_id);
    return (it == teams_.end()) ? nullptr : &it->second;
}

std::vector<cl::core::Team> TeamManager::teams() const {
    std::vector<cl::core::Team> out;
    out.reserve(teams_.size());
    for (const auto& [_, t] : teams_) {
        out.push_back(t);
    }
    return out;
}

// ---------------- Player pool registration ----------------
cl::core::Result<bool> TeamManager::register_player(const cl::core::Player& player) {
    if (players_.contains(player.id)) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::DuplicateId,
            "Player already registered: " + player.id,
            "PLAYER_DUPLICATE_ID"
        );
    }
    const auto known = teams();
    const auto rep = cl::core::validate_players({player}, known.empty() ? nullptr : &known);
    if (!rep.valid()) {
        return cl::core::Result<bool>::fail(
            rep.issues.front().code,
            join_issues(rep),
            "PLAYER_VALIDATION_FAILED"
        );
    }
    players_.insert_or_assign(player.id, player);
    return cl::core::Result<bool>::ok(true);
}

cl::core::Result<bool> TeamManager::register_players(const std::vector<cl::core::Player>& players) {
    const auto known = teams();
    const auto rep = cl::core::validate_players(players, known.empty() ? nullptr : &known);
    if (!rep.valid()) {
        return cl::core::Result<bool>::fail(
            rep.issues.front().code,
            join_issues(rep),
            "PLAYER_VALIDATION_FAILED"
        );
    }
    for (const auto& p : players) {
        if (players_.contains(p.id)) {
            return cl::core::Result<bool>::fail(
                cl::core::ErrorCode::DuplicateId,
                "Player already registered: " + p.id,
                "PLAYER_DUPLICATE_ID"
            );
        }
    }
    for (const auto& p : players) {
        players_.insert_or_assign(p.id, p);
    }
    return cl::core::Result<bool>::ok(true);
}

const cl::core::Player* TeamManager::find_player(const cl::core::PlayerId& player_id) const noexcept {
    auto it = players_.find(player_id);
    return (it == players_.end()) ? nullptr : &it->second;
}

// ---------------- Squad assignment & atomic transfer ----------------
cl::core::Result<bool> TeamManager::assign_player_to_team(const cl::core::TeamId& team_id,
                                                          const cl::core::PlayerId& player_id,
                                                          const cl::core::AuctionPreset& preset,
                                                          const SquadRulesPolicy& policy) {
    if (!teams_.contains(team_id)) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::InvalidReference,
            "Unknown team: " + team_id,
            "TEAM_NOT_FOUND"
        );
    }
    const auto* player = find_player(player_id);
    if (player == nullptr) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::InvalidReference,
            "Unknown player: " + player_id,
            "PLAYER_NOT_FOUND"
        );
    }
    if (auto existing = player_to_team_.find(player_id); existing != player_to_team_.end()) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::DuplicateId,
            "Player " + player_id + " already assigned to " + existing->second,
            "PLAYER_ALREADY_ASSIGNED"
        );
    }
    if (policy.enforce_gender_pool && player->gender_pool != policy.required_gender_pool) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::InvalidValue,
            "Player gender pool does not match competition ruleset: " + player_id,
            "PLAYER_POOL_MISMATCH"
        );
    }

    auto& squad = squads_[team_id];
    if (static_cast<std::int32_t>(squad.size()) >= preset.max_squad) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::OutOfRange,
            "Squad is already at maximum size (" + std::to_string(preset.max_squad) + ")",
            cl::core::loc::kBidErrSquadFull
        );
    }

    if (player->is_overseas_in_default_league) {
        std::int32_t overseas = 0;
        for (const auto& pid : squad) {
            if (const auto* member = find_player(pid); member && member->is_overseas_in_default_league) {
                ++overseas;
            }
        }
        if (overseas >= preset.max_overseas_squad) {
            return cl::core::Result<bool>::fail(
                cl::core::ErrorCode::OutOfRange,
                "Overseas squad cap reached (" + std::to_string(preset.max_overseas_squad) + ")",
                cl::core::loc::kBidErrOverseasCap
            );
        }
    }

    squad.push_back(player_id);
    player_to_team_.insert_or_assign(player_id, team_id);
    return cl::core::Result<bool>::ok(true);
}

cl::core::Result<bool> TeamManager::unassign_player_from_team(const cl::core::TeamId& team_id,
                                                              const cl::core::PlayerId& player_id) {
    auto sq = squads_.find(team_id);
    if (sq == squads_.end()) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::InvalidReference,
            "Unknown team: " + team_id,
            "TEAM_NOT_FOUND"
        );
    }
    auto owner = player_to_team_.find(player_id);
    if (owner == player_to_team_.end() || owner->second != team_id) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::InvalidReference,
            "Player " + player_id + " is not assigned to team " + team_id,
            "PLAYER_NOT_IN_SQUAD"
        );
    }

    erase_id(sq->second, player_id);
    player_to_team_.erase(owner);

    if (auto sel = selections_.find(team_id); sel != selections_.end()) {
        auto& s = sel->second;
        const bool was_in_xi =
            std::find(s.xi.playing_xi_ids.begin(), s.xi.playing_xi_ids.end(), player_id) !=
            s.xi.playing_xi_ids.end();
        erase_id(s.substitute_ids, player_id);
        erase_id(s.reserve_ids, player_id);
        if (was_in_xi) {
            selections_.erase(sel);
        }
    }

    return cl::core::Result<bool>::ok(true);
}

cl::core::Result<bool> TeamManager::transfer_player(const cl::core::TeamId& from_team_id,
                                                    const cl::core::TeamId& to_team_id,
                                                    const cl::core::PlayerId& player_id,
                                                    const cl::core::AuctionPreset& target_preset,
                                                    const SquadRulesPolicy& target_policy) {
    if (from_team_id == to_team_id) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::InvalidValue,
            "Cannot transfer a player to the same team: " + from_team_id,
            "TRANSFER_SAME_TEAM"
        );
    }
    if (!teams_.contains(from_team_id)) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::InvalidReference,
            "Unknown source team: " + from_team_id,
            "TEAM_NOT_FOUND"
        );
    }
    if (!teams_.contains(to_team_id)) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::InvalidReference,
            "Unknown target team: " + to_team_id,
            "TEAM_NOT_FOUND"
        );
    }
    const auto* player = find_player(player_id);
    if (!player) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::InvalidReference,
            "Unknown player: " + player_id,
            "PLAYER_NOT_FOUND"
        );
    }
    auto owner = player_to_team_.find(player_id);
    if (owner == player_to_team_.end() || owner->second != from_team_id) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::InvalidReference,
            "Player " + player_id + " is not owned by source team " + from_team_id,
            "PLAYER_NOT_IN_SQUAD"
        );
    }

    // Pre-validate target team constraints BEFORE modifying source team (atomic transfer)
    if (target_policy.enforce_gender_pool &&
        player->gender_pool != target_policy.required_gender_pool) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::InvalidValue,
            "Player gender pool does not match target competition ruleset: " + player_id,
            "PLAYER_POOL_MISMATCH"
        );
    }
    const auto& dst_squad = squads_[to_team_id];
    if (static_cast<std::int32_t>(dst_squad.size()) >= target_preset.max_squad) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::OutOfRange,
            "Target team squad is full (" + std::to_string(target_preset.max_squad) + ")",
            cl::core::loc::kBidErrSquadFull
        );
    }
    if (player->is_overseas_in_default_league) {
        std::int32_t overseas = 0;
        for (const auto& pid : dst_squad) {
            if (const auto* member = find_player(pid); member && member->is_overseas_in_default_league) {
                ++overseas;
            }
        }
        if (overseas >= target_preset.max_overseas_squad) {
            return cl::core::Result<bool>::fail(
                cl::core::ErrorCode::OutOfRange,
                "Target team overseas cap reached (" +
                    std::to_string(target_preset.max_overseas_squad) + ")",
                cl::core::loc::kBidErrOverseasCap
            );
        }
    }

    auto rem = unassign_player_from_team(from_team_id, player_id);
    if (!rem) return rem;
    return assign_player_to_team(to_team_id, player_id, target_preset, target_policy);
}

std::vector<cl::core::PlayerId> TeamManager::get_squad_ids(const cl::core::TeamId& team_id) const {
    auto it = squads_.find(team_id);
    return (it == squads_.end()) ? std::vector<cl::core::PlayerId>{} : it->second;
}

std::vector<cl::core::PlayerId> TeamManager::get_unassigned_player_ids() const {
    std::vector<cl::core::PlayerId> out;
    for (const auto& [pid, _] : players_) {
        if (!player_to_team_.contains(pid)) {
            out.push_back(pid);
        }
    }
    return out;
}

std::optional<cl::core::TeamId> TeamManager::find_player_team(const cl::core::PlayerId& player_id) const {
    auto it = player_to_team_.find(player_id);
    if (it == player_to_team_.end()) return std::nullopt;
    return it->second;
}

SquadSummary TeamManager::summarize_squad(const cl::core::TeamId& team_id,
                                          const SquadRulesPolicy& policy) const {
    SquadSummary s;
    s.team_id = team_id;
    auto it = squads_.find(team_id);
    if (it == squads_.end()) return s;

    for (const auto& pid : it->second) {
        const auto* p = find_player(pid);
        if (!p) continue;
        ++s.total_players;
        if (p->is_overseas_in_default_league) ++s.overseas_players;
        else ++s.domestic_players;
        if (is_wicketkeeper_option(*p, policy)) ++s.wicketkeepers;
        if (is_bowling_option(*p, policy)) ++s.bowling_options;
        ++s.role_counts[p->primary_role];
    }
    return s;
}

// ---------------- Squad validation ----------------
cl::core::ValidationReport TeamManager::validate_squad(
    const cl::core::TeamId& team_id,
    const cl::core::AuctionPreset& auction_preset,
    const cl::core::XIRestrictions& xi_rules,
    const SquadRulesPolicy& policy) const {
    cl::core::ValidationReport rep;
    if (!teams_.contains(team_id)) {
        rep.add(cl::core::ErrorCode::InvalidReference, "team_id", "Unknown team: " + team_id);
        return rep;
    }

    const auto squad_ids = get_squad_ids(team_id);
    std::set<cl::core::PlayerId> seen;
    std::int32_t overseas = 0;
    std::int32_t keepers  = 0;
    std::int32_t bowlers  = 0;

    for (const auto& pid : squad_ids) {
        if (!seen.insert(pid).second) {
            rep.add(cl::core::ErrorCode::DuplicateId, "squad", "Duplicate player in squad: " + pid);
            continue;
        }
        const auto* p = find_player(pid);
        if (!p) {
            rep.add(cl::core::ErrorCode::InvalidReference, "squad", "Unknown player: " + pid);
            continue;
        }
        if (policy.enforce_gender_pool && p->gender_pool != policy.required_gender_pool) {
            rep.add(cl::core::ErrorCode::InvalidValue, "squad.gender_pool",
                    "Player does not match competition gender pool: " + pid);
        }
        if (p->is_overseas_in_default_league) ++overseas;
        if (is_wicketkeeper_option(*p, policy)) ++keepers;
        if (is_bowling_option(*p, policy)) ++bowlers;
    }

    const auto count = static_cast<std::int32_t>(seen.size());
    if (count < auction_preset.min_squad) {
        rep.add(cl::core::ErrorCode::OutOfRange, "squad.size",
                "Squad size " + std::to_string(count) + " is below minimum " +
                    std::to_string(auction_preset.min_squad));
    }
    if (count > auction_preset.max_squad) {
        rep.add(cl::core::ErrorCode::OutOfRange, "squad.size",
                "Squad size " + std::to_string(count) + " exceeds maximum " +
                    std::to_string(auction_preset.max_squad));
    }
    if (overseas > auction_preset.max_overseas_squad) {
        rep.add(cl::core::ErrorCode::OutOfRange, "squad.overseas",
                "Overseas count " + std::to_string(overseas) + " exceeds maximum " +
                    std::to_string(auction_preset.max_overseas_squad));
    }
    if (keepers < xi_rules.min_wicketkeepers_xi) {
        rep.add(cl::core::ErrorCode::InvalidValue, "squad.wicketkeepers",
                "Squad needs at least " + std::to_string(xi_rules.min_wicketkeepers_xi) +
                    " wicketkeeper option(s)");
    }
    if (bowlers < xi_rules.min_bowling_options_xi) {
        rep.add(cl::core::ErrorCode::InvalidValue, "squad.bowling_options",
                "Squad needs at least " + std::to_string(xi_rules.min_bowling_options_xi) +
                    " bowling option(s)");
    }
    return rep;
}

// ---------------- Playing XI, substitute & reserve validation ----------------
cl::core::ValidationReport TeamManager::validate_matchday_selection(
    const cl::core::TeamId& team_id,
    const MatchdaySelection& selection,
    const cl::core::XIRestrictions& xi_rules,
    const MatchdaySelectionLimits& limits,
    const SquadRulesPolicy& policy) const {
    cl::core::ValidationReport rep;
    if (!teams_.contains(team_id)) {
        rep.add(cl::core::ErrorCode::InvalidReference, "team_id", "Unknown team: " + team_id);
        return rep;
    }

    const auto squad_vec = get_squad_ids(team_id);
    const std::set<cl::core::PlayerId> squad_set(squad_vec.begin(), squad_vec.end());

    const auto& xi = selection.xi;
    if (static_cast<std::int32_t>(xi.playing_xi_ids.size()) != xi_rules.xi_size) {
        rep.add(cl::core::ErrorCode::OutOfRange, "xi.playing_xi_ids",
                "Playing XI must contain exactly " + std::to_string(xi_rules.xi_size) + " players");
    }

    std::set<cl::core::PlayerId> xi_set;
    std::int32_t xi_overseas = 0;
    std::int32_t xi_keepers  = 0;
    std::int32_t xi_bowlers  = 0;

    for (const auto& pid : xi.playing_xi_ids) {
        if (!xi_set.insert(pid).second) {
            rep.add(cl::core::ErrorCode::DuplicateId, "xi.playing_xi_ids",
                    "Duplicate player in Playing XI: " + pid);
            continue;
        }
        if (!squad_set.contains(pid)) {
            rep.add(cl::core::ErrorCode::InvalidReference, "xi.playing_xi_ids",
                    "Player not in team squad: " + pid);
            continue;
        }
        const auto* p = find_player(pid);
        if (!p) continue;
        if (policy.enforce_gender_pool && p->gender_pool != policy.required_gender_pool) {
            rep.add(cl::core::ErrorCode::InvalidValue, "xi.gender_pool",
                    "Player does not match competition gender pool: " + pid);
        }
        if (p->is_overseas_in_default_league) ++xi_overseas;
        if (is_wicketkeeper_option(*p, policy)) ++xi_keepers;
        if (is_bowling_option(*p, policy)) ++xi_bowlers;
    }

    if (xi_overseas > xi_rules.max_overseas_xi) {
        rep.add(cl::core::ErrorCode::OutOfRange, "xi.overseas",
                "Playing XI overseas count " + std::to_string(xi_overseas) + " exceeds " +
                    std::to_string(xi_rules.max_overseas_xi));
    }
    if (xi_keepers < xi_rules.min_wicketkeepers_xi) {
        rep.add(cl::core::ErrorCode::InvalidValue, "xi.wicketkeepers",
                "Playing XI needs at least " + std::to_string(xi_rules.min_wicketkeepers_xi) +
                    " wicketkeeper option(s)");
    }
    if (xi_bowlers < xi_rules.min_bowling_options_xi) {
        rep.add(cl::core::ErrorCode::InvalidValue, "xi.bowling_options",
                "Playing XI needs at least " + std::to_string(xi_rules.min_bowling_options_xi) +
                    " bowling option(s)");
    }

    if (xi.captain_id.empty() || !xi_set.contains(xi.captain_id)) {
        rep.add(cl::core::ErrorCode::InvalidReference, "xi.captain_id",
                "Captain must be a member of the Playing XI");
    }
    if (xi.wicketkeeper_id.empty() || !xi_set.contains(xi.wicketkeeper_id)) {
        rep.add(cl::core::ErrorCode::InvalidReference, "xi.wicketkeeper_id",
                "Designated wicketkeeper must be a member of the Playing XI");
    } else if (const auto* wk = find_player(xi.wicketkeeper_id);
               wk && !is_wicketkeeper_option(*wk, policy)) {
        rep.add(cl::core::ErrorCode::InvalidValue, "xi.wicketkeeper_id",
                "Designated wicketkeeper lacks keeping capability: " + xi.wicketkeeper_id);
    }

    if (!xi.batting_order_ids.empty()) {
        std::set<cl::core::PlayerId> order_set;
        if (xi.batting_order_ids.size() != xi.playing_xi_ids.size()) {
            rep.add(cl::core::ErrorCode::InvalidValue, "xi.batting_order_ids",
                    "Batting order length must match Playing XI size");
        }
        for (const auto& pid : xi.batting_order_ids) {
            if (!order_set.insert(pid).second) {
                rep.add(cl::core::ErrorCode::DuplicateId, "xi.batting_order_ids",
                        "Duplicate player in batting order: " + pid);
            } else if (!xi_set.contains(pid)) {
                rep.add(cl::core::ErrorCode::InvalidReference, "xi.batting_order_ids",
                        "Batting order player not in Playing XI: " + pid);
            }
        }
    }

    if (!xi.bowling_priority_ids.empty()) {
        std::set<cl::core::PlayerId> bowl_set;
        for (const auto& pid : xi.bowling_priority_ids) {
            if (!bowl_set.insert(pid).second) {
                rep.add(cl::core::ErrorCode::DuplicateId, "xi.bowling_priority_ids",
                        "Duplicate player in bowling priority: " + pid);
            } else if (!xi_set.contains(pid)) {
                rep.add(cl::core::ErrorCode::InvalidReference, "xi.bowling_priority_ids",
                        "Bowling priority player not in Playing XI: " + pid);
            } else if (const auto* bp = find_player(pid); bp && !is_bowling_option(*bp, policy)) {
                rep.add(cl::core::ErrorCode::InvalidValue, "xi.bowling_priority_ids",
                        "Player cannot bowl: " + pid);
            }
        }
    }

    std::set<cl::core::PlayerId> used = xi_set;

    if (!limits.allow_substitutes && !selection.substitute_ids.empty()) {
        rep.add(cl::core::ErrorCode::InvalidValue, "substitute_ids",
                "Substitutes are disabled by this ruleset");
    } else if (static_cast<std::int32_t>(selection.substitute_ids.size()) > limits.max_substitutes) {
        rep.add(cl::core::ErrorCode::OutOfRange, "substitute_ids",
                "Too many substitutes (max " + std::to_string(limits.max_substitutes) + ")");
    }
    for (const auto& pid : selection.substitute_ids) {
        if (!squad_set.contains(pid)) {
            rep.add(cl::core::ErrorCode::InvalidReference, "substitute_ids",
                    "Substitute not in team squad: " + pid);
        } else if (!used.insert(pid).second) {
            rep.add(cl::core::ErrorCode::DuplicateId, "substitute_ids",
                    "Substitute duplicates an XI or substitute player: " + pid);
        } else if (policy.enforce_gender_pool) {
            if (const auto* p = find_player(pid); p && p->gender_pool != policy.required_gender_pool) {
                rep.add(cl::core::ErrorCode::InvalidValue, "substitute_ids",
                        "Substitute gender pool mismatch: " + pid);
            }
        }
    }

    if (!limits.allow_reserves && !selection.reserve_ids.empty()) {
        rep.add(cl::core::ErrorCode::InvalidValue, "reserve_ids",
                "Reserve list is disabled by this ruleset");
    } else if (static_cast<std::int32_t>(selection.reserve_ids.size()) > limits.max_reserves) {
        rep.add(cl::core::ErrorCode::OutOfRange, "reserve_ids",
                "Too many reserve players (max " + std::to_string(limits.max_reserves) + ")");
    }
    for (const auto& pid : selection.reserve_ids) {
        if (!squad_set.contains(pid)) {
            rep.add(cl::core::ErrorCode::InvalidReference, "reserve_ids",
                    "Reserve not in team squad: " + pid);
        } else if (!used.insert(pid).second) {
            rep.add(cl::core::ErrorCode::DuplicateId, "reserve_ids",
                    "Reserve duplicates an XI, substitute, or reserve player: " + pid);
        }
    }

    return rep;
}

cl::core::Result<bool> TeamManager::set_matchday_selection(
    const cl::core::TeamId& team_id,
    const MatchdaySelection& selection,
    const cl::core::XIRestrictions& xi_rules,
    const MatchdaySelectionLimits& limits,
    const SquadRulesPolicy& policy) {
    const auto rep = validate_matchday_selection(team_id, selection, xi_rules, limits, policy);
    if (!rep.valid()) {
        return cl::core::Result<bool>::fail(
            rep.issues.front().code,
            join_issues(rep),
            "MATCHDAY_SELECTION_INVALID"
        );
    }
    MatchdaySelection stored = selection;
    stored.xi.team_id = team_id;
    if (stored.xi.batting_order_ids.empty()) {
        stored.xi.batting_order_ids = stored.xi.playing_xi_ids;
    }
    selections_.insert_or_assign(team_id, std::move(stored));
    return cl::core::Result<bool>::ok(true);
}

const MatchdaySelection* TeamManager::get_matchday_selection(
    const cl::core::TeamId& team_id) const noexcept {
    auto it = selections_.find(team_id);
    return (it == selections_.end()) ? nullptr : &it->second;
}

std::vector<cl::core::PlayerId> TeamManager::get_unselected_squad_ids(
    const cl::core::TeamId& team_id) const {
    const auto squad = get_squad_ids(team_id);
    const auto* sel = get_matchday_selection(team_id);
    if (!sel) return squad;

    std::set<cl::core::PlayerId> selected;
    for (const auto& pid : sel->xi.playing_xi_ids) selected.insert(pid);
    for (const auto& pid : sel->substitute_ids) selected.insert(pid);
    for (const auto& pid : sel->reserve_ids) selected.insert(pid);

    std::vector<cl::core::PlayerId> out;
    for (const auto& pid : squad) {
        if (!selected.contains(pid)) out.push_back(pid);
    }
    return out;
}

CareerWorldSnapshot TeamManager::export_snapshot() const {
    return CareerWorldSnapshot{teams_, team_categories_, players_, squads_, selections_};
}

cl::core::Result<bool> TeamManager::import_snapshot(const CareerWorldSnapshot& snapshot) {
    // Validate teams
    std::vector<cl::core::Team> team_vec;
    team_vec.reserve(snapshot.teams.size());
    for (const auto& [tid, t] : snapshot.teams) {
        if (tid != t.id) {
            return cl::core::Result<bool>::fail(
                cl::core::ErrorCode::InvalidValue,
                "Team map key does not match Team::id: " + tid,
                "CAREER_SNAP_TEAM_KEY_MISMATCH");
        }
        team_vec.push_back(t);
    }
    if (!team_vec.empty()) {
        const auto rep = cl::core::validate_teams(team_vec);
        if (!rep.valid()) {
            return cl::core::Result<bool>::fail(
                rep.issues.front().code, join_issues(rep), "CAREER_SNAP_TEAM_INVALID");
        }
    }

    // Validate players
    std::vector<cl::core::Player> player_vec;
    player_vec.reserve(snapshot.players.size());
    for (const auto& [pid, p] : snapshot.players) {
        if (pid != p.id) {
            return cl::core::Result<bool>::fail(
                cl::core::ErrorCode::InvalidValue,
                "Player map key does not match Player::id: " + pid,
                "CAREER_SNAP_PLAYER_KEY_MISMATCH");
        }
        player_vec.push_back(p);
    }
    if (!player_vec.empty()) {
        const auto rep = cl::core::validate_players(player_vec, &team_vec);
        if (!rep.valid()) {
            return cl::core::Result<bool>::fail(
                rep.issues.front().code, join_issues(rep), "CAREER_SNAP_PLAYER_INVALID");
        }
    }

    // Validate team categories
    std::map<cl::core::TeamId, TeamCategory> cats;
    for (const auto& [tid, _] : snapshot.teams) {
        auto it = snapshot.team_categories.find(tid);
        cats.insert_or_assign(tid, (it != snapshot.team_categories.end()) ? it->second : TeamCategory::Franchise);
    }
    for (const auto& [tid, _] : snapshot.team_categories) {
        if (!snapshot.teams.contains(tid)) {
            return cl::core::Result<bool>::fail(
                cl::core::ErrorCode::InvalidReference,
                "Category references unknown team: " + tid,
                "CAREER_SNAP_UNKNOWN_TEAM");
        }
    }

    // Validate squads & build unique player_to_team index
    std::map<cl::core::TeamId, std::vector<cl::core::PlayerId>> sq_out;
    for (const auto& [tid, _] : snapshot.teams) sq_out.try_emplace(tid);
    std::map<cl::core::PlayerId, cl::core::TeamId> p2t;
    for (const auto& [tid, pids] : snapshot.squads) {
        if (!snapshot.teams.contains(tid)) {
            return cl::core::Result<bool>::fail(
                cl::core::ErrorCode::InvalidReference,
                "Squad references unknown team: " + tid,
                "CAREER_SNAP_UNKNOWN_TEAM");
        }
        for (const auto& pid : pids) {
            if (!snapshot.players.contains(pid)) {
                return cl::core::Result<bool>::fail(
                    cl::core::ErrorCode::InvalidReference,
                    "Squad references unknown player: " + pid,
                    "CAREER_SNAP_UNKNOWN_PLAYER");
            }
            if (p2t.contains(pid)) {
                return cl::core::Result<bool>::fail(
                    cl::core::ErrorCode::DuplicateId,
                    "Player appears in multiple squads or duplicated: " + pid,
                    "CAREER_SNAP_DUPLICATE_PLAYER");
            }
            p2t.insert_or_assign(pid, tid);
        }
        sq_out.insert_or_assign(tid, pids);
    }

    // Validate selections belong to known teams & squad members
    for (const auto& [tid, sel] : snapshot.selections) {
        if (!snapshot.teams.contains(tid)) {
            return cl::core::Result<bool>::fail(
                cl::core::ErrorCode::InvalidReference,
                "Selection references unknown team: " + tid,
                "CAREER_SNAP_UNKNOWN_TEAM");
        }
        const auto& squad_vec = sq_out.at(tid);
        std::set<cl::core::PlayerId> squad_set(squad_vec.begin(), squad_vec.end());
        auto check_list = [&](const std::vector<cl::core::PlayerId>& ids, const char* what) -> bool {
            for (const auto& pid : ids) {
                if (!squad_set.contains(pid)) {
                    (void)what;
                    return false;
                }
            }
            return true;
        };
        if (!check_list(sel.xi.playing_xi_ids, "xi") ||
            !check_list(sel.xi.batting_order_ids, "bat_order") ||
            !check_list(sel.xi.bowling_priority_ids, "bowl_prio") ||
            !check_list(sel.substitute_ids, "sub") ||
            !check_list(sel.reserve_ids, "res")) {
            return cl::core::Result<bool>::fail(
                cl::core::ErrorCode::InvalidReference,
                "MatchdaySelection references player outside team squad for " + tid,
                "CAREER_SNAP_SELECTION_REF_INVALID");
        }
    }

    // Atomic swap into live state
    teams_ = snapshot.teams;
    team_categories_ = std::move(cats);
    players_ = snapshot.players;
    squads_ = std::move(sq_out);
    player_to_team_ = std::move(p2t);
    selections_ = snapshot.selections;
    return cl::core::Result<bool>::ok(true);
}

} // namespace cl::career
