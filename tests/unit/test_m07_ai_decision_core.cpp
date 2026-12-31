#include "cl/ai/auction_ai.hpp"
#include "cl/core/data_loader.hpp"

#include <cstdint>
#include <iostream>
#include <map>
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

struct AiFixture {
    cl::career::TeamManager mgr;
    cl::auction::AuctionConfig cfg;
    std::vector<cl::core::TeamId> team_ids;
    std::map<cl::core::PlayerId, cl::core::Player> player_map;

    AiFixture() {
        const std::string data_dir = CL_PROJECT_DATA_DIR;
        auto teams = cl::core::load_teams_from_file(data_dir + "/sample/fictional_teams.json").take_value();
        auto players = cl::core::load_players_from_file(
                           data_dir + "/sample/fictional_players_sample.json", &teams)
                           .take_value();
        auto rs = cl::core::load_ruleset_from_file(data_dir + "/sample/prototype1_ruleset.json").take_value();

        mgr.register_teams(teams);
        mgr.register_players(players);
        for (const auto& t : teams) team_ids.push_back(t.id);
        for (const auto& p : players) player_map.insert_or_assign(p.id, p);

        cfg.preset = rs.auction_presets.at("quick_test_preset");
        cfg.increment_tiers = rs.increment_tiers;
        cfg.xi_rules = rs.xi_restrictions;
        cfg.allow_rtm = true;
        cfg.allow_accelerated_round = true;
    }
};

