#include "cl/auction/auction_engine.hpp"
#include "cl/core/data_loader.hpp"
#include "cl/core/seeded_rng.hpp"

#include <cstdint>
#include <iostream>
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

    int auctions_run = 0;
    int violations = 0;

    for (std::uint64_t seed = 1; seed <= 1000; ++seed) {
        cl::core::SeededRng rng(seed * 7919ULL);
        cl::career::TeamManager mgr;
        mgr.register_teams(base_teams);
        mgr.register_players(base_players);

        cl::auction::AuctionConfig cfg;
        cfg.preset = rs.auction_presets.at("quick_test_preset");
        cfg.preset.starting_purse = 6000000LL + rng.uniform_int(0, 12000000LL);
        cfg.preset.min_squad = 2;
        cfg.preset.max_squad = 6;
        cfg.preset.max_overseas_squad = 2;
        cfg.increment_tiers = rs.increment_tiers;
        cfg.xi_rules = rs.xi_restrictions;
        cfg.allow_rtm = rng.chance(0.5);
        cfg.allow_accelerated_round = true;

        std::vector<cl::core::TeamId> tids;
        for (std::size_t i = 0; i < 4; ++i) tids.push_back(base_teams[i].id);

        cl::auction::AuctionEngine eng(mgr);
        if (!eng.initialize(cfg, tids)) {
            ++violations;
            continue;
        }
        eng.build_auction_pool();

        while (eng.phase() == cl::auction::AuctionPhase::ReadyToStart) {
            auto lot_res = eng.start_next_lot();
            if (!lot_res || lot_res.value() < 0) break;

            const int rounds = static_cast<int>(rng.uniform_int(0, 8));
            for (int r = 0; r < rounds; ++r) {
                const auto& tid = tids[static_cast<std::size_t>(rng.uniform_int(0, 3))];
                const auto req = eng.calculate_required_next_bid();
                const auto extra = rng.chance(0.25) ? 50000000LL : 0LL; // intentionally force invalid over-bids too
                eng.submit_bid(tid, req + extra);
            }
            auto close_res = eng.close_current_lot();
            if (!close_res) {
                ++violations;
                break;
            }
            if (eng.phase() == cl::auction::AuctionPhase::AwaitingRtm) {
                auto snap = eng.get_public_snapshot();
                if (snap.rtm_eligible_team_id.has_value()) {
                    eng.exercise_rtm(*snap.rtm_eligible_team_id, rng.chance(0.5));
                }
            }
        }

        // Check hard invariants after every single randomized auction
        for (const auto& tid : tids) {
            const auto* st = eng.get_team_state(tid);
            if (!st) {
                ++violations;
                continue;
            }
            if (st->remaining_purse < 0) ++violations;
            if (static_cast<std::int32_t>(st->squad_player_ids.size()) > cfg.preset.max_squad) ++violations;
            if (st->overseas_count > cfg.preset.max_overseas_squad) ++violations;
            if (st->rtm_cards_remaining < 0) ++violations;
        }

        // Verify accounting conservation: sum(remaining_purse) + total_spend == sum(starting_purse)
        const auto hist = eng.get_history_report();
        cl::core::Credits sum_rem = 0;
        cl::core::Credits sum_spend = 0;
        cl::core::Credits sum_start = 0;
        for (const auto& tid : tids) {
            const auto* st = eng.get_team_state(tid);
            sum_rem += st->remaining_purse;
            sum_start += st->starting_purse;
            sum_spend += hist.total_spend_by_team.at(tid);
        }
        if (sum_rem + sum_spend != sum_start) ++violations;

        ++auctions_run;
    }

    std::cout << "m05_auction_engine invariant fuzz: " << auctions_run
              << " auctions, " << violations << " violations";
    if (violations > 0) {
        std::cout << " [FAIL]\n";
        return 1;
    }
    std::cout << " [OK]\n";
    return 0;
}
