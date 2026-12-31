#include "cl/physics/ball_physics.hpp"

#include <cmath>
#include <iostream>
#include <limits>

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

cl::core::PlayerRatings make_pacer_ratings() {
    cl::core::PlayerRatings r;
    r.bowl_speed_kph = 142.0;
    r.bowl_accuracy = 84;
    r.bowl_swing = 86;
    r.bowl_seam = 84;
    r.bowl_spin_turn = 10;
    r.bowl_death = 82;
    return r;
}

cl::core::PlayerRatings make_spinner_ratings() {
    cl::core::PlayerRatings r;
    r.bowl_speed_kph = 88.0;
    r.bowl_accuracy = 86;
    r.bowl_swing = 10;
    r.bowl_seam = 10;
    r.bowl_spin_turn = 90;
    return r;
}

cl::core::PlayerRatings make_batter_ratings() {
    cl::core::PlayerRatings r;
    r.bat_pace = 82;
    r.bat_spin = 80;
    r.bat_power = 84;
    r.bat_timing = 84;
    r.bat_temperament = 78;
    return r;
}

bool result_all_finite(const cl::physics::DeliveryPhysicsResult& r) {
    if (!std::isfinite(r.release_speed_kph) || !std::isfinite(r.impact_speed_kph) ||
        !std::isfinite(r.swing_deg) || !std::isfinite(r.seam_deg) ||
        !std::isfinite(r.spin_turn_deg) || !std::isfinite(r.bounce_height_m) ||
        !std::isfinite(r.contact_quality) || !std::isfinite(r.timing_delta_ms) ||
        !std::isfinite(r.shot_angle_deg) || !std::isfinite(r.distance_m)) {
        return false;
    }
    for (const auto& s : r.trajectory_samples) {
        if (!std::isfinite(s.t_sec) || !std::isfinite(s.x_m) ||
            !std::isfinite(s.y_m) || !std::isfinite(s.z_m)) {
            return false;
        }
    }
    return true;
}

void test_determinism_and_trajectory() {
    cl::physics::DeliveryInput d;
    d.bowler_ratings = make_pacer_ratings();
    d.bowling_style = cl::core::BowlingStyle::Fast;
    d.variation = cl::physics::DeliveryVariation::OutSwing;
    cl::physics::BatterActionInput b;
    b.batter_ratings = make_batter_ratings();
    b.intent = cl::core::BatIntent::Rotate;
    cl::physics::FieldContext field{true, 0.35f};
    const auto pitch = cl::physics::BallPhysicsKernel::make_initial_pitch_state(
        cl::core::PitchProfile::GreenSeam, {72, 66}, 1);

    cl::core::SeededRng r1(424242ULL), r2(424242ULL);
    const auto out1 = cl::physics::BallPhysicsKernel::step_delivery_fixed(d, b, pitch, field, r1);
    const auto out2 = cl::physics::BallPhysicsKernel::step_delivery_fixed(d, b, pitch, field, r2);

    EXPECT(out1.is_valid_input && out2.is_valid_input);
    EXPECT(result_all_finite(out1));
    EXPECT(out1.dt_used_sec == cl::physics::BallPhysicsKernel::kDefaultFixedDtSec);
    EXPECT(out1.release_speed_kph == out2.release_speed_kph);
    EXPECT(out1.swing_deg == out2.swing_deg);
    EXPECT(out1.seam_deg == out2.seam_deg);
    EXPECT(out1.contact_quality == out2.contact_quality);
    EXPECT(out1.timing_delta_ms == out2.timing_delta_ms);
    EXPECT(out1.distance_m == out2.distance_m);
    EXPECT(out1.candidate_runs_off_bat == out2.candidate_runs_off_bat);
    EXPECT(out1.candidate_dismissal == out2.candidate_dismissal);
    EXPECT(out1.why_card.primary_cause_key == out2.why_card.primary_cause_key);
    EXPECT(!out1.why_card.primary_cause_key.empty());

    // Compact trajectory monotonicity and cap.
    EXPECT(out1.trajectory_samples.size() >= 2);
    EXPECT(out1.trajectory_samples.size() <= cl::physics::BallPhysicsKernel::kMaxSamples);
    EXPECT(out1.trajectory_samples.front().x_m == 0.0);
    EXPECT(std::fabs(out1.trajectory_samples.back().x_m - cl::physics::BallPhysicsKernel::kPitchLengthM) < 1e-6);
    for (std::size_t i = 1; i < out1.trajectory_samples.size(); ++i) {
        EXPECT(out1.trajectory_samples[i].t_sec > out1.trajectory_samples[i - 1].t_sec);
        EXPECT(out1.trajectory_samples[i].x_m >= out1.trajectory_samples[i - 1].x_m);
        EXPECT(out1.trajectory_samples[i].z_m >= 0.0);
    }

    // 1/240s step produces roughly twice the integration steps of 1/120s.
    cl::core::SeededRng r240(424242ULL);
    const auto out240 = cl::physics::BallPhysicsKernel::step_delivery_fixed(
        d, b, pitch, field, r240, 1.0 / 240.0);
    EXPECT(out240.is_valid_input && out240.sim_steps > out1.sim_steps);
}

