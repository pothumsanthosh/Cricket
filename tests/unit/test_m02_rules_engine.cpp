#include "cl/core/data_loader.hpp"
#include "cl/rules/rules_engine.hpp"

#include <cmath>
#include <iostream>
#include <set>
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

bool approx(double a, double b, double eps = 1e-6) {
    return std::fabs(a - b) <= eps;
}

#define EXPECT(expr) expect_true((expr), #expr, __LINE__)

cl::core::MatchPreset t20_preset() {
    return cl::core::MatchPreset{20, 6, 6, 4, 10};
}

cl::core::MatchPreset super_over_preset() {
    return cl::core::MatchPreset{1, 6, 1, 1, 2};
}

void test_metadata_and_invalid_inputs() {
    const std::string data_dir = CL_PROJECT_DATA_DIR;
    auto rs = cl::core::load_ruleset_from_file(data_dir + "/sample/prototype1_ruleset.json").take_value();
    auto meta = cl::rules::RulesEngine::validate_metadata(rs);
    EXPECT(meta.is_ok());
    EXPECT(meta.value().mcc_edition == "2026");
    EXPECT(meta.value().ball_size == 1);

    auto bad_rs = rs;
    bad_rs.ball_size = 4;
    EXPECT(!cl::rules::RulesEngine::validate_metadata(bad_rs).is_ok());
    bad_rs.ball_size = 2; // Women's parity ball size
    EXPECT(cl::rules::RulesEngine::validate_metadata(bad_rs).is_ok());
    bad_rs.ball_size = 3; // Junior ball size
    EXPECT(cl::rules::RulesEngine::validate_metadata(bad_rs).is_ok());
    bad_rs.mcc_edition.clear();
    EXPECT(!cl::rules::RulesEngine::validate_metadata(bad_rs).is_ok());

    const auto preset = t20_preset();
    cl::rules::InningsBallState st;
    st.ball_in_over = 6; // out of range [0..5]
    EXPECT(!cl::rules::RulesEngine::evaluate_delivery(st, {}, preset).is_ok());

    st.ball_in_over = 0;
    cl::rules::DeliveryRuleInput bad_in;
    bad_in.runs_off_bat = -1;
    EXPECT(!cl::rules::RulesEngine::evaluate_delivery(st, bad_in, preset).is_ok());

    bad_in = {};
    bad_in.extra_type = cl::core::ExtraType::Wide;
    bad_in.runs_off_bat = 2; // impossible on wide
    EXPECT(!cl::rules::RulesEngine::evaluate_delivery(st, bad_in, preset).is_ok());

    bad_in = {};
    bad_in.extra_type = cl::core::ExtraType::None;
    bad_in.extra_runs = 1; // invalid on normal delivery
    EXPECT(!cl::rules::RulesEngine::evaluate_delivery(st, bad_in, preset).is_ok());

    bad_in = {};
    bad_in.is_boundary_4 = true;
    bad_in.is_boundary_6 = true;
    bad_in.runs_off_bat = 6;
    EXPECT(!cl::rules::RulesEngine::evaluate_delivery(st, bad_in, preset).is_ok());

    bad_in = {};
    bad_in.extra_type = cl::core::ExtraType::Bye;
    bad_in.is_boundary_6 = true;
    EXPECT(!cl::rules::RulesEngine::evaluate_delivery(st, bad_in, preset).is_ok());

    bad_in = {};
    bad_in.dismissal = cl::core::DismissalType::Bowled;
    bad_in.dismissed_non_striker = true;
    EXPECT(!cl::rules::RulesEngine::evaluate_delivery(st, bad_in, preset).is_ok());

    auto bad_preset = preset;
    bad_preset.balls_per_over = 0;
    EXPECT(!cl::rules::RulesEngine::evaluate_delivery(st, {}, bad_preset).is_ok());
}

