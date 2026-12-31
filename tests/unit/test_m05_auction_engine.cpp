#include "cl/auction/auction_engine.hpp"
#include "cl/core/data_loader.hpp"

#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

#ifndef CL_PROJECT_DATA_DIR
#error "CL_PROJECT_DATA_DIR must be defined by CMake"
#endif

namespace {

int g_checks = 0;
int g_failures = 0;

void expect_true(bool cond, const char* expr, int line) {
    ++g_checks;
    if (!cond) {
        ++g_failures;
        std::cerr << "[FAIL] line " << line << ": " << expr << '\n';
    }
}

#define EXPECT(expr) expect_true((expr), #expr, __LINE__)

struct Fixture {
    cl::career::TeamManager mgr;
    cl::auction::AuctionConfig cfg;
    std::vector<cl::core::TeamId> team_ids;

    Fixture() {
        const std::string data_dir = CL_PROJECT_DATA_DIR;
        auto teams = cl::core::load_teams_from_file(data_dir + "/sample/fictional_teams.json").take_value();
        auto players = cl::core::load_players_from_file(
                           data_dir + "/sample/fictional_players_sample.json", &teams)
                           .take_value();
        auto rs = cl::core::load_ruleset_from_file(data_dir + "/sample/prototype1_ruleset.json").take_value();

        mgr.register_teams(teams);
        mgr.register_players(players);
        for (const auto& t : teams) team_ids.push_back(t.id);

        cfg.preset = rs.auction_presets.at("quick_test_preset");
        cfg.increment_tiers = rs.increment_tiers;
        cfg.xi_rules = rs.xi_restrictions;
        cfg.allow_rtm = true;
        cfg.allow_accelerated_round = true;
        cfg.max_retained_overseas = 1;
    }
};

void test_init_and_increments() {
    Fixture fx;
    cl::auction::AuctionEngine eng(fx.mgr);

    // Invalid: fewer than 2 teams
    EXPECT(!eng.initialize(fx.cfg, {"TM_AURELIA"}).is_ok());
    // Invalid: unknown team
    EXPECT(!eng.initialize(fx.cfg, {"TM_AURELIA", "TM_GHOST"}).is_ok());
    // Invalid: duplicate team
    EXPECT(!eng.initialize(fx.cfg, {"TM_AURELIA", "TM_AURELIA"}).is_ok());

    EXPECT(eng.initialize(fx.cfg, fx.team_ids).is_ok());
    EXPECT(eng.phase() == cl::auction::AuctionPhase::RetentionWindow);

    // Increment ladder checks: <1M -> 50k, 1-2M -> 100k, 2-5M -> 200k, >=5M -> 250k
    EXPECT(eng.calculate_bid_increment(200000) == 50000);
    EXPECT(eng.calculate_bid_increment(950000) == 50000);
    EXPECT(eng.calculate_bid_increment(1000000) == 100000);
    EXPECT(eng.calculate_bid_increment(1900000) == 100000);
    EXPECT(eng.calculate_bid_increment(2000000) == 200000);
    EXPECT(eng.calculate_bid_increment(4800000) == 200000);
    EXPECT(eng.calculate_bid_increment(5000000) == 250000);
    EXPECT(eng.calculate_bid_increment(12000000) == 250000);
}

void test_retention_and_release_rules() {
    Fixture fx;
    cl::auction::AuctionEngine eng(fx.mgr);
    EXPECT(eng.initialize(fx.cfg, fx.team_ids).is_ok());

    // PL_0001 belonged to TM_AURELIA previously (slab 1 = 10M)
    EXPECT(eng.retain_player("TM_AURELIA", "PL_0001").is_ok());
    EXPECT(eng.get_team_state("TM_AURELIA")->remaining_purse == 40000000LL);
    EXPECT(fx.mgr.find_player_team("PL_0001").value() == "TM_AURELIA");

    // Ineligible team cannot retain PL_0001
    EXPECT(!eng.retain_player("TM_SOLARIS", "PL_0001").is_ok());

    // Custom retention below slab rejected (slab 2 = 7M)
    EXPECT(!eng.retain_player("TM_AURELIA", "PL_0017", 5000000LL).is_ok());
    EXPECT(eng.get_team_state("TM_AURELIA")->remaining_purse == 40000000LL);

    // Valid custom retention above slab (8M >= 7M)
    EXPECT(eng.retain_player("TM_AURELIA", "PL_0017", 8000000LL).is_ok());
    EXPECT(eng.get_team_state("TM_AURELIA")->remaining_purse == 32000000LL);

    // 3rd retention blocked (max_retentions = 2)
    EXPECT(!eng.retain_player("TM_AURELIA", "PL_0003").is_ok());

    // Release PL_0017 -> exact 8M refunded, unassigned cleanly
    EXPECT(eng.release_player("TM_AURELIA", "PL_0017").is_ok());
    EXPECT(eng.get_team_state("TM_AURELIA")->remaining_purse == 40000000LL);
    EXPECT(!fx.mgr.find_player_team("PL_0017").has_value());

    // Double release fails cleanly
    EXPECT(!eng.release_player("TM_AURELIA", "PL_0017").is_ok());

    // Max retained overseas check (PL_0002 & PL_0010 — test with require_previous_team = false)
    fx.cfg.require_previous_team_for_retention = false;
    cl::career::TeamManager mgr2;
    const std::string data_dir = CL_PROJECT_DATA_DIR;
    auto teams = cl::core::load_teams_from_file(data_dir + "/sample/fictional_teams.json").take_value();
    auto players = cl::core::load_players_from_file(
                       data_dir + "/sample/fictional_players_sample.json", &teams)
                       .take_value();
    mgr2.register_teams(teams);
    mgr2.register_players(players);
    cl::auction::AuctionEngine eng2(mgr2);
    EXPECT(eng2.initialize(fx.cfg, fx.team_ids).is_ok());
    EXPECT(eng2.retain_player("TM_AURELIA", "PL_0002").is_ok()); // 1st OS retained
    EXPECT(!eng2.retain_player("TM_AURELIA", "PL_0010").is_ok()); // 2nd OS blocked
}

void test_bidding_safeguards_rtm_unsold_and_accelerated() {
    Fixture fx;
    cl::auction::AuctionEngine eng(fx.mgr);
    EXPECT(eng.initialize(fx.cfg, {"TM_AURELIA", "TM_SOLARIS", "TM_VANGUARD"}).is_ok());

    // Build small deterministic pool including PL_0001 (prev TM_AURELIA), PL_0002 (OS, prev TM_SOLARIS),
    // PL_0003 (Dom), PL_0004 (Dom Uncapped 200k)
    auto built = eng.build_auction_pool({"PL_0001", "PL_0002", "PL_0003", "PL_0004"});
    EXPECT(built.is_ok() && built.value() == 4);

    // Lot 0: Marquee PL_0001 (base 2M, previous TM_AURELIA)
    EXPECT(eng.start_next_lot().value() == 0);
    EXPECT(eng.calculate_required_next_bid() == 2000000LL);

    // Reject below base price
    auto low = eng.submit_bid("TM_SOLARIS", 1500000LL);
    EXPECT(!low.accepted() && low.code == cl::core::BidResultCode::BelowMinimumIncrement);

    // Accept opening bid by TM_SOLARIS at 2M
    auto b1 = eng.submit_bid("TM_SOLARIS", 2000000LL);
    EXPECT(b1.accepted() && b1.next_min_bid == 2200000LL);

    // Duplicate consecutive bid by TM_SOLARIS rejected
    auto dup = eng.submit_bid("TM_SOLARIS", 2200000LL);
    EXPECT(!dup.accepted() && dup.code == cl::core::BidResultCode::AlreadyHighestBidder);

    // Accept competing bid by TM_VANGUARD at 2.2M
    EXPECT(eng.submit_bid("TM_VANGUARD", 2200000LL).accepted());

    // Pass by TM_SOLARIS + record AI exit reason
    EXPECT(eng.pass_lot("TM_SOLARIS").is_ok());
    EXPECT(!eng.submit_bid("TM_SOLARIS", 2400000LL).accepted()); // passed team cannot re-bid
    cl::core::AIExitReason exit_r;
    exit_r.team_id = "TM_SOLARIS";
    exit_r.max_valuation = 2100000LL;
    exit_r.reason_code = cl::core::AIExitReasonCode::ValuationExceeded;
    EXPECT(eng.record_ai_exit_reason(exit_r).is_ok());

    // Close lot -> TM_AURELIA is eligible for RTM!
    auto close0 = eng.close_current_lot();
    EXPECT(close0.is_ok() && eng.phase() == cl::auction::AuctionPhase::AwaitingRtm);
    auto snap = eng.get_public_snapshot();
    EXPECT(snap.rtm_eligible_team_id.has_value() && *snap.rtm_eligible_team_id == "TM_AURELIA");

    // Wrong team cannot exercise RTM
    EXPECT(!eng.exercise_rtm("TM_SOLARIS", true).is_ok());

    // TM_AURELIA accepts RTM -> wins PL_0001 at 2.2M, RTM cards decremented to 0
    EXPECT(eng.exercise_rtm("TM_AURELIA", true).is_ok());
    EXPECT(fx.mgr.find_player_team("PL_0001").value() == "TM_AURELIA");
    EXPECT(eng.get_team_state("TM_AURELIA")->remaining_purse == 47800000LL);
    EXPECT(eng.get_team_state("TM_AURELIA")->rtm_cards_remaining == 0);
    EXPECT(eng.lots()[0].status == cl::core::AuctionLotStatus::RtmMatched);

    // Lot 1: Marquee PL_0002 -> goes UNSOLD (no bids)
    EXPECT(eng.start_next_lot().value() == 1);
    EXPECT(eng.close_current_lot().value() == cl::core::AuctionLotStatus::Unsold);

    // Lot 2: Capped PL_0003 -> Sold to TM_VANGUARD
    EXPECT(eng.start_next_lot().value() == 2);
    EXPECT(eng.submit_bid("TM_VANGUARD", 1000000LL).accepted());
    EXPECT(eng.close_current_lot().value() == cl::core::AuctionLotStatus::Sold);

    // Lot 3: Uncapped PL_0004 -> test Max Safe Bid safeguard!
    EXPECT(eng.start_next_lot().value() == 3);
    const cl::core::Credits max_safe = eng.calculate_max_safe_bid("TM_SOLARIS");
    // TM_SOLARIS has 50M, min_squad=12, squad=0 -> must reserve 11 * 200k = 2.2M -> max_safe = 47.8M
    EXPECT(max_safe == 47800000LL);
    auto over_safe = eng.submit_bid("TM_SOLARIS", max_safe + 200000LL);
    EXPECT(!over_safe.accepted() && over_safe.code == cl::core::BidResultCode::InsufficientSquadReserve);
    // Purse completely untouched after rejected bid!
    EXPECT(eng.get_team_state("TM_SOLARIS")->remaining_purse == 50000000LL);
    EXPECT(eng.close_current_lot().value() == cl::core::AuctionLotStatus::Unsold);

    // Primary sets done -> AcceleratedNomination with 2 unsold players (PL_0002, PL_0004)
    EXPECT(eng.phase() == cl::auction::AuctionPhase::AcceleratedNomination);
    // Reject nominating already-sold player
    EXPECT(!eng.start_accelerated_round({"PL_0001"}).is_ok());
    // Nominate unsold PL_0002 and sell in accelerated round
    EXPECT(eng.start_accelerated_round({"PL_0002"}).value() == 1);
    EXPECT(eng.start_next_lot().value() == 4);
    EXPECT(eng.submit_bid("TM_SOLARIS", 2000000LL).accepted());
    EXPECT(eng.close_current_lot().value() == cl::core::AuctionLotStatus::Sold);
    EXPECT(eng.phase() == cl::auction::AuctionPhase::Complete);

    auto hist = eng.get_history_report();
    EXPECT(hist.total_bids_accepted == 4);
    EXPECT(hist.total_bids_rejected == 4);
    EXPECT(hist.unsold_player_ids.size() == 1 && hist.unsold_player_ids[0] == "PL_0004");
    EXPECT(hist.highest_sale.has_value() && hist.highest_sale->final_price == 2200000LL);
    EXPECT(hist.total_spend_by_team.at("TM_AURELIA") == 2200000LL);
    EXPECT(hist.total_spend_by_team.at("TM_SOLARIS") == 2000000LL);
    EXPECT(hist.total_spend_by_team.at("TM_VANGUARD") == 1000000LL);
}

void test_overseas_and_squad_full_caps() {
    Fixture fx;
    fx.cfg.preset.min_squad = 1;
    fx.cfg.preset.max_squad = 2;
    fx.cfg.preset.max_overseas_squad = 1;
    fx.cfg.allow_rtm = false;
    cl::auction::AuctionEngine eng(fx.mgr);
    EXPECT(eng.initialize(fx.cfg, {"TM_AURELIA", "TM_SOLARIS"}).is_ok());
    // Deterministic sort order: Marquee (PL_0001 Dom 2M, PL_0002 OS 2M) -> Batters (PL_0003 Dom 1M) -> WK (PL_0006 OS 1M)
    EXPECT(eng.build_auction_pool({"PL_0002", "PL_0006", "PL_0001", "PL_0003"}).value() == 4);
    EXPECT(eng.lots()[0].player_id == "PL_0001");
    EXPECT(eng.lots()[1].player_id == "PL_0002");
    EXPECT(eng.lots()[2].player_id == "PL_0003");
    EXPECT(eng.lots()[3].player_id == "PL_0006");

    // Lot 0: PL_0001 (Dom) -> TM_SOLARIS wins
    EXPECT(eng.start_next_lot().value() == 0);
    EXPECT(eng.submit_bid("TM_SOLARIS", 2000000LL).accepted());
    EXPECT(eng.close_current_lot().value() == cl::core::AuctionLotStatus::Sold);

    // Lot 1: PL_0002 (1st OS) -> TM_AURELIA wins (1/2 squad, 1/1 overseas)
    EXPECT(eng.start_next_lot().value() == 1);
    EXPECT(eng.submit_bid("TM_AURELIA", 2000000LL).accepted());
    EXPECT(eng.close_current_lot().value() == cl::core::AuctionLotStatus::Sold);

    // Lot 2: PL_0003 (Dom) -> TM_SOLARIS wins (2/2 squad -> FULL)
    EXPECT(eng.start_next_lot().value() == 2);
    EXPECT(eng.submit_bid("TM_SOLARIS", 1000000LL).accepted());
    EXPECT(eng.close_current_lot().value() == cl::core::AuctionLotStatus::Sold);

    // Lot 3: PL_0006 (OS) -> TM_AURELIA blocked by OverseasCapReached; TM_SOLARIS blocked by SquadFull!
    EXPECT(eng.start_next_lot().value() == 3);
    auto os_block = eng.submit_bid("TM_AURELIA", 1000000LL);
    EXPECT(!os_block.accepted() && os_block.code == cl::core::BidResultCode::OverseasCapReached);
    auto full_block = eng.submit_bid("TM_SOLARIS", 1000000LL);
    EXPECT(!full_block.accepted() && full_block.code == cl::core::BidResultCode::SquadFull);
    EXPECT(eng.close_current_lot().value() == cl::core::AuctionLotStatus::Unsold);
}

void test_rtm_decline_and_determinism() {
    auto run_once = []() {
        Fixture fx;
        cl::auction::AuctionEngine eng(fx.mgr);
        eng.initialize(fx.cfg, {"TM_AURELIA", "TM_SOLARIS"});
        eng.build_auction_pool({"PL_0001", "PL_0003"});
        eng.start_next_lot();
        eng.submit_bid("TM_SOLARIS", 2000000LL);
        eng.close_current_lot();
        eng.exercise_rtm("TM_AURELIA", false); // Decline RTM -> TM_SOLARIS keeps PL_0001
        return std::pair<std::string, cl::core::Credits>{
            fx.mgr.find_player_team("PL_0001").value_or(""),
            eng.get_team_state("TM_SOLARIS")->remaining_purse
        };
    };

    const auto r1 = run_once();
    const auto r2 = run_once();
    EXPECT(r1.first == "TM_SOLARIS" && r1.second == 48000000LL);
    EXPECT(r1 == r2);
}

} // namespace

int main() {
    test_init_and_increments();
    test_retention_and_release_rules();
    test_bidding_safeguards_rtm_unsold_and_accelerated();
    test_overseas_and_squad_full_caps();
    test_rtm_decline_and_determinism();

    std::cout << "m05_auction_engine unit tests: " << (g_checks - g_failures)
              << "/" << g_checks << " checks passed";
    if (g_failures > 0) {
        std::cout << " (" << g_failures << " FAILED)\n";
        return 1;
    }
    std::cout << " [OK]\n";
    return 0;
}