void test_invalid_inputs_and_nan_guards() {
    cl::physics::DeliveryInput d;
    d.bowler_ratings = make_pacer_ratings();
    cl::physics::BatterActionInput b;
    b.batter_ratings = make_batter_ratings();
    cl::physics::FieldContext field{};
    auto pitch = cl::physics::BallPhysicsKernel::make_initial_pitch_state(cl::core::PitchProfile::Balanced);
    cl::core::SeededRng rng(7ULL);

    EXPECT(!cl::physics::BallPhysicsKernel::step_delivery_fixed(d, b, pitch, field, rng, 0.0).is_valid_input);
    EXPECT(!cl::physics::BallPhysicsKernel::step_delivery_fixed(d, b, pitch, field, rng, -0.01).is_valid_input);
    EXPECT(!cl::physics::BallPhysicsKernel::step_delivery_fixed(
                d, b, pitch, field, rng, std::numeric_limits<double>::quiet_NaN()).is_valid_input);
    EXPECT(!cl::physics::BallPhysicsKernel::step_delivery_fixed(
                d, b, pitch, field, rng, std::numeric_limits<double>::infinity()).is_valid_input);
    EXPECT(!cl::physics::BallPhysicsKernel::step_delivery_fixed(d, b, pitch, field, rng, 0.5).is_valid_input);

    auto nan_d = d;
    nan_d.bowler_ratings.bowl_speed_kph = std::numeric_limits<double>::quiet_NaN();
    EXPECT(!cl::physics::BallPhysicsKernel::step_delivery_fixed(nan_d, b, pitch, field, rng).is_valid_input);

    auto nan_b = b;
    nan_b.batter_state.comfort_vs_pace = std::numeric_limits<float>::infinity();
    EXPECT(!cl::physics::BallPhysicsKernel::step_delivery_fixed(d, nan_b, pitch, field, rng).is_valid_input);

    auto bad_pitch = pitch;
    bad_pitch.ball_size = 5;
    EXPECT(!cl::physics::BallPhysicsKernel::step_delivery_fixed(d, b, bad_pitch, field, rng).is_valid_input);
    bad_pitch = pitch;
    bad_pitch.boundary_m.straight_m = 0;
    EXPECT(!cl::physics::BallPhysicsKernel::step_delivery_fixed(d, b, bad_pitch, field, rng).is_valid_input);
}

