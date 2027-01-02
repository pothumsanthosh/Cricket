#include "cl/ai/auction_ai.hpp"
#include "cl/core/data_loader.hpp"
#include "cl/save/save_serializer.hpp"
#include "match_test_fixtures.hpp"

#include <cstdint>
#include <iostream>
#include <map>
#include <string>
#include <vector>

#ifndef CL_PROJECT_DATA_DIR
#error "CL_PROJECT_DATA_DIR must be defined by CMake"
#endif

int main() {
    cl::save::SaveSerializer ser;
    cl::save::SaveOptions opt;
    opt.include_trajectory_samples = false;

    std::int64_t violations = 0;
    std::int64_t t20_checked = 0;
    std::int64_t so_checked = 0;
    std::int64_t auction_checked = 0;
    std::uint64_t combined_digest = 14695981039346656037ULL;

    auto compare_events = [](const std::vector<cl::match::MatchEventRecord>& a,
                             const std::vector<cl::match::MatchEventRecord>& b) {
        if (a.size() != b.size()) return false;
        for (std::size_t i = 0; i < a.size(); ++i) {
            if (a[i].sequence_index != b[i].sequence_index ||
                a[i].total_runs_added != b[i].total_runs_added ||
                a[i].post_total_runs != b[i].post_total_runs ||
                a[i].post_total_wickets != b[i].post_total_wickets ||
                a[i].post_legal_balls != b[i].post_legal_balls ||
                a[i].ball.striker_id != b[i].ball.striker_id ||
                a[i].ball.bowler_id != b[i].ball.bowler_id ||
                a[i].ball.extra_type != b[i].ball.extra_type ||
                a[i].ball.dismissal_type != b[i].ball.dismissal_type ||
                a[i].ball.contact_quality != b[i].ball.contact_quality ||
                a[i].ball.timing_delta_ms != b[i].ball.timing_delta_ms ||
                a[i].ball.why_card.primary_cause_key != b[i].ball.why_card.primary_cause_key) {
                return false;
            }
        }
        return true;
    };

    // --- 50 Full T20 Match Continuous vs. Save/Load/Resume Comparisons ---
    for (std::uint64_t i = 0; i < 50; ++i) {
        cl::career::TeamManager mgr;
        cl::test_fx::register_fictional_xi_team(mgr, "TM_A", "TMA", static_cast<std::int32_t>((i % 5) - 2), 0, (i % 2) == 0);
        cl::test_fx::register_fictional_xi_team(mgr, "TM_B", "TMB", 0, static_cast<std::int32_t>((i % 5) - 2), (i % 3) == 0);

        cl::match::MatchConfig cfg;
        cfg.pitch_profile = static_cast<cl::core::PitchProfile>(i % 4);
        const std::uint64_t seed = 0xCAFEBABE00000000ULL + i * 7919ULL;

        cl::match::MatchSimEngine cont_eng;
        if (!cont_eng.initialize_match(cfg, mgr, "TM_A", "TM_B", seed) ||
            !cont_eng.perform_toss()) {
            ++violations;
            continue;
        }
        const auto cont_sc = cont_eng.simulate_match().take_value();

        cl::match::MatchSimEngine split_eng;
        if (!split_eng.initialize_match(cfg, mgr, "TM_A", "TM_B", seed) ||
            !split_eng.perform_toss()) {
            ++violations;
            continue;
        }
        const std::int32_t split_ball = static_cast<std::int32_t>(10 + (i * 11) % 140);
        for (std::int32_t b = 0; b < split_ball && split_eng.phase() != cl::match::MatchPhase::Completed; ++b) {
            if (split_eng.phase() == cl::match::MatchPhase::SuperOverSetup) {
                split_eng.start_super_over();
            } else {
                split_eng.step_ball();
            }
        }

        const auto json_res = ser.serialize_match(split_eng.export_checkpoint(), {}, opt);
        if (!json_res) { ++violations; continue; }
        const auto load_res = ser.deserialize_match(json_res.value(), opt);
        if (!load_res) { ++violations; continue; }

        cl::match::MatchSimEngine resumed;
        if (!resumed.import_checkpoint(load_res.value().data)) { ++violations; continue; }
        const auto res_sc = resumed.simulate_match().take_value();

        if (cont_eng.compute_state_digest() != resumed.compute_state_digest() ||
            cont_sc.innings_1.total_runs != res_sc.innings_1.total_runs ||
            cont_sc.innings_2.total_runs != res_sc.innings_2.total_runs ||
            cont_sc.winner_team_id != res_sc.winner_team_id ||
            cont_eng.export_checkpoint().rng_state != resumed.export_checkpoint().rng_state ||
            cont_eng.export_checkpoint().next_event_seq != resumed.export_checkpoint().next_event_seq ||
            !compare_events(cont_eng.get_event_log(), resumed.get_event_log())) {
            ++violations;
        }
        combined_digest ^= resumed.compute_state_digest();
        combined_digest *= 1099511628211ULL;
        ++t20_checked;
    }

    // --- 50 Standalone Super Over Continuous vs. Save/Load/Resume Comparisons ---
    for (std::uint64_t i = 0; i < 50; ++i) {
        cl::career::TeamManager mgr;
        cl::test_fx::register_fictional_xi_team(mgr, "TM_A", "TMA", 0, 0);
        cl::test_fx::register_fictional_xi_team(mgr, "TM_B", "TMB", 0, 0);
        cl::match::MatchConfig cfg;
        const std::uint64_t seed = 0xDEADBEEF00000000ULL + i * 3571ULL;

        cl::match::MatchSimEngine cont_eng;
        if (!cont_eng.initialize_standalone_super_over(cfg, mgr, "TM_A", "TM_B", seed) ||
            !cont_eng.start_super_over()) {
            ++violations;
            continue;
        }
        const auto cont_sc = cont_eng.simulate_match().take_value();

        cl::match::MatchSimEngine split_eng;
        if (!split_eng.initialize_standalone_super_over(cfg, mgr, "TM_A", "TM_B", seed) ||
            !split_eng.start_super_over()) {
            ++violations;
            continue;
        }
        const std::int32_t split_ball = static_cast<std::int32_t>(1 + (i % 7));
        for (std::int32_t b = 0; b < split_ball && split_eng.phase() != cl::match::MatchPhase::Completed; ++b) {
            if (split_eng.phase() == cl::match::MatchPhase::SuperOverSetup) {
                split_eng.start_super_over();
            } else {
                split_eng.step_ball();
            }
        }

        const auto json_res = ser.serialize_match(split_eng.export_checkpoint(), {}, opt);
        if (!json_res) { ++violations; continue; }
        const auto load_res = ser.deserialize_match(json_res.value(), opt);
        if (!load_res) { ++violations; continue; }

        cl::match::MatchSimEngine resumed;
        if (!resumed.import_checkpoint(load_res.value().data)) { ++violations; continue; }
        const auto res_sc = resumed.simulate_match().take_value();

        if (cont_eng.compute_state_digest() != resumed.compute_state_digest() ||
            cont_sc.winner_team_id != res_sc.winner_team_id ||
            cont_eng.export_checkpoint().rng_state != resumed.export_checkpoint().rng_state ||
            !compare_events(cont_eng.get_event_log(), resumed.get_event_log())) {
            ++violations;
        }
        combined_digest ^= resumed.compute_state_digest();
        combined_digest *= 1099511628211ULL;
        ++so_checked;
    }

    // --- 20 Mid-Auction Reload Comparisons (with m07 AI bidders continuing!) ---
    const std::string data_dir = CL_PROJECT_DATA_DIR;
    const auto base_teams = cl::core::load_teams_from_file(data_dir + "/sample/fictional_teams.json").take_value();
    const auto base_players = cl::core::load_players_from_file(
                                  data_dir + "/sample/fictional_players_sample.json", &base_teams).take_value();
    const auto rs = cl::core::load_ruleset_from_file(data_dir + "/sample/prototype1_ruleset.json").take_value();
    std::map<cl::core::PlayerId, cl::core::Player> player_map;
    for (const auto& p : base_players) player_map.insert_or_assign(p.id, p);

    std::vector<cl::core::TeamId> tids;
    std::map<cl::core::TeamId, cl::ai::BidderPersonalityProfile> profiles;
    const std::vector<cl::ai::BidderArchetype> archs = {
        cl::ai::BidderArchetype::Conservative, cl::ai::BidderArchetype::Aggressive,
        cl::ai::BidderArchetype::Analytical,   cl::ai::BidderArchetype::Balanced,
        cl::ai::BidderArchetype::Opportunistic,cl::ai::BidderArchetype::Balanced,
        cl::ai::BidderArchetype::Aggressive,   cl::ai::BidderArchetype::Conservative
    };
    for (std::size_t i = 0; i < base_teams.size(); ++i) {
        tids.push_back(base_teams[i].id);
        profiles.insert_or_assign(base_teams[i].id, cl::ai::make_personality_profile(archs[i]));
    }
    cl::ai::AuctionAIDecisionCore ai;

    for (std::uint64_t seed = 1; seed <= 20; ++seed) {
        cl::auction::AuctionConfig acfg;
        acfg.preset = rs.auction_presets.at("quick_test_preset");
        acfg.preset.starting_purse = 40000000LL;
        acfg.preset.min_squad = 2;
        acfg.preset.max_squad = 5;
        acfg.preset.max_overseas_squad = 2;
        acfg.increment_tiers = rs.increment_tiers;
        acfg.xi_rules = rs.xi_restrictions;

        // Continuous auction
        cl::career::TeamManager cmgr;
        cmgr.register_teams(base_teams);
        cmgr.register_players(base_players);
        cl::auction::AuctionEngine ceng(cmgr);
        ceng.initialize(acfg, tids);
        ceng.build_auction_pool();
        cl::core::SeededRng crng(seed * 9973ULL);
        while (ceng.phase() == cl::auction::AuctionPhase::ReadyToStart) {
            if (!ceng.start_next_lot()) break;
            cl::ai::run_ai_controlled_lot(ceng, ai, profiles, player_map, crng);
        }

        // Split auction: save after 4 lots into JSON (both TeamManager + AuctionEngine + RNG state)
        cl::career::TeamManager smgr;
        smgr.register_teams(base_teams);
        smgr.register_players(base_players);
        cl::auction::AuctionEngine seng(smgr);
        seng.initialize(acfg, tids);
        seng.build_auction_pool();
        cl::core::SeededRng srng(seed * 9973ULL);
        for (int lot = 0; lot < 4 && seng.phase() == cl::auction::AuctionPhase::ReadyToStart; ++lot) {
            if (!seng.start_next_lot()) break;
            cl::ai::run_ai_controlled_lot(seng, ai, profiles, player_map, srng);
        }

        const auto saved_career = ser.serialize_career(smgr.export_snapshot()).take_value();
        const auto saved_auc = ser.serialize_auction(seng.export_checkpoint()).take_value();
        const auto saved_rng_state = srng.state();
        const auto saved_rng_seed = srng.initial_seed();

        cl::career::TeamManager rmgr;
        if (!rmgr.import_snapshot(ser.deserialize_career(saved_career).take_value().data)) {
            ++violations; continue;
        }
        cl::auction::AuctionEngine reng(rmgr);
        if (!reng.import_checkpoint(ser.deserialize_auction(saved_auc).take_value().data)) {
            ++violations; continue;
        }
        cl::core::SeededRng rrng(saved_rng_seed);
        rrng.set_state(saved_rng_state);
        while (reng.phase() == cl::auction::AuctionPhase::ReadyToStart) {
            if (!reng.start_next_lot()) break;
            cl::ai::run_ai_controlled_lot(reng, ai, profiles, player_map, rrng);
        }

        const auto ch = ceng.get_history_report();
        const auto rh = reng.get_history_report();
        if (ch.events.size() != rh.events.size() ||
            ch.total_spend_by_team != rh.total_spend_by_team ||
            ch.unsold_player_ids != rh.unsold_player_ids ||
            ch.total_bids_accepted != rh.total_bids_accepted ||
            ch.total_bids_rejected != rh.total_bids_rejected ||
            ceng.export_checkpoint().next_event_seq != reng.export_checkpoint().next_event_seq) {
            ++violations;
        }
        ++auction_checked;
    }

    std::cout << "m08 save/load/resume determinism: "
              << t20_checked << " T20 + " << so_checked << " SO + " << auction_checked << " auctions, "
              << "digest=" << combined_digest << ", violations=" << violations;
    if (violations > 0) {
        std::cout << " [FAIL]\n";
        return 1;
    }
    std::cout << " [OK]\n";
    return 0;
}