void test_five_personalities_and_valuation() {
    AiFixture fx;
    cl::auction::AuctionEngine eng(fx.mgr);
    EXPECT(eng.initialize(fx.cfg, fx.team_ids).is_ok());
    EXPECT(eng.build_auction_pool().is_ok());
    EXPECT(eng.start_next_lot().is_ok());

    const auto snap = eng.get_public_snapshot();
    cl::ai::AuctionAIContext ctx;
    ctx.snapshot = &snap;
    ctx.config = &fx.cfg;
    ctx.public_players = &fx.player_map;

    const auto& marquee = fx.player_map.at(snap.current_lot->player_id);
    const auto& st = snap.team_states[0];
    cl::ai::AuctionAIDecisionCore ai;

    auto p_cons = cl::ai::make_personality_profile(cl::ai::BidderArchetype::Conservative);
    auto p_agg  = cl::ai::make_personality_profile(cl::ai::BidderArchetype::Aggressive);
    auto p_ana  = cl::ai::make_personality_profile(cl::ai::BidderArchetype::Analytical);
    auto p_bal  = cl::ai::make_personality_profile(cl::ai::BidderArchetype::Balanced);
    auto p_opp  = cl::ai::make_personality_profile(cl::ai::BidderArchetype::Opportunistic);

    // Default noise_fraction invariants before zeroing for deterministic valuation checks.
    EXPECT(p_ana.noise_fraction < p_cons.noise_fraction);
    EXPECT(p_cons.noise_fraction < p_bal.noise_fraction);
    EXPECT(p_bal.noise_fraction == p_opp.noise_fraction);
    EXPECT(p_opp.noise_fraction < p_agg.noise_fraction);

    // Zero noise for exact monotonic personality verification
    p_cons.noise_fraction = 0.0;
    p_agg.noise_fraction = 0.0;
    p_ana.noise_fraction = 0.0;
    p_bal.noise_fraction = 0.0;
    p_opp.noise_fraction = 0.0;

    const auto v_cons = ai.evaluate_player(ctx, st, marquee, p_cons);
    const auto v_agg  = ai.evaluate_player(ctx, st, marquee, p_agg);
    const auto v_ana  = ai.evaluate_player(ctx, st, marquee, p_ana);
    const auto v_bal  = ai.evaluate_player(ctx, st, marquee, p_bal);
    const auto v_opp  = ai.evaluate_player(ctx, st, marquee, p_opp);

    EXPECT(v_cons.personality_ceiling < v_bal.personality_ceiling);
    EXPECT(v_bal.personality_ceiling < v_agg.personality_ceiling);
    EXPECT(v_cons.budget_capped_ceiling <= v_agg.budget_capped_ceiling);
    EXPECT(v_opp.skill_score > 70.0);

    // Objective skill score is identical across all personalities for the same player.
    EXPECT(v_ana.skill_score == v_bal.skill_score);
    EXPECT(v_cons.skill_score == v_agg.skill_score);
    EXPECT(v_opp.skill_score == v_bal.skill_score);

    // Identical profiles must produce strictly identical intrinsic valuations.
    const auto v_bal_repeat = ai.evaluate_player(ctx, st, marquee, p_bal);
    EXPECT(v_bal_repeat.intrinsic_value == v_bal.intrinsic_value);
    EXPECT(v_bal_repeat.personality_ceiling == v_bal.personality_ceiling);

    // Configured parameter invariants reflecting each distinct personality strategy.
    EXPECT(p_cons.base_value_multiplier < p_opp.base_value_multiplier);
    EXPECT(p_opp.base_value_multiplier < p_bal.base_value_multiplier);
    EXPECT(p_bal.base_value_multiplier == p_ana.base_value_multiplier);
    EXPECT(p_ana.base_value_multiplier < p_agg.base_value_multiplier);
    EXPECT(p_cons.purse_preservation_ratio > p_opp.purse_preservation_ratio);
    EXPECT(p_opp.purse_preservation_ratio > p_ana.purse_preservation_ratio);
    EXPECT(p_ana.purse_preservation_ratio > p_bal.purse_preservation_ratio);
    EXPECT(p_bal.purse_preservation_ratio > p_agg.purse_preservation_ratio);
    EXPECT(p_cons.max_single_player_purse_share < p_opp.max_single_player_purse_share);
    EXPECT(p_opp.max_single_player_purse_share < p_ana.max_single_player_purse_share);
    EXPECT(p_ana.max_single_player_purse_share < p_bal.max_single_player_purse_share);
    EXPECT(p_bal.max_single_player_purse_share < p_agg.max_single_player_purse_share);

    // Marquee player (PL_0001, age 27): Analytical intentionally discounts star hype vs Balanced,
    // while Aggressive pays the highest marquee premium and Conservative the lowest.
    EXPECT(v_cons.intrinsic_value < v_ana.intrinsic_value);
    EXPECT(v_ana.intrinsic_value < v_bal.intrinsic_value);
    EXPECT(v_bal.intrinsic_value < v_agg.intrinsic_value);

    // Need urgency weight: Analytical & Aggressive boost missing-role demand more than Balanced & Conservative.
    EXPECT(v_agg.role_need_multiplier > v_ana.role_need_multiplier);
    EXPECT(v_ana.role_need_multiplier > v_bal.role_need_multiplier);
    EXPECT(v_bal.role_need_multiplier > v_cons.role_need_multiplier);
    EXPECT(v_cons.role_need_multiplier > v_opp.role_need_multiplier);

    // Uncapped youth prospect (PL_0004, age 20): no marquee star premium; Opportunistic & Analytical
    // value youth upside above Balanced and Aggressive.
    const auto& prospect = fx.player_map.at("PL_0004");
    const auto yp_cons = ai.evaluate_player(ctx, st, prospect, p_cons);
    const auto yp_agg  = ai.evaluate_player(ctx, st, prospect, p_agg);
    const auto yp_ana  = ai.evaluate_player(ctx, st, prospect, p_ana);
    const auto yp_bal  = ai.evaluate_player(ctx, st, prospect, p_bal);
    const auto yp_opp  = ai.evaluate_player(ctx, st, prospect, p_opp);
    EXPECT(yp_opp.age_potential_factor > yp_ana.age_potential_factor);
    EXPECT(yp_ana.age_potential_factor > yp_cons.age_potential_factor);
    EXPECT(yp_cons.age_potential_factor > yp_bal.age_potential_factor);
    EXPECT(yp_bal.age_potential_factor > yp_agg.age_potential_factor);
    EXPECT(yp_ana.intrinsic_value > yp_bal.intrinsic_value);

    // Form & stats impact test across all 5 personalities (matches configured form_weight ordering).
    std::map<cl::core::PlayerId, cl::core::PlayerDynamicState> dyn;
    dyn[marquee.id] = {marquee.id, 12.0f, 0.0f, 60.0f, 60.0f, ""};
    std::map<cl::core::PlayerId, cl::ai::PlayerPerformanceStats> stats;
    stats[marquee.id] = {15, 42.5, 148.0, 0, 0.0};

    cl::ai::AuctionAIContext rich_ctx = ctx;
    rich_ctx.dynamic_states = &dyn;
    rich_ctx.stats = &stats;
    const auto vf_cons = ai.evaluate_player(rich_ctx, st, marquee, p_cons);
    const auto vf_agg  = ai.evaluate_player(rich_ctx, st, marquee, p_agg);
    const auto vf_ana  = ai.evaluate_player(rich_ctx, st, marquee, p_ana);
    const auto vf_bal  = ai.evaluate_player(rich_ctx, st, marquee, p_bal);
    const auto vf_opp  = ai.evaluate_player(rich_ctx, st, marquee, p_opp);
    EXPECT(vf_ana.form_factor > 1.0);
    EXPECT(vf_ana.stats_factor > 1.0);
    EXPECT(vf_ana.intrinsic_value > v_ana.intrinsic_value);
    EXPECT(vf_opp.form_factor > vf_agg.form_factor);
    EXPECT(vf_agg.form_factor > vf_ana.form_factor);
    EXPECT(vf_ana.form_factor > vf_bal.form_factor);
    EXPECT(vf_bal.form_factor > vf_cons.form_factor);

    // Opportunistic bargain jump-in check: when req is deeply discounted below intrinsic_value
    // (<= 0.82 * intrinsic_value) and safely affordable, Opportunistic bids even when its
    // personality_ceiling (scaled by base_value_multiplier=0.90) sits below req.
    auto bargain_snap = snap;
    auto b_prof_opp = cl::ai::make_personality_profile(cl::ai::BidderArchetype::Opportunistic);
    auto b_prof_cons = cl::ai::make_personality_profile(cl::ai::BidderArchetype::Conservative);
    b_prof_opp.noise_fraction = 0.0;
    b_prof_cons.noise_fraction = 0.0;
    b_prof_opp.need_urgency_weight = 1.0;
    bargain_snap.team_states[0].role_fill_counts[marquee.primary_role] = 4; // surplus role -> low ceiling
    const auto eval_surplus_opp = ai.evaluate_player(
        cl::ai::AuctionAIContext{&bargain_snap, &fx.cfg, &fx.player_map, nullptr, nullptr, {}},
        bargain_snap.team_states[0], marquee, b_prof_opp);
    const auto eval_surplus_cons = ai.evaluate_player(
        cl::ai::AuctionAIContext{&bargain_snap, &fx.cfg, &fx.player_map, nullptr, nullptr, {}},
        bargain_snap.team_states[0], marquee, b_prof_cons);
    // Pick a bid strictly above both budget_capped_ceilings yet <= 82% of Opportunistic intrinsic_value
    const cl::core::Credits bargain_bid =
        static_cast<cl::core::Credits>(static_cast<double>(eval_surplus_opp.intrinsic_value) * 0.80);
    bargain_snap.required_next_bid = bargain_bid;
    cl::ai::AuctionAIContext bargain_ctx{&bargain_snap, &fx.cfg, &fx.player_map, nullptr, nullptr, {}};
    cl::core::SeededRng brng1(1234ULL), brng2(1234ULL);
    if (bargain_bid > eval_surplus_opp.budget_capped_ceiling &&
        bargain_bid <= bargain_snap.team_max_safe_bids.at(bargain_snap.team_states[0].team_id)) {
        const auto dec_opp = ai.decide_action(bargain_ctx, bargain_snap.team_states[0].team_id, b_prof_opp, brng1);
        const auto dec_cons = ai.decide_action(bargain_ctx, bargain_snap.team_states[0].team_id, b_prof_cons, brng2);
        EXPECT(dec_opp.action == cl::ai::AuctionAIActionType::Bid);
        EXPECT(dec_opp.bid_amount == bargain_bid);
        EXPECT(eval_surplus_cons.budget_capped_ceiling < bargain_bid);
        EXPECT(dec_cons.action == cl::ai::AuctionAIActionType::Pass);
    } else {
        EXPECT(false); // Test setup failed to construct a valid bargain gap
    }

    // Core personality mapping helper
    EXPECT(cl::ai::default_archetype_from_core(cl::core::AIPersonality::Planner) ==
           cl::ai::BidderArchetype::Balanced);
    EXPECT(cl::ai::default_archetype_from_core(cl::core::AIPersonality::StarHunter) ==
           cl::ai::BidderArchetype::Aggressive);
    EXPECT(cl::ai::default_archetype_from_core(cl::core::AIPersonality::ValueAnalyst) ==
           cl::ai::BidderArchetype::Analytical);
    EXPECT(cl::ai::default_archetype_from_core(cl::core::AIPersonality::YouthBuilder) ==
           cl::ai::BidderArchetype::Conservative);
    EXPECT(cl::ai::default_archetype_from_core(cl::core::AIPersonality::Rival) ==
           cl::ai::BidderArchetype::Opportunistic);
}

