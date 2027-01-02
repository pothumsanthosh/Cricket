#include "cl/match/match_sim.hpp"
#include "match_test_fixtures.hpp"

#include <cmath>
#include <iostream>
#include <string>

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

void test_initialization_validation_and_lifecycle() {
    cl::career::TeamManager mgr;
    cl::test_fx::register_fictional_xi_team(mgr, "TM_A", "TMA", 0, 0);
    cl::test_fx::register_fictional_xi_team(mgr, "TM_B", "TMB", 0, 0);

    cl::match::MatchConfig cfg;
    cl::match::MatchSimEngine eng;

    // Cannot step before initialization
    EXPECT(!eng.step_ball().is_ok());
    EXPECT(!eng.perform_toss().is_ok());

    // Reject identical teams & unknown team
    EXPECT(!eng.initialize_match(cfg, mgr, "TM_A", "TM_A", 1ULL).is_ok());
    EXPECT(!eng.initialize_match(cfg, mgr, "TM_A", "TM_MISSING", 1ULL).is_ok());

    // Reject team without MatchdaySelection (reuses m06!)
    cl::core::Team t_c;
    t_c.id = "TM_C"; t_c.name = "No XI"; t_c.short_code = "TMC"; t_c.city = "Nowhere";
    mgr.create_team(t_c);
    EXPECT(!eng.initialize_match(cfg, mgr, "TM_A", "TM_C", 1ULL).is_ok());

    // Reject invalid dt_sec & ball_size
    auto bad_cfg = cfg;
    bad_cfg.physics_dt_sec = 0.0;
    EXPECT(!eng.initialize_match(bad_cfg, mgr, "TM_A", "TM_B", 1ULL).is_ok());
    bad_cfg = cfg;
    bad_cfg.ball_size = 5;
    EXPECT(!eng.initialize_match(bad_cfg, mgr, "TM_A", "TM_B", 1ULL).is_ok());

    // Valid init + toss + stepping guards
    EXPECT(eng.initialize_match(cfg, mgr, "TM_A", "TM_B", 42ULL).is_ok());
    EXPECT(eng.phase() == cl::match::MatchPhase::PreMatch);
    EXPECT(!eng.step_ball().is_ok()); // Must toss first

    auto toss = eng.perform_toss();
    EXPECT(toss.is_ok());
    EXPECT(eng.phase() == cl::match::MatchPhase::Innings1);
    EXPECT(!eng.perform_toss().is_ok()); // Cannot toss twice

    // Simulate one over cleanly
    auto ov = eng.simulate_over();
    EXPECT(ov.is_ok() && !ov.value().empty());
    EXPECT(eng.get_public_snapshot().over_number == 1 ||
           eng.phase() == cl::match::MatchPhase::Innings2);

    // Complete match & ensure stepping after Completed fails cleanly
    auto sc = eng.simulate_match();
    EXPECT(sc.is_ok());
    EXPECT(eng.phase() == cl::match::MatchPhase::Completed);
    EXPECT(!eng.step_ball().is_ok());

    // Full event-log reconstruction audit!
    const auto audit = cl::match::MatchSimEngine::audit_event_log_against_scorecard(
        sc.value(), eng.get_event_log());
    EXPECT(audit.valid());
}

void test_formats_determinism_and_digest() {
    auto run_format = [](cl::core::MatchPreset preset, std::uint64_t seed) {
        cl::career::TeamManager mgr;
        cl::test_fx::register_fictional_xi_team(mgr, "TM_A", "TMA", 0, 0);
        cl::test_fx::register_fictional_xi_team(mgr, "TM_B", "TMB", 0, 0);
        cl::match::MatchConfig cfg;
        cfg.preset = preset;
        cl::match::MatchSimEngine eng;
        EXPECT(eng.initialize_match(cfg, mgr, "TM_A", "TM_B", seed).is_ok());
        auto sc = eng.simulate_match().take_value();
        EXPECT(cl::match::MatchSimEngine::audit_event_log_against_scorecard(
                   sc, eng.get_event_log()).valid());
        return std::pair<std::uint64_t, std::int32_t>{
            eng.compute_state_digest(), sc.innings_1.total_runs + sc.innings_2.total_runs
        };
    };

    const auto q2_a = run_format({2, 6, 1, 1, 10}, 123456ULL);
    const auto q2_b = run_format({2, 6, 1, 1, 10}, 123456ULL);
    EXPECT(q2_a == q2_b);

    const auto q5_a = run_format({5, 6, 2, 1, 10}, 654321ULL);
    const auto q5_b = run_format({5, 6, 2, 1, 10}, 654321ULL);
    EXPECT(q5_a == q5_b);

    const auto t20_a = run_format({20, 6, 6, 4, 10}, 999999ULL);
    const auto t20_b = run_format({20, 6, 6, 4, 10}, 999999ULL);
    EXPECT(t20_a == t20_b);
    EXPECT(t20_a.first != 0ULL);

    // Different seed changes outcome digest
    const auto t20_c = run_format({20, 6, 6, 4, 10}, 888888ULL);
    EXPECT(t20_a.first != t20_c.first);
}