void test_extras_overthrow_and_free_hit_chains() {
    const auto preset = t20_preset();
    cl::rules::InningsBallState st;

    // Wide + 4 running/boundary byes = 5 extras, illegal delivery.
    cl::rules::DeliveryRuleInput wide_in;
    wide_in.extra_type = cl::core::ExtraType::Wide;
    wide_in.extra_runs = 4;
    auto wide_r = cl::rules::RulesEngine::evaluate_delivery(st, wide_in, preset).take_value();
    EXPECT(!wide_r.is_legal_delivery);
    EXPECT(!wide_r.credits_batter_runs);
    EXPECT(wide_r.runs_added_to_batter == 0);
    EXPECT(wide_r.penalty_runs_added == 1);
    EXPECT(wide_r.runs_added_to_extras == 5);
    EXPECT(wide_r.total_runs_added == 5);
    EXPECT(!wide_r.next_ball_is_free_hit);
    EXPECT(!wide_r.over_completed);

    // No-ball with boundary 4 off bat -> triggers free hit.
    cl::rules::DeliveryRuleInput nb_in;
    nb_in.extra_type = cl::core::ExtraType::NoBall;
    nb_in.runs_off_bat = 4;
    nb_in.is_boundary_4 = true;
    auto nb_r = cl::rules::RulesEngine::evaluate_delivery(st, nb_in, preset).take_value();
    EXPECT(!nb_r.is_legal_delivery);
    EXPECT(nb_r.credits_batter_runs);
    EXPECT(nb_r.runs_added_to_batter == 4);
    EXPECT(nb_r.runs_added_to_extras == 1);
    EXPECT(nb_r.total_runs_added == 5);
    EXPECT(nb_r.next_ball_is_free_hit);

    // Wide during active free hit carries free hit forward.
    cl::rules::InningsBallState fh_st = st;
    fh_st.is_free_hit_active = true;
    cl::rules::DeliveryRuleInput fh_wide;
    fh_wide.extra_type = cl::core::ExtraType::Wide;
    auto fh_wide_r = cl::rules::RulesEngine::evaluate_delivery(fh_st, fh_wide, preset).take_value();
    EXPECT(!fh_wide_r.is_legal_delivery);
    EXPECT(fh_wide_r.next_ball_is_free_hit);

    // No-ball during active free hit keeps free hit active.
    cl::rules::DeliveryRuleInput fh_nb;
    fh_nb.extra_type = cl::core::ExtraType::NoBall;
    auto fh_nb_r = cl::rules::RulesEngine::evaluate_delivery(fh_st, fh_nb, preset).take_value();
    EXPECT(fh_nb_r.next_ball_is_free_hit);

    // Legal ball consumes free hit.
    auto fh_done_r = cl::rules::RulesEngine::evaluate_delivery(fh_st, {}, preset).take_value();
    EXPECT(fh_done_r.is_legal_delivery);
    EXPECT(!fh_done_r.next_ball_is_free_hit);

    // Bye + overthrow + misfield flag tracked distinctly with zero double-counting.
    cl::rules::DeliveryRuleInput bye_in;
    bye_in.extra_type = cl::core::ExtraType::Bye;
    bye_in.extra_runs = 1;
    bye_in.overthrow_runs = 2;
    bye_in.is_misfield = true;
    auto bye_r = cl::rules::RulesEngine::evaluate_delivery(st, bye_in, preset).take_value();
    EXPECT(bye_r.is_legal_delivery);
    EXPECT(bye_r.runs_added_to_batter == 0);
    EXPECT(bye_r.runs_added_to_extras == 3);
    EXPECT(bye_r.overthrow_runs_added == 2);
    EXPECT(bye_r.is_misfield_recorded);
    EXPECT(bye_r.total_runs_added == 3);

    // LegBye credits 0 to batter and preserves strike rule (odd runs swap).
    cl::rules::DeliveryRuleInput lb_in;
    lb_in.extra_type = cl::core::ExtraType::LegBye;
    lb_in.extra_runs = 1;
    auto lb_r = cl::rules::RulesEngine::evaluate_delivery(st, lb_in, preset).take_value();
    EXPECT(lb_r.runs_added_to_batter == 0);
    EXPECT(lb_r.runs_added_to_extras == 1);
    EXPECT(lb_r.swap_strike_after_ball);

    // Normal 1 + 4 overthrows = 5 to batter, no extras, overthrow recorded.
    cl::rules::DeliveryRuleInput ot_in;
    ot_in.runs_off_bat = 1;
    ot_in.overthrow_runs = 4;
    auto ot_r = cl::rules::RulesEngine::evaluate_delivery(st, ot_in, preset).take_value();
    EXPECT(ot_r.runs_added_to_batter == 5);
    EXPECT(ot_r.runs_added_to_extras == 0);
    EXPECT(ot_r.overthrow_runs_added == 4);
    EXPECT(ot_r.total_runs_added == 5);
    EXPECT(ot_r.swap_strike_after_ball);
}

