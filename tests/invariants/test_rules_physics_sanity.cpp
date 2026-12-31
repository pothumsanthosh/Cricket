#include "cl/physics/ball_physics.hpp"
#include "cl/rules/rules_engine.hpp"

#include <cmath>
#include <cstdint>
#include <iostream>
#include <vector>

int main() {
    constexpr std::int32_t kDeliveries = 5000;
    const cl::core::MatchPreset preset{20, 6, 6, 4, 10};

    const std::vector<cl::core::PitchProfile> profiles = {
        cl::core::PitchProfile::GreenSeam,
        cl::core::PitchProfile::FlatRoad,
        cl::core::PitchProfile::SpinTurner,
        cl::core::PitchProfile::Balanced
    };
    const std::vector<cl::core::BatIntent> intents = {
        cl::core::BatIntent::Defend,
        cl::core::BatIntent::Rotate,
        cl::core::BatIntent::Attack
    };
    const std::vector<cl::core::BowlingStyle> styles = {
        cl::core::BowlingStyle::Fast,
        cl::core::BowlingStyle::Med,
        cl::core::BowlingStyle::OffSpin,
        cl::core::BowlingStyle::WristSpin
    };

    cl::core::SeededRng rng(20261500ULL);
    std::int64_t violations = 0;
    std::int64_t total_runs = 0;
    std::int64_t legal_balls = 0;
    std::int64_t extras_balls = 0;
    std::int64_t total_extra_runs = 0;
    std::int64_t wickets_allowed = 0;
    std::int64_t wickets_blocked = 0;

    cl::rules::InningsBallState ist;
    ist.striker_id = "PL_BAT_1";
    ist.non_striker_id = "PL_BAT_2";
    ist.previous_over_bowler_id = "PL_BOWL_1";

    for (std::int32_t i = 0; i < kDeliveries; ++i) {
        const auto prof = profiles[static_cast<std::size_t>(i) % profiles.size()];
        const auto intent = intents[static_cast<std::size_t>(i / 4) % intents.size()];
        const auto style = styles[static_cast<std::size_t>(i / 12) % styles.size()];

        auto pitch = cl::physics::BallPhysicsKernel::make_initial_pitch_state(prof, {72, 66}, 1);
        for (int w = 0; w < (i % 15); ++w) {
            cl::physics::BallPhysicsKernel::update_pitch_wear(
                pitch, static_cast<cl::core::PitchZone>(w % 4), cl::physics::DeliveryVariation::Stock);
        }

        cl::physics::DeliveryInput d;
        d.bowling_style = style;
        d.bowler_ratings.bowl_speed_kph = (style == cl::core::BowlingStyle::Fast) ? 142.0
                                        : (style == cl::core::BowlingStyle::Med) ? 128.0 : 88.0;
        d.bowler_ratings.bowl_accuracy = 80;
        d.bowler_ratings.bowl_swing = 78;
        d.bowler_ratings.bowl_seam = 76;
        d.bowler_ratings.bowl_spin_turn = 82;
        d.bowler_state.fatigue = static_cast<float>((i * 7) % 85);
        d.target_pitch_zone = static_cast<cl::core::PitchZone>(i % 4);
        d.target_line_zone = static_cast<cl::core::LineZone>(i % 5);

        cl::physics::BatterActionInput b;
        b.batter_ratings.bat_pace = 80;
        b.batter_ratings.bat_spin = 78;
        b.batter_ratings.bat_power = 82;
        b.batter_ratings.bat_timing = 80;
        b.batter_ratings.bat_temperament = 76;
        b.intent = intent;
        b.balls_faced_this_innings = i % 25;

        cl::physics::FieldContext field{(i % 20) < 6, 0.45f};

        const auto phys = cl::physics::BallPhysicsKernel::step_delivery_fixed(d, b, pitch, field, rng);
        if (!phys.is_valid_input) {
            ++violations;
            continue;
        }
        if (!std::isfinite(phys.release_speed_kph) || !std::isfinite(phys.contact_quality) ||
            !std::isfinite(phys.timing_delta_ms) || !std::isfinite(phys.distance_m) ||
            phys.trajectory_samples.size() < 2 ||
            phys.trajectory_samples.size() > cl::physics::BallPhysicsKernel::kMaxSamples) {
            ++violations;
            continue;
        }
        if (phys.why_card.primary_cause_key.empty()) {
            ++violations;
        }

        cl::rules::DeliveryRuleInput r_in;
        r_in.extra_type = phys.candidate_extra;
        r_in.runs_off_bat = phys.candidate_runs_off_bat;
        r_in.extra_runs = phys.candidate_extra_runs;
        r_in.overthrow_runs = phys.candidate_overthrow_runs;
        r_in.is_misfield = phys.candidate_is_misfield;
        r_in.is_boundary_4 = phys.candidate_is_boundary_4;
        r_in.is_boundary_6 = phys.candidate_is_boundary_6;
        r_in.dismissal = phys.candidate_dismissal;
        r_in.batters_crossed = phys.candidate_batters_crossed;

        const auto rule_res = cl::rules::RulesEngine::evaluate_delivery(ist, r_in, preset);
        if (!rule_res.is_ok()) {
            ++violations;
            continue;
        }
        const auto& rr = rule_res.value();

        // Hard legality & conservation invariants
        if (rr.total_runs_added < 0 ||
            rr.total_runs_added != (rr.runs_added_to_batter + rr.runs_added_to_extras)) {
            ++violations;
        }
        if ((phys.candidate_extra == cl::core::ExtraType::Wide ||
             phys.candidate_extra == cl::core::ExtraType::NoBall) &&
            rr.is_legal_delivery) {
            ++violations;
        }
        if ((phys.candidate_extra == cl::core::ExtraType::NoBall || ist.is_free_hit_active) &&
            rr.is_wicket_allowed && rr.final_dismissal != cl::core::DismissalType::RunOut) {
            ++violations;
        }
        if (phys.candidate_dismissal != cl::core::DismissalType::None && !rr.is_wicket_allowed) {
            if (rr.violation_reason_key.empty()) ++violations;
            ++wickets_blocked;
        }
        if (rr.is_wicket_allowed) {
            ++wickets_allowed;
        }

        total_runs += rr.total_runs_added;
        total_extra_runs += rr.runs_added_to_extras;
        if (rr.is_legal_delivery) {
            ++legal_balls;
            ++ist.legal_balls_in_innings;
            ist.ball_in_over = (ist.ball_in_over + 1) % preset.balls_per_over;
            if (rr.over_completed) ++ist.over_number;
        } else {
            ++extras_balls;
        }
        ist.total_runs += rr.total_runs_added;
        ist.is_free_hit_active = rr.next_ball_is_free_hit;
    }

    const double run_rate = (legal_balls > 0)
                                ? (static_cast<double>(total_runs) / (static_cast<double>(legal_balls) / 6.0))
                                : 0.0;
    const double extras_pct = (total_runs > 0)
                                  ? (100.0 * static_cast<double>(total_extra_runs) / static_cast<double>(total_runs))
                                  : 0.0;

    std::cout << "m02+m03 5000-delivery sanity: runs=" << total_runs
              << ", legal_balls=" << legal_balls
              << ", extras_balls=" << extras_balls
              << ", wickets=" << wickets_allowed
              << ", blocked_wickets=" << wickets_blocked
              << ", rpo=" << run_rate
              << ", extras_pct=" << extras_pct
              << ", violations=" << violations;
    if (violations > 0) {
        std::cout << " [FAIL]\n";
        return 1;
    }
    std::cout << " [OK]\n";
    return 0;
}