void test_caps_affordability_and_invalid_snapshots() {
    AiFixture fx;
    cl::auction::AuctionEngine eng(fx.mgr);
    EXPECT(eng.initialize(fx.cfg, fx.team_ids).is_ok());
    EXPECT(eng.build_auction_pool().is_ok());
    EXPECT(eng.start_next_lot().is_ok());

    cl::ai::AuctionAIDecisionCore ai;
    cl::core::SeededRng rng(42ULL);
    const auto profile = cl::ai::make_personality_profile(cl::ai::BidderArchetype::Aggressive);

    // Null / incomplete context must safely return invalid_context + Pass (never crash)
    cl::ai::AuctionAIContext empty_ctx;
    const auto bad_dec = ai.decide_action(empty_ctx, "TM_AURELIA", profile, rng);
    EXPECT(!bad_dec.is_valid_context && bad_dec.action == cl::ai::AuctionAIActionType::Pass);

    auto snap = eng.get_public_snapshot();
    cl::ai::AuctionAIContext ctx{&snap, &fx.cfg, &fx.player_map, nullptr, nullptr, {}};

    // Unknown team safely rejected
    const auto ghost_dec = ai.decide_action(ctx, "TM_GHOST", profile, rng);
    EXPECT(!ghost_dec.is_valid_context && ghost_dec.action == cl::ai::AuctionAIActionType::Pass);

    // Force squad-full cap on synthetic read-only snapshot
    auto full_snap = snap;
    full_snap.team_states[0].squad_player_ids.assign(
        static_cast<std::size_t>(fx.cfg.preset.max_squad), "PL_0001");
    cl::ai::AuctionAIContext full_ctx{&full_snap, &fx.cfg, &fx.player_map, nullptr, nullptr, {}};
    const auto full_dec = ai.decide_action(full_ctx, "TM_AURELIA", profile, rng);
    EXPECT(full_dec.action == cl::ai::AuctionAIActionType::Pass);
    EXPECT(full_dec.exit_reason.reason_code == cl::core::AIExitReasonCode::SquadFull);

    // Force overseas cap on an overseas lot snapshot
    auto os_snap = snap;
    os_snap.current_lot->player_id = "PL_0002"; // overseas
    os_snap.team_states[0].overseas_count = fx.cfg.preset.max_overseas_squad;
    cl::ai::AuctionAIContext os_ctx{&os_snap, &fx.cfg, &fx.player_map, nullptr, nullptr, {}};
    const auto os_dec = ai.decide_action(os_ctx, "TM_AURELIA", profile, rng);
    EXPECT(os_dec.action == cl::ai::AuctionAIActionType::Pass);
    EXPECT(os_dec.exit_reason.reason_code == cl::core::AIExitReasonCode::OverseasLimit);

    // Force affordability / reserve limit
    auto broke_snap = snap;
    broke_snap.required_next_bid = 5000000LL;
    broke_snap.team_max_safe_bids["TM_AURELIA"] = 2000000LL;
    cl::ai::AuctionAIContext broke_ctx{&broke_snap, &fx.cfg, &fx.player_map, nullptr, nullptr, {}};
    const auto broke_dec = ai.decide_action(broke_ctx, "TM_AURELIA", profile, rng);
    EXPECT(broke_dec.action == cl::ai::AuctionAIActionType::Pass);
    EXPECT(broke_dec.exit_reason.reason_code == cl::core::AIExitReasonCode::InsufficientReserve);

    // Already highest bidder must Pass
    auto lead_snap = snap;
    lead_snap.current_high_bidder_id = "TM_AURELIA";
    cl::ai::AuctionAIContext lead_ctx{&lead_snap, &fx.cfg, &fx.player_map, nullptr, nullptr, {}};
    const auto lead_dec = ai.decide_action(lead_ctx, "TM_AURELIA", profile, rng);
    EXPECT(lead_dec.action == cl::ai::AuctionAIActionType::Pass);
}