void test_pitch_profiles_and_wear_isolation() {
    auto pitch = cl::physics::BallPhysicsKernel::make_initial_pitch_state(cl::core::PitchProfile::SpinTurner);
    for (int i = 0; i < 20; ++i) {
        cl::physics::BallPhysicsKernel::update_pitch_wear(
            pitch, cl::core::PitchZone::GoodLength, cl::physics::DeliveryVariation::OffBreak);
    }
    EXPECT(pitch.ball_age_balls == 20);
    EXPECT(pitch.zones[static_cast<std::size_t>(cl::core::PitchZone::GoodLength)].deliveries_pitched == 20);
    EXPECT(pitch.zones[static_cast<std::size_t>(cl::core::PitchZone::GoodLength)].wear_01 > 0.25f);
    // Other zones strictly isolated & untouched!
    EXPECT(pitch.zones[static_cast<std::size_t>(cl::core::PitchZone::FullYorker)].deliveries_pitched == 0);
    EXPECT(pitch.zones[static_cast<std::size_t>(cl::core::PitchZone::FullYorker)].wear_01 == 0.0f);
    EXPECT(pitch.zones[static_cast<std::size_t>(cl::core::PitchZone::BackOfLength)].deliveries_pitched == 0);
    EXPECT(pitch.zones[static_cast<std::size_t>(cl::core::PitchZone::Short)].deliveries_pitched == 0);

    // Batch pitch profile differentiation (400 balls each, identical seed).
    auto avg_pace = [](cl::core::PitchProfile prof) {
        cl::physics::DeliveryInput d;
        d.bowler_ratings = make_pacer_ratings();
        d.bowling_style = cl::core::BowlingStyle::Fast;
        cl::physics::BatterActionInput b;
        b.batter_ratings = make_batter_ratings();
        b.intent = cl::core::BatIntent::Attack;
        const auto p = cl::physics::BallPhysicsKernel::make_initial_pitch_state(prof);
        cl::physics::FieldContext f{false, 0.5f};
        cl::core::SeededRng rng(999111ULL);
        double move = 0.0, contact = 0.0;
        for (int i = 0; i < 400; ++i) {
            const auto r = cl::physics::BallPhysicsKernel::step_delivery_fixed(d, b, p, f, rng);
            move += std::fabs(r.swing_deg) + std::fabs(r.seam_deg);
            contact += r.contact_quality;
        }
        return std::pair<double, double>{move / 400.0, contact / 400.0};
    };

    const auto green = avg_pace(cl::core::PitchProfile::GreenSeam);
    const auto flat  = avg_pace(cl::core::PitchProfile::FlatRoad);
    EXPECT(green.first > flat.first * 1.4);   // Green seam moves significantly more
    EXPECT(flat.second > green.second + 10.0); // Flat road rewards clean contact

    // Spin Turner turns significantly more than Flat Road.
    auto avg_spin_turn = [](cl::core::PitchProfile prof) {
        cl::physics::DeliveryInput d;
        d.bowler_ratings = make_spinner_ratings();
        d.bowling_style = cl::core::BowlingStyle::OffSpin;
        d.variation = cl::physics::DeliveryVariation::OffBreak;
        cl::physics::BatterActionInput b;
        b.batter_ratings = make_batter_ratings();
        const auto p = cl::physics::BallPhysicsKernel::make_initial_pitch_state(prof);
        cl::physics::FieldContext f{};
        cl::core::SeededRng rng(555333ULL);
        double turn = 0.0;
        for (int i = 0; i < 400; ++i) {
            turn += std::fabs(cl::physics::BallPhysicsKernel::step_delivery_fixed(d, b, p, f, rng).spin_turn_deg);
        }
        return turn / 400.0;
    };
    EXPECT(avg_spin_turn(cl::core::PitchProfile::SpinTurner) >
           avg_spin_turn(cl::core::PitchProfile::FlatRoad) * 1.8);
}