void test_dismissal_restrictions() {
    const auto preset = t20_preset();
    cl::rules::InningsBallState st;

    // All 6 dismissals legal on normal non-free-hit ball; only RunOut omits bowler credit.
    const std::vector<cl::core::DismissalType> all_d = {
        cl::core::DismissalType::Bowled,
        cl::core::DismissalType::Caught,
        cl::core::DismissalType::Lbw,
        cl::core::DismissalType::RunOut,
        cl::core::DismissalType::Stumped,
        cl::core::DismissalType::HitWicket
    };
    for (auto d : all_d) {
        cl::rules::DeliveryRuleInput in;
        in.dismissal = d;
        auto r = cl::rules::RulesEngine::evaluate_delivery(st, in, preset).take_value();
        EXPECT(r.is_wicket_allowed);
        EXPECT(r.final_dismissal == d);
        EXPECT(r.credit_bowler_wicket == (d != cl::core::DismissalType::RunOut));
    }

    // On NoBall: only RunOut allowed.
    for (auto d : all_d) {
        cl::rules::DeliveryRuleInput in;
        in.extra_type = cl::core::ExtraType::NoBall;
        in.dismissal = d;
        auto r = cl::rules::RulesEngine::evaluate_delivery(st, in, preset).take_value();
        if (d == cl::core::DismissalType::RunOut) {
            EXPECT(r.is_wicket_allowed && !r.credit_bowler_wicket);
        } else {
            EXPECT(!r.is_wicket_allowed && r.final_dismissal == cl::core::DismissalType::None);
            EXPECT(r.violation_reason_key == cl::rules::loc::kRuleWicketBlockedNoBall);
        }
    }

    // On Free Hit: only RunOut allowed.
    cl::rules::InningsBallState fh_st = st;
    fh_st.is_free_hit_active = true;
    for (auto d : all_d) {
        cl::rules::DeliveryRuleInput in;
        in.dismissal = d;
        auto r = cl::rules::RulesEngine::evaluate_delivery(fh_st, in, preset).take_value();
        if (d == cl::core::DismissalType::RunOut) {
            EXPECT(r.is_wicket_allowed && !r.credit_bowler_wicket);
        } else {
            EXPECT(!r.is_wicket_allowed && r.final_dismissal == cl::core::DismissalType::None);
            EXPECT(r.violation_reason_key == cl::rules::loc::kRuleWicketBlockedFreeHit);
        }
    }

    // On Wide (non-free-hit): Stumped, HitWicket, RunOut legal; Bowled/Caught/Lbw blocked.
    cl::rules::DeliveryRuleInput w_stump;
    w_stump.extra_type = cl::core::ExtraType::Wide;
    w_stump.dismissal = cl::core::DismissalType::Stumped;
    auto ws_r = cl::rules::RulesEngine::evaluate_delivery(st, w_stump, preset).take_value();
    EXPECT(ws_r.is_wicket_allowed && ws_r.credit_bowler_wicket);

    cl::rules::DeliveryRuleInput w_bowled;
    w_bowled.extra_type = cl::core::ExtraType::Wide;
    w_bowled.dismissal = cl::core::DismissalType::Bowled;
    auto wb_r = cl::rules::RulesEngine::evaluate_delivery(st, w_bowled, preset).take_value();
    EXPECT(!wb_r.is_wicket_allowed && wb_r.violation_reason_key == cl::rules::loc::kRuleWicketBlockedWide);

    // HitWicket localization key present.
    EXPECT(cl::rules::RulesEngine::dismissal_localization_key(cl::core::DismissalType::HitWicket) ==
           cl::rules::loc::kEvtWicketHitWicket);
}

