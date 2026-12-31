#include "cl/ai/auction_ai.hpp"
#include "cl/core/data_loader.hpp"
#include "cl/core/seeded_rng.hpp"

#include <cstdint>
#include <iostream>
#include <map>
#include <string>
#include <vector>

#ifndef CL_PROJECT_DATA_DIR
#error "CL_PROJECT_DATA_DIR must be defined by CMake"
#endif

int main() {
    const std::string data_dir = CL_PROJECT_DATA_DIR;
    auto base_teams = cl::core::load_teams_from_file(data_dir + "/sample/fictional_teams.json").take_value();
    auto base_players = cl::core::load_players_from_file(
                            data_dir + "/sample/fictional_players_sample.json", &base_teams)
                            .take_value();
    auto rs = cl::core::load_ruleset_from_file(data_dir + "/sample/prototype1_ruleset.json").take_value();

    std::map<cl::core::PlayerId, cl::core::Player> player_map;
    for (const auto& p : base_players) player_map.insert_or_assign(p.id, p);

    std::int64_t auctions_run = 0;
    std::int64_t violations = 0;
    std::int64_t total_exit_logs = 0;
    cl::core::Credits aggressive_spend = 0;
    cl::core::Credits conservative_spend = 0;

    cl::ai::AuctionAIDecisionCore ai;

    for (std::uint64_t seed = 1; seed <= 200; ++seed) {
        cl::core::SeededRng rng(seed * 104729ULL);
        cl::career::TeamManager mgr;
        mgr.register_teams(base_teams);
        mgr.register_players(base_players);

        cl::auction::AuctionConfig cfg;
        cfg.preset = rs.auction_presets.at("quick_test_preset");
        cfg.preset.starting_purse = 40000000LL;
        cfg.preset.min_squad = 2;
        cfg.preset.max_squad = 5;
        cfg.preset.max_overseas_squad = 2;
        cfg.increment_tiers = rs.increment_tiers;
        cfg.xi_rules = rs.xi_restrictions;
        cfg.allow_rtm = true;
        cfg.allow_accelerated_round = true;

        std::vector<cl::core::TeamId> tids;
        std::map<cl::core::TeamId, cl::ai::BidderPersonalityProfile> profiles;
        const std::vector<cl::ai::BidderArchetype> archetypes = {
            cl::ai::BidderArchetype::Conservative, // TM_AURELIA
            cl::ai::BidderArchetype::Aggressive,   // TM_COASTLINE
            cl::ai::BidderArchetype::Analytical,   // TM_SOLARIS
            cl::ai::BidderArchetype::Balanced,     // TM_VANGUARD
            cl::ai::BidderArchetype::Opportunistic,// TM_DUSTSTORM
            cl::ai::BidderArchetype::Balanced,     // TM_EMERALD
            cl::ai::BidderArchetype::Aggressive,   // TM_APEX
            cl::ai::BidderArchetype::Conservative  // TM_IRONWOOD
        };
        for (std::size_t i = 0; i < base_teams.size(); ++i) {
            tids.push_back(base_teams[i].id);
            profiles.insert_or_assign(base_teams[i].id, cl::ai::make_personality_profile(archetypes[i]));
        }

        cl::auction::AuctionEngine eng(mgr);
        if (!eng.initialize(cfg, tids)) {
            ++violations;
            continue;
        }
        eng.build_auction_pool();

        while (eng.phase() == cl::auction::AuctionPhase::ReadyToStart) {
            auto lr = eng.start_next_lot();
            if (!lr || lr.value() < 0) break;
            auto run_res = cl::ai::run_ai_controlled_lot(eng, ai, profiles, player_map, rng);
            if (!run_res) {
                ++violations;
                break;
            }
        }

        const auto hist = eng.get_history_report();
        cl::core::Credits sum_rem = 0, sum_spend = 0, sum_start = 0;
        for (const auto& tid : tids) {
            const auto* st = eng.get_team_state(tid);
            if (!st) {
                ++violations;
                continue;
            }
            if (st->remaining_purse < 0) ++violations;
            if (static_cast<std::int32_t>(st->squad_player_ids.size()) > cfg.preset.max_squad) ++violations;
            if (st->overseas_count > cfg.preset.max_overseas_squad) ++violations;
            sum_rem += st->remaining_purse;
            sum_start += st->starting_purse;
            sum_spend += hist.total_spend_by_team.at(tid);
        }
        if (sum_rem + sum_spend != sum_start) ++violations;

        conservative_spend += hist.total_spend_by_team.at("TM_AURELIA") +
                              hist.total_spend_by_team.at("TM_IRONWOOD");
        aggressive_spend += hist.total_spend_by_team.at("TM_COASTLINE") +
                            hist.total_spend_by_team.at("TM_APEX");

        for (const auto& lot : hist.lots) {
            for (const auto& er : lot.ai_exit_reasons) {
                if (er.team_id.empty() || er.reason_code == cl::core::AIExitReasonCode::None) {
                    ++violations;
                }
                ++total_exit_logs;
            }
        }
        ++auctions_run;
    }

    // Over 200 full 8-team auctions, Aggressive bidders must outspend Conservative bidders!
    if (aggressive_spend <= conservative_spend) {
        std::cerr << "[FAIL] Expected aggressive spend > conservative spend: agg="
                  << aggressive_spend << " cons=" << conservative_spend << '\n';
        ++violations;
    }
    if (total_exit_logs == 0) ++violations;

    std::cout << "m07_ai_decision_core 200-auction sim: " << auctions_run
              << " auctions, " << total_exit_logs << " exit logs, "
              << "agg=" << aggressive_spend << ", cons=" << conservative_spend
              << ", " << violations << " violations";
    if (violations > 0) {
        std::cout << " [FAIL]\n";
        return 1;
    }
    std::cout << " [OK]\n";
    return 0;
}
