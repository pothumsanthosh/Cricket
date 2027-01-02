#include "cl/match/match_sim.hpp"
#include "match_test_fixtures.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <vector>

int main() {
    constexpr std::int32_t kTotalMatches = 10000;
    const auto t0 = std::chrono::steady_clock::now();

    std::vector<std::int32_t> inn1_scores;
    inn1_scores.reserve(kTotalMatches);

    std::array<std::int64_t, 4> pitch_runs{};
    std::array<std::int64_t, 4> pitch_balls{};
    std::array<std::int64_t, 4> pitch_counts{};
    std::array<std::int64_t, 4> pitch_wkts{};

    std::int64_t total_runs = 0;
    std::int64_t total_legal_balls = 0;
    std::int64_t total_extras = 0;
    std::int64_t total_fours = 0;
    std::int64_t total_sixes = 0;
    std::int64_t total_wkts = 0;
    std::int64_t total_ties = 0;
    std::int64_t low_outliers = 0;  // <115 in 1st innings
    std::int64_t high_outliers = 0; // >220 in 1st innings
    std::int64_t violations = 0;

    std::int64_t d_caught = 0, d_bowled = 0, d_lbw = 0, d_runout = 0, d_stumped = 0, d_hitw = 0;

    const std::array<cl::core::PitchProfile, 4> profiles = {
        cl::core::PitchProfile::GreenSeam,
        cl::core::PitchProfile::FlatRoad,
        cl::core::PitchProfile::SpinTurner,
        cl::core::PitchProfile::Balanced
    };

    auto accumulate_innings = [&](const cl::match::InningsScorecard& inn, std::size_t pi) {
        total_runs += inn.total_runs;
        total_legal_balls += inn.legal_balls;
        total_extras += inn.extras.total_extras;
        total_wkts += inn.total_wickets;
        pitch_runs[pi] += inn.total_runs;
        pitch_balls[pi] += inn.legal_balls;
        pitch_wkts[pi] += inn.total_wickets;
        ++pitch_counts[pi];
        for (const auto& b : inn.batting_card) {
            total_fours += b.fours;
            total_sixes += b.sixes;
            if (b.is_out) {
                switch (b.dismissal_type) {
                    case cl::core::DismissalType::Caught:    ++d_caught; break;
                    case cl::core::DismissalType::Bowled:    ++d_bowled; break;
                    case cl::core::DismissalType::Lbw:       ++d_lbw; break;
                    case cl::core::DismissalType::RunOut:    ++d_runout; break;
                    case cl::core::DismissalType::Stumped:   ++d_stumped; break;
                    case cl::core::DismissalType::HitWicket: ++d_hitw; break;
                    default: break;
                }
            }
        }
    };

    // Pre-build 5 diverse team tiers to vary matchups realistically without JSON edits.
    std::array<cl::career::TeamManager, 3> tier_mgrs;
    cl::test_fx::register_fictional_xi_team(tier_mgrs[0], "TM_A", "TMA", 0, 0, false);
    cl::test_fx::register_fictional_xi_team(tier_mgrs[0], "TM_B", "TMB", 0, 0, true);
    cl::test_fx::register_fictional_xi_team(tier_mgrs[1], "TM_A", "TMA", +8, +4, false);
    cl::test_fx::register_fictional_xi_team(tier_mgrs[1], "TM_B", "TMB", -4, +6, true);
    cl::test_fx::register_fictional_xi_team(tier_mgrs[2], "TM_A", "TMA", -6, +2, true);
    cl::test_fx::register_fictional_xi_team(tier_mgrs[2], "TM_B", "TMB", +6, -2, false);

    for (std::int32_t i = 0; i < kTotalMatches; ++i) {
        const std::size_t pi = static_cast<std::size_t>(i % 4);
        const std::size_t mi = static_cast<std::size_t>((i / 4) % 3);

        cl::match::MatchConfig cfg;
        cfg.pitch_profile = profiles[pi];
        cfg.record_ball_events = false; // Fast Monte Carlo; 200+500 full-audit suite covers events.
        cfg.record_trajectory_samples = false;

        cl::match::MatchSimEngine eng;
        if (!eng.initialize_match(cfg, tier_mgrs[mi], "TM_A", "TM_B", 900000ULL + static_cast<std::uint64_t>(i))) {
            ++violations;
            continue;
        }
        auto sc_res = eng.simulate_match();
        if (!sc_res.is_ok()) {
            ++violations;
            continue;
        }
        const auto& sc = sc_res.value();
        inn1_scores.push_back(sc.innings_1.total_runs);
        if (sc.innings_1.total_runs < 115) ++low_outliers;
        if (sc.innings_1.total_runs > 220) ++high_outliers;
        if (!sc.super_overs.empty() || sc.is_tie) ++total_ties;

        accumulate_innings(sc.innings_1, pi);
        accumulate_innings(sc.innings_2, pi);
    }

    if (inn1_scores.empty()) {
        std::cerr << "[FAIL] No completed matches recorded (violations=" << violations << ")\n";
        return 1;
    }
    std::sort(inn1_scores.begin(), inn1_scores.end());
    double mean_inn1 = 0.0;
    for (auto s : inn1_scores) mean_inn1 += s;
    mean_inn1 /= static_cast<double>(inn1_scores.size());

    const auto pct = [&](double frac) {
        const auto idx = static_cast<std::size_t>(frac * static_cast<double>(inn1_scores.size() - 1));
        return inn1_scores[idx];
    };
    const double rpo = (total_legal_balls > 0)
                           ? static_cast<double>(total_runs) / (static_cast<double>(total_legal_balls) / 6.0)
                           : 0.0;
    const double extras_pct = (total_runs > 0)
                                  ? 100.0 * static_cast<double>(total_extras) / static_cast<double>(total_runs)
                                  : 0.0;
    const double boundary_runs_pct =
        (total_runs > 0)
            ? 100.0 * static_cast<double>(4 * total_fours + 6 * total_sixes) / static_cast<double>(total_runs)
            : 0.0;
    const double tie_pct = 100.0 * static_cast<double>(total_ties) / static_cast<double>(kTotalMatches);
    const double elapsed_s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();

    std::cout << std::fixed << std::setprecision(2);
    std::cout << "m04_match_sim 10k T20 Monte Carlo (" << elapsed_s << "s, violations=" << violations << ")\n";
    std::cout << "  Inn1: mean=" << mean_inn1
              << ", median=" << pct(0.50)
              << ", p5=" << pct(0.05)
              << ", p95=" << pct(0.95)
              << ", min=" << inn1_scores.front()
              << ", max=" << inn1_scores.back()
              << ", <115=" << low_outliers
              << ", >220=" << high_outliers << "\n";
    std::cout << "  Overall: rpo=" << rpo
              << ", extras_pct=" << extras_pct << "%"
              << ", boundary_runs_pct=" << boundary_runs_pct << "%"
              << ", avg_wkts=" << (static_cast<double>(total_wkts) / (2.0 * kTotalMatches))
              << ", tie_pct=" << tie_pct << "%\n";
    const double dw = static_cast<double>(std::max<std::int64_t>(1, d_caught + d_bowled + d_lbw + d_runout + d_stumped + d_hitw));
    std::cout << "  Dismissals: caught=" << (100.0 * d_caught / dw) << "%"
              << ", bowled=" << (100.0 * d_bowled / dw) << "%"
              << ", lbw=" << (100.0 * d_lbw / dw) << "%"
              << ", runout=" << (100.0 * d_runout / dw) << "%"
              << ", stumped=" << (100.0 * d_stumped / dw) << "%\n";
    const char* pnames[4] = {"GreenSeam", "FlatRoad", "SpinTurner", "Balanced"};
    for (std::size_t i = 0; i < 4; ++i) {
        const double p_rpo = (pitch_balls[i] > 0)
                                 ? static_cast<double>(pitch_runs[i]) / (static_cast<double>(pitch_balls[i]) / 6.0)
                                 : 0.0;
        const double p_avg = static_cast<double>(pitch_runs[i]) / static_cast<double>(std::max<std::int64_t>(1, pitch_counts[i]));
        std::cout << "  Pitch " << pnames[i] << ": avg_score=" << p_avg << ", rpo=" << p_rpo
                  << ", avg_wkts=" << (static_cast<double>(pitch_wkts[i]) / static_cast<double>(std::max<std::int64_t>(1, pitch_counts[i]))) << "\n";
    }

    if (violations > 0) return 1;
    std::cout << "balance_m04_t20_10k [OK]\n";
    return 0;
}