void test_determinism_and_zero_peeking_fairness() {
    auto run_lot = [](std::uint64_t seed) {
        AiFixture fx;
        cl::auction::AuctionEngine eng(fx.mgr);
        eng.initialize(fx.cfg, fx.team_ids);
        eng.build_auction_pool();
        eng.start_next_lot();

        std::map<cl::core::TeamId, cl::ai::BidderPersonalityProfile> profiles;
        profiles["TM_AURELIA"]   = cl::ai::make_personality_profile(cl::ai::BidderArchetype::Balanced);
        profiles["TM_COASTLINE"] = cl::ai::make_personality_profile(cl::ai::BidderArchetype::Analytical);
        profiles["TM_SOLARIS"]   = cl::ai::make_personality_profile(cl::ai::BidderArchetype::Aggressive);
        profiles["TM_VANGUARD"]  = cl::ai::make_personality_profile(cl::ai::BidderArchetype::Opportunistic);
        profiles["TM_DUSTSTORM"] = cl::ai::make_personality_profile(cl::ai::BidderArchetype::Conservative);

        cl::ai::AuctionAIDecisionCore ai;
        cl::core::SeededRng rng(seed);
        cl::ai::run_ai_controlled_lot(eng, ai, profiles, fx.player_map, rng);
        const auto& lot = eng.lots()[0];
        return std::tuple<cl::core::TeamId, cl::core::Credits, std::size_t, std::size_t>{
            lot.winning_team_id, lot.final_price, lot.bid_history.size(), lot.ai_exit_reasons.size()
        };
    };

    const auto r1 = run_lot(20261231ULL);
    const auto r2 = run_lot(20261231ULL);
    EXPECT(r1 == r2);
    EXPECT(std::get<2>(r1) > 0); // bids actually placed
    EXPECT(std::get<3>(r1) > 0); // explainable AI exit reasons recorded

    // Information-access fairness: AuctionPublicSnapshot has zero private fields, and running
    // with identical snapshot + seed always matches regardless of external human state.
    AiFixture fx;
    cl::auction::AuctionEngine eng(fx.mgr);
    eng.initialize(fx.cfg, fx.team_ids);
    eng.build_auction_pool();
    eng.start_next_lot();
    const auto snap = eng.get_public_snapshot();
    cl::ai::AuctionAIContext ctx{&snap, &fx.cfg, &fx.player_map, nullptr, nullptr, {}};
    cl::ai::AuctionAIDecisionCore ai;
    auto prof = cl::ai::make_personality_profile(cl::ai::BidderArchetype::Analytical);
    cl::core::SeededRng r_a(999ULL), r_b(999ULL);
    const auto d_a = ai.decide_action(ctx, "TM_COASTLINE", prof, r_a);
    const auto d_b = ai.decide_action(ctx, "TM_COASTLINE", prof, r_b);
    EXPECT(d_a.action == d_b.action && d_a.bid_amount == d_b.bid_amount);
    EXPECT(d_a.valuation.budget_capped_ceiling == d_b.valuation.budget_capped_ceiling);
}