void test_strike_rotation_and_law_18_11() {
    const auto preset = t20_preset();
    cl::rules::InningsBallState st;

    // Odd runs mid-over swaps strike; even holds.
    cl::rules::DeliveryRuleInput one; one.runs_off_bat = 1;
    EXPECT(cl::rules::RulesEngine::evaluate_delivery(st, one, preset).take_value().swap_strike_after_ball);
    cl::rules::DeliveryRuleInput two; two.runs_off_bat = 2;
    EXPECT(!cl::rules::RulesEngine::evaluate_delivery(st, two, preset).take_value().swap_strike_after_ball);

    // End-of-over (ball 6 = index 5): odd run keeps striker on strike next over; even swaps.
    st.ball_in_over = 5;
    auto odd_last = cl::rules::RulesEngine::evaluate_delivery(st, one, preset).take_value();
    EXPECT(odd_last.over_completed && !odd_last.swap_strike_after_ball);
    auto even_last = cl::rules::RulesEngine::evaluate_delivery(st, two, preset).take_value();
    EXPECT(even_last.over_completed && even_last.swap_strike_after_ball);

    // Law 18.11 Caught mid-over: new batter ALWAYS takes strike even if batters crossed!
    st.ball_in_over = 2;
    cl::rules::DeliveryRuleInput caught_cross;
    caught_cross.dismissal = cl::core::DismissalType::Caught;
    caught_cross.batters_crossed = true;
    auto cc_r = cl::rules::RulesEngine::evaluate_delivery(st, caught_cross, preset).take_value();
    EXPECT(cc_r.new_batter_on_strike && !cc_r.swap_strike_after_ball);

    // Law 18.11 Caught on final ball of over: ends swap so surviving non-striker faces next over.
    st.ball_in_over = 5;
    auto cl_r = cl::rules::RulesEngine::evaluate_delivery(st, caught_cross, preset).take_value();
    EXPECT(cl_r.over_completed && !cl_r.new_batter_on_strike && cl_r.swap_strike_after_ball);

    // RunOut mid-over: crossing changes whether incoming batter takes strike.
    st.ball_in_over = 2;
    cl::rules::DeliveryRuleInput ro_cross;
    ro_cross.dismissal = cl::core::DismissalType::RunOut;
    ro_cross.batters_crossed = true;
    auto ro_r = cl::rules::RulesEngine::evaluate_delivery(st, ro_cross, preset).take_value();
    EXPECT(!ro_r.new_batter_on_strike && ro_r.swap_strike_after_ball);

    cl::rules::DeliveryRuleInput ro_ns_nocross;
    ro_ns_nocross.dismissal = cl::core::DismissalType::RunOut;
    ro_ns_nocross.dismissed_non_striker = true;
    ro_ns_nocross.batters_crossed = false;
    auto rons_r = cl::rules::RulesEngine::evaluate_delivery(st, ro_ns_nocross, preset).take_value();
    EXPECT(!rons_r.new_batter_on_strike && !rons_r.swap_strike_after_ball);
}

void test_powerplay_bowler_and_outcomes() {
    const auto preset = t20_preset();
    EXPECT(cl::rules::RulesEngine::is_powerplay_over(0, preset));
    EXPECT(cl::rules::RulesEngine::is_powerplay_over(5, preset));
    EXPECT(!cl::rules::RulesEngine::is_powerplay_over(6, preset));
    EXPECT(!cl::rules::RulesEngine::is_powerplay_over(-1, preset));
    EXPECT(cl::rules::RulesEngine::is_over_complete(6, preset));
    EXPECT(!cl::rules::RulesEngine::is_over_complete(5, preset));

    // Bowler caps & consecutive over guard
    EXPECT(cl::rules::RulesEngine::can_bowler_bowl_over("B1", 0, "", preset).allowed);
    EXPECT(!cl::rules::RulesEngine::can_bowler_bowl_over("B1", 1, "B1", preset).allowed);
    EXPECT(!cl::rules::RulesEngine::can_bowler_bowl_over("B1", 4, "B2", preset).allowed);
    EXPECT(!cl::rules::RulesEngine::can_bowler_bowl_over("", 0, "B2", preset).allowed);
    EXPECT(!cl::rules::RulesEngine::can_bowler_bowl_over("B1", -1, "B2", preset).allowed);

    // Innings end & match outcome
    cl::rules::InningsBallState s2;
    s2.total_runs = 150;
    s2.wickets_lost = 4;
    s2.legal_balls_in_innings = 120;
    auto tie = cl::rules::RulesEngine::evaluate_match_outcome(150, s2, preset).take_value();
    EXPECT(tie.status == cl::rules::MatchOutcomeStatus::Tie);

    s2.total_runs = 151;
    s2.legal_balls_in_innings = 100;
    auto win_w = cl::rules::RulesEngine::evaluate_match_outcome(150, s2, preset).take_value();
    EXPECT(win_w.status == cl::rules::MatchOutcomeStatus::WinByWickets && win_w.margin_wickets == 6);

    s2.total_runs = 138;
    s2.wickets_lost = 10;
    s2.legal_balls_in_innings = 110;
    auto win_r = cl::rules::RulesEngine::evaluate_match_outcome(150, s2, preset).take_value();
    EXPECT(win_r.status == cl::rules::MatchOutcomeStatus::WinByRuns && win_r.margin_runs == 12);

    // Super Over 2-wicket all-out termination
    cl::rules::InningsBallState so_st;
    so_st.wickets_lost = 2;
    so_st.legal_balls_in_innings = 3;
    auto so_end = cl::rules::RulesEngine::check_innings_end(so_st, super_over_preset()).take_value();
    EXPECT(so_end.ended && so_end.reason == cl::rules::InningsEndReason::AllOut);
}