void test_fatigue_comfort_ball_size_and_boundary_parity() {
    cl::physics::DeliveryInput fresh_d;
    fresh_d.bowler_ratings = make_pacer_ratings();
    fresh_d.bowler_state.fatigue = 0.0f;
    auto tired_d = fresh_d;
    tired_d.bowler_state.fatigue = 90.0f;

    cl::physics::BatterActionInput new_b;
    new_b.batter_ratings = make_batter_ratings();
    new_b.balls_faced_this_innings = 0;
    new_b.batter_state.comfort_vs_pace = 40.0f;
    auto set_b = new_b;
    set_b.balls_faced_this_innings = 20;
    set_b.batter_state.comfort_vs_pace = 75.0f;

    const auto p_men = cl::physics::BallPhysicsKernel::make_initial_pitch_state(
        cl::core::PitchProfile::Balanced, {72, 66}, 1);
    const auto p_women = cl::physics::BallPhysicsKernel::make_initial_pitch_state(
        cl::core::PitchProfile::Balanced, {58, 54}, 2);
    cl::physics::FieldContext f{};

    double fresh_spd = 0.0, tired_spd = 0.0, new_cq = 0.0, set_cq = 0.0, men_spd = 0.0, women_spd = 0.0;
    cl::core::SeededRng rf(101ULL), rt(101ULL), rn(202ULL), rs(202ULL), rm(303ULL), rw(303ULL);
    for (int i = 0; i < 200; ++i) {
        fresh_spd += cl::physics::BallPhysicsKernel::step_delivery_fixed(fresh_d, new_b, p_men, f, rf).release_speed_kph;
        tired_spd += cl::physics::BallPhysicsKernel::step_delivery_fixed(tired_d, new_b, p_men, f, rt).release_speed_kph;
        new_cq    += cl::physics::BallPhysicsKernel::step_delivery_fixed(fresh_d, new_b, p_men, f, rn).contact_quality;
        set_cq    += cl::physics::BallPhysicsKernel::step_delivery_fixed(fresh_d, set_b, p_men, f, rs).contact_quality;
        men_spd   += cl::physics::BallPhysicsKernel::step_delivery_fixed(fresh_d, set_b, p_men, f, rm).release_speed_kph;
        women_spd += cl::physics::BallPhysicsKernel::step_delivery_fixed(fresh_d, set_b, p_women, f, rw).release_speed_kph;
    }
    EXPECT(fresh_spd > tired_spd);
    EXPECT(set_cq > new_cq);
    EXPECT(men_spd > women_spd); // Size 2 women's calibrated speed profile

    // Boundary distance interpolation: straight_m vs square_m.
    EXPECT(std::fabs(cl::physics::BallPhysicsKernel::boundary_distance_for_angle({75, 63}, 0.0) - 75.0) < 1e-6);
    EXPECT(std::fabs(cl::physics::BallPhysicsKernel::boundary_distance_for_angle({75, 63}, 90.0) - 63.0) < 1e-6);
    EXPECT(cl::physics::BallPhysicsKernel::boundary_distance_for_angle({58, 54}, 0.0) <
           cl::physics::BallPhysicsKernel::boundary_distance_for_angle({75, 63}, 0.0));

    // Old ball vs new ball: spin turns more on old rough ball.
    auto old_pitch = cl::physics::BallPhysicsKernel::make_initial_pitch_state(cl::core::PitchProfile::SpinTurner);
    for (int i = 0; i < 80; ++i) {
        cl::physics::BallPhysicsKernel::update_pitch_wear(
            old_pitch, cl::core::PitchZone::GoodLength, cl::physics::DeliveryVariation::OffBreak);
    }
    const auto fresh_spin_pitch = cl::physics::BallPhysicsKernel::make_initial_pitch_state(cl::core::PitchProfile::SpinTurner);
    cl::physics::DeliveryInput sd;
    sd.bowler_ratings = make_spinner_ratings();
    sd.bowling_style = cl::core::BowlingStyle::OffSpin;
    sd.target_pitch_zone = cl::core::PitchZone::GoodLength;
    cl::core::SeededRng rfs(777ULL), ros(777ULL);
    double fresh_turn = 0.0, old_turn = 0.0;
    for (int i = 0; i < 200; ++i) {
        fresh_turn += std::fabs(cl::physics::BallPhysicsKernel::step_delivery_fixed(sd, set_b, fresh_spin_pitch, f, rfs).spin_turn_deg);
        old_turn   += std::fabs(cl::physics::BallPhysicsKernel::step_delivery_fixed(sd, set_b, old_pitch, f, ros).spin_turn_deg);
    }
    EXPECT(old_turn > fresh_turn * 1.3);
}

} // namespace

int main() {
    test_determinism_and_trajectory();
    test_invalid_inputs_and_nan_guards();
    test_pitch_profiles_and_wear_isolation();
    test_fatigue_comfort_ball_size_and_boundary_parity();

    std::cout << "m03_ball_physics unit tests: " << (g_checks - g_failures)
              << "/" << g_checks << " checks passed";
    if (g_failures > 0) {
        std::cout << " (" << g_failures << " FAILED)\n";
        return 1;
    }
    std::cout << " [OK]\n";
    return 0;
}