void test_role_need_and_scarcity_priority() {
    AiFixture fx;
    cl::auction::AuctionEngine eng(fx.mgr);
    EXPECT(eng.initialize(fx.cfg, fx.team_ids).is_ok());
    EXPECT(eng.build_auction_pool().is_ok());
    EXPECT(eng.start_next_lot().is_ok());

    const auto snap = eng.get_public_snapshot();
    const auto& wk_player = fx.player_map.at("PL_0005"); // Wicketkeeper
    auto prof = cl::ai::make_personality_profile(cl::ai::BidderArchetype::Balanced);
    prof.noise_fraction = 0.0;
    cl::ai::AuctionAIDecisionCore ai;

    // Team missing WK vs team already holding 3 WKs
    auto st_need = snap.team_states[0];
    auto st_full = snap.team_states[0];
    st_full.role_fill_counts[cl::core::PrimaryRole::Wicketkeeper] = 3;

    cl::ai::AuctionAIContext ctx{&snap, &fx.cfg, &fx.player_map, nullptr, nullptr, {}};
    const auto v_need = ai.evaluate_player(ctx, st_need, wk_player, prof);
    const auto v_full = ai.evaluate_player(ctx, st_full, wk_player, prof);
    EXPECT(v_need.role_need_multiplier > v_full.role_need_multiplier);
    EXPECT(v_need.personality_ceiling > v_full.personality_ceiling);

    // Scarcity boost when 0 other players of same role remain in pool
    auto scarce_snap = snap;
    scarce_snap.remaining_pool_ids.clear();
    cl::ai::AuctionAIContext scarce_ctx{&scarce_snap, &fx.cfg, &fx.player_map, nullptr, nullptr, {}};
    const auto v_scarce = ai.evaluate_player(scarce_ctx, st_need, wk_player, prof);
    EXPECT(v_scarce.scarcity_multiplier > v_need.scarcity_multiplier);
}

} // namespace

int main() {
    test_five_personalities_and_valuation();
    test_caps_affordability_and_invalid_snapshots();
    test_determinism_and_zero_peeking_fairness();
    test_role_need_and_scarcity_priority();

    std::cout << "m07_ai_decision_core unit tests: " << (g_checks - g_failures)
              << "/" << g_checks << " checks passed";
    if (g_failures > 0) {
        std::cout << " (" << g_failures << " FAILED)\n";
        return 1;
    }
    std::cout << " [OK]\n";
    return 0;
}