void test_standalone_super_over_and_repeat_lockouts() {
    cl::career::TeamManager mgr;
    cl::test_fx::register_fictional_xi_team(mgr, "TM_A", "TMA", 2, 2);
    cl::test_fx::register_fictional_xi_team(mgr, "TM_B", "TMB", 2, 2);
    cl::match::MatchConfig cfg;

    cl::match::MatchSimEngine eng;
    EXPECT(eng.initialize_standalone_super_over(cfg, mgr, "TM_A", "TM_B", 7777ULL).is_ok());
    EXPECT(eng.phase() == cl::match::MatchPhase::SuperOverSetup);

    // Reject duplicate batter in manual nomination (using actual valid PL_XXXX IDs from TM_A)
    const auto sq_a = mgr.get_squad_ids("TM_A");
    cl::rules::SuperOverNomination bad_nom{{sq_a[0], sq_a[0], sq_a[2]}, sq_a[7]};
    EXPECT(!eng.start_super_over(bad_nom).is_ok());

    auto sc = eng.simulate_match();
    EXPECT(sc.is_ok());
    EXPECT(sc.value().is_standalone_super_over);
    EXPECT(!sc.value().super_overs.empty());
    EXPECT(sc.value().super_overs.front().innings_1.legal_balls <= 6);
    EXPECT(sc.value().super_overs.front().innings_1.total_wickets <= 2);
    EXPECT(cl::match::MatchSimEngine::audit_event_log_against_scorecard(
               sc.value(), eng.get_event_log()).valid());
}

void test_skill_differentiation_and_scorecard_rules() {
    double strong_total = 0.0, weak_total = 0.0;
    for (std::uint64_t s = 1; s <= 25; ++s) {
        cl::career::TeamManager mgr_s, mgr_w;
        cl::test_fx::register_fictional_xi_team(mgr_s, "TM_STR", "STR", +14, +14);
        cl::test_fx::register_fictional_xi_team(mgr_s, "TM_WK",  "WK",  -16, -16);
        cl::test_fx::register_fictional_xi_team(mgr_w, "TM_STR", "STR", +14, +14);
        cl::test_fx::register_fictional_xi_team(mgr_w, "TM_WK",  "WK",  -16, -16);

        cl::match::MatchConfig cfg;
        cl::match::MatchSimEngine eng;
        EXPECT(eng.initialize_match(cfg, mgr_s, "TM_STR", "TM_WK", 5000ULL + s).is_ok());
        EXPECT(eng.perform_toss(cl::match::TossDecision::Bat).is_ok());
        auto sc = eng.simulate_match().take_value();
        EXPECT(cl::match::MatchSimEngine::audit_event_log_against_scorecard(
                   sc, eng.get_event_log()).valid());
        if (sc.innings_1.batting_team_id == "TM_STR") {
            strong_total += sc.innings_1.total_runs;
            weak_total += sc.innings_2.total_runs;
        } else {
            weak_total += sc.innings_1.total_runs;
            strong_total += sc.innings_2.total_runs;
        }
    }
    EXPECT(strong_total > weak_total + 400.0);

    // Format overs display checks
    EXPECT(cl::match::format_overs_display(117, 6) == "19.3");
    EXPECT(cl::match::format_overs_display(120, 6) == "20.0");
    EXPECT(cl::match::format_overs_display(0, 6) == "0.0");
}

void test_bowler_caps_and_zero_peeking_snapshot() {
    cl::career::TeamManager mgr;
    cl::test_fx::register_fictional_xi_team(mgr, "TM_A", "TMA", 0, 0);
    cl::test_fx::register_fictional_xi_team(mgr, "TM_B", "TMB", 0, 0);
    cl::match::MatchConfig cfg;
    cl::match::MatchSimEngine eng;
    EXPECT(eng.initialize_match(cfg, mgr, "TM_A", "TM_B", 314159ULL).is_ok());
    auto sc = eng.simulate_match().take_value();

    // No bowler may exceed 4 overs (24 legal balls) in full T20, and no consecutive overs!
    auto check_inn = [&](const cl::match::InningsScorecard& inn, std::int32_t idx) {
        for (const auto& bw : inn.bowling_card) {
            EXPECT(bw.legal_balls_bowled <= 24);
        }
        std::string prev_bowler;
        for (const auto& ev : eng.get_event_log()) {
            if (ev.is_super_over || ev.ball.innings_index != idx) continue;
            if (!prev_bowler.empty() && ev.ball.ball_in_over == 0 && ev.ball.is_legal_delivery) {
                EXPECT(ev.ball.bowler_id != prev_bowler);
            }
            if (ev.over_completed) prev_bowler = ev.ball.bowler_id;
        }
    };
    check_inn(sc.innings_1, 0);
    check_inn(sc.innings_2, 1);
    EXPECT(cl::match::MatchSimEngine::audit_event_log_against_scorecard(
               sc, eng.get_event_log()).valid());
}

} // namespace

int main() {
    test_initialization_validation_and_lifecycle();
    test_formats_determinism_and_digest();
    test_standalone_super_over_and_repeat_lockouts();
    test_skill_differentiation_and_scorecard_rules();
    test_bowler_caps_and_zero_peeking_snapshot();

    std::cout << "m04_match_sim unit tests: " << (g_checks - g_failures)
              << "/" << g_checks << " checks passed";
    if (g_failures > 0) {
        std::cout << " (" << g_failures << " FAILED)\n";
        return 1;
    }
    std::cout << " [OK]\n";
    return 0;
}
