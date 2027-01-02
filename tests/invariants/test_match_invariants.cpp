#include "cl/match/match_sim.hpp"
#include "match_test_fixtures.hpp"

#include <cmath>
#include <cstdint>
#include <iostream>
#include <vector>

int main() {
    std::int64_t violations = 0;
    std::int64_t matches_run = 0;
    std::int64_t super_overs_run = 0;
    std::int64_t total_events = 0;
    std::uint64_t aggregate_digest = 14695981039346656037ULL;

    const std::vector<cl::core::PitchProfile> profiles = {
        cl::core::PitchProfile::GreenSeam,
        cl::core::PitchProfile::FlatRoad,
        cl::core::PitchProfile::SpinTurner,
        cl::core::PitchProfile::Balanced
    };

    // 200 full T20 matches with FULL event-log + trajectory recording and reconstruction audit
    for (std::uint64_t i = 0; i < 200; ++i) {
        cl::career::TeamManager mgr;
        const auto d_bat = static_cast<std::int32_t>((i % 5) * 3 - 6);
        const auto d_bowl = static_cast<std::int32_t>(((i / 5) % 5) * 3 - 6);
        cl::test_fx::register_fictional_xi_team(mgr, "TM_A", "TMA", d_bat, d_bowl, (i % 2) == 0);
        cl::test_fx::register_fictional_xi_team(mgr, "TM_B", "TMB", -d_bat / 2, -d_bowl / 2, (i % 3) == 0);

        cl::match::MatchConfig cfg;
        cfg.pitch_profile = profiles[static_cast<std::size_t>(i) % profiles.size()];
        cfg.record_ball_events = true;
        cfg.record_trajectory_samples = true;

        cl::match::MatchSimEngine eng;
        if (!eng.initialize_match(cfg, mgr, "TM_A", "TM_B", 100000ULL + i)) {
            ++violations;
            continue;
        }
        auto sc_res = eng.simulate_match();
        if (!sc_res.is_ok()) {
            ++violations;
            continue;
        }
        const auto& sc = sc_res.value();
        const auto& evs = eng.get_event_log();
        total_events += static_cast<std::int64_t>(evs.size());

        const auto audit = cl::match::MatchSimEngine::audit_event_log_against_scorecard(sc, evs);
        if (!audit.valid()) {
            ++violations;
        }

        for (const auto& ev : evs) {
            if (!std::isfinite(ev.ball.contact_quality) || !std::isfinite(ev.ball.timing_delta_ms) ||
                !std::isfinite(ev.ball.distance_m) || ev.total_runs_added < 0) {
                ++violations;
            }
            if ((ev.ball.extra_type == cl::core::ExtraType::NoBall || ev.is_free_hit) &&
                ev.ball.is_wicket && ev.ball.dismissal_type != cl::core::DismissalType::RunOut) {
                ++violations;
            }
        }
        if (sc.innings_1.total_runs < 0 || sc.innings_2.total_runs < 0 ||
            sc.innings_1.legal_balls > 120 || sc.innings_2.legal_balls > 120) {
            ++violations;
        }

        aggregate_digest ^= eng.compute_state_digest();
        aggregate_digest *= 1099511628211ULL;
        ++matches_run;
    }

    // 500 standalone Super Overs with full audit
    for (std::uint64_t i = 0; i < 500; ++i) {
        cl::career::TeamManager mgr;
        cl::test_fx::register_fictional_xi_team(mgr, "TM_A", "TMA", 0, 0);
        cl::test_fx::register_fictional_xi_team(mgr, "TM_B", "TMB", 0, 0);

        cl::match::MatchConfig cfg;
        cfg.pitch_profile = profiles[static_cast<std::size_t>(i) % profiles.size()];
        cl::match::MatchSimEngine eng;
        if (!eng.initialize_standalone_super_over(cfg, mgr, "TM_A", "TM_B", 500000ULL + i)) {
            ++violations;
            continue;
        }
        auto sc_res = eng.simulate_match();
        if (!sc_res.is_ok()) {
            ++violations;
            continue;
        }
        const auto& sc = sc_res.value();
        const auto audit = cl::match::MatchSimEngine::audit_event_log_against_scorecard(
            sc, eng.get_event_log());
        if (!audit.valid() || sc.super_overs.empty()) {
            ++violations;
        }
        aggregate_digest ^= eng.compute_state_digest();
        aggregate_digest *= 1099511628211ULL;
        ++super_overs_run;
    }

    std::cout << "m04_match_sim audit: " << matches_run << " T20 + " << super_overs_run
              << " SuperOvers, events=" << total_events
              << ", digest=" << aggregate_digest
              << ", violations=" << violations;
    if (violations > 0) {
        std::cout << " [FAIL]\n";
        return 1;
    }
    std::cout << " [OK]\n";
    return 0;
}