void test_super_over_and_nrr() {
    cl::core::SuperOverRules so_rules{1, 6, 2, true, true, true};
    cl::rules::MatchOutcomeResult tie;
    tie.status = cl::rules::MatchOutcomeStatus::Tie;

    auto elig1 = cl::rules::RulesEngine::check_super_over_eligible(tie, so_rules, 0);
    EXPECT(elig1.eligible && !elig1.is_repeat_super_over);
    auto elig2 = cl::rules::RulesEngine::check_super_over_eligible(tie, so_rules, 1);
    EXPECT(elig2.eligible && elig2.is_repeat_super_over);
    so_rules.repeat_on_tie = false;
    EXPECT(!cl::rules::RulesEngine::check_super_over_eligible(tie, so_rules, 1).eligible);
    so_rules.repeat_on_tie = true;

    std::vector<cl::core::PlayerId> squad = {"P1", "P2", "P3", "P4", "P5"};
    cl::rules::SuperOverNomination nom{{"P1", "P2", "P3"}, "P4"};
    EXPECT(cl::rules::RulesEngine::validate_super_over_nomination(nom, so_rules, squad, {}, {}).valid);

    // Prior bowler locked out when unlocked squad bowlers exist
    auto lock_b = cl::rules::RulesEngine::validate_super_over_nomination(nom, so_rules, squad, {"P4"}, {});
    EXPECT(!lock_b.valid && lock_b.reason_key == "RULE_SO_BOWLER_LOCKED");

    // Dismissed batter locked out when 3 unlocked batters exist
    auto lock_bat = cl::rules::RulesEngine::validate_super_over_nomination(nom, so_rules, squad, {}, {"P1", "P2"});
    EXPECT(!lock_bat.valid && lock_bat.reason_key == "RULE_SO_BATTER_LOCKED");

    // Duplicate batter rejected
    cl::rules::SuperOverNomination dup_nom{{"P1", "P1", "P3"}, "P4"};
    EXPECT(!cl::rules::RulesEngine::validate_super_over_nomination(dup_nom, so_rules, squad, {}, {}).valid);

    // Tiny 3-player squad repeat Super Over safely allows fallback flag!
    std::vector<cl::core::PlayerId> tiny = {"P1", "P2", "P3"};
    cl::rules::SuperOverNomination tiny_nom{{"P1", "P2", "P3"}, "P3"};
    auto fb = cl::rules::RulesEngine::validate_super_over_nomination(
        tiny_nom, so_rules, tiny, {"P1", "P2", "P3"}, {"P1", "P2"});
    EXPECT(fb.valid && fb.used_repeat_fallback);

    // NRR: fractional legal overs (117 balls = 19.5 overs, NOT 19.3!)
    cl::rules::NrrTeamInput nrr_frac{195, 117, false, 160, 120, false, 20, 6};
    auto r_frac = cl::rules::RulesEngine::compute_nrr(nrr_frac);
    EXPECT(r_frac.is_ok() && approx(r_frac.value(), (195.0 / 19.5) - (160.0 / 20.0)));

    // NRR: all-out team uses FULL 20.0 overs denominator (not 15.0)!
    cl::rules::NrrTeamInput nrr_ao{120, 90, true, 121, 120, false, 20, 6};
    auto r_ao = cl::rules::RulesEngine::compute_nrr(nrr_ao);
    EXPECT(r_ao.is_ok() && approx(r_ao.value(), (120.0 / 20.0) - (121.0 / 20.0)));

    // NRR zero-division guard
    cl::rules::NrrTeamInput nrr_zero{0, 0, false, 100, 120, false, 20, 6};
    EXPECT(!cl::rules::RulesEngine::compute_nrr(nrr_zero).is_ok());
}

} // namespace

int main() {
    test_metadata_and_invalid_inputs();
    test_extras_overthrow_and_free_hit_chains();
    test_dismissal_restrictions();
    test_strike_rotation_and_law_18_11();
    test_powerplay_bowler_and_outcomes();
    test_super_over_and_nrr();

    std::cout << "m02_rules_engine unit tests: " << (g_checks - g_failures)
              << "/" << g_checks << " checks passed";
    if (g_failures > 0) {
        std::cout << " (" << g_failures << " FAILED)\n";
        return 1;
    }
    std::cout << " [OK]\n";
    return 0;
}
