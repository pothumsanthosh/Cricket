#include "cl/physics/ball_physics.hpp"

#include <algorithm>
#include <cmath>

namespace cl::physics {

namespace {

constexpr double kPi = 3.14159265358979323846;

bool is_spin_style(cl::core::BowlingStyle s) noexcept {
    return s == cl::core::BowlingStyle::OffSpin ||
           s == cl::core::BowlingStyle::LeftArmOrth ||
           s == cl::core::BowlingStyle::WristSpin ||
           s == cl::core::BowlingStyle::LeftArmWrist;
}

bool ratings_finite(const cl::core::PlayerRatings& r) noexcept {
    return std::isfinite(r.bowl_speed_kph);
}

bool state_finite(const cl::core::PlayerDynamicState& st) noexcept {
    return std::isfinite(st.current_form) &&
           std::isfinite(st.fatigue) &&
           std::isfinite(st.comfort_vs_pace) &&
           std::isfinite(st.comfort_vs_spin);
}

bool pitch_valid(const PitchConditionState& p) noexcept {
    if (p.ball_size < 1 || p.ball_size > 3) return false;
    if (p.ball_age_balls < 0) return false;
    if (p.boundary_m.straight_m <= 0 || p.boundary_m.square_m <= 0) return false;
    if (!std::isfinite(p.hardness) || !std::isfinite(p.grass_cover) || !std::isfinite(p.moisture)) {
        return false;
    }
    for (const auto& z : p.zones) {
        if (!std::isfinite(z.wear_01) || !std::isfinite(z.rough_01) || !std::isfinite(z.crack_01)) {
            return false;
        }
        if (z.deliveries_pitched < 0) return false;
    }
    return true;
}

std::size_t zone_index(cl::core::PitchZone z) noexcept {
    return static_cast<std::size_t>(z) % 4;
}

double line_to_target_y(cl::core::LineZone l) noexcept {
    switch (l) {
        case cl::core::LineZone::WideOff:  return  0.55;
        case cl::core::LineZone::OffStump: return  0.14;
        case cl::core::LineZone::Middle:   return  0.00;
        case cl::core::LineZone::LegStump: return -0.14;
        case cl::core::LineZone::WideLeg:  return -0.55;
    }
    return 0.0;
}

double pitch_zone_bounce_frac(cl::core::PitchZone z) noexcept {
    switch (z) {
        case cl::core::PitchZone::FullYorker:   return 0.90;
        case cl::core::PitchZone::GoodLength:   return 0.72;
        case cl::core::PitchZone::BackOfLength: return 0.57;
        case cl::core::PitchZone::Short:        return 0.43;
    }
    return 0.72;
}

std::string format_fixed_1(double v) {
    const double rounded = std::round(v * 10.0) / 10.0;
    const std::int64_t tenths = static_cast<std::int64_t>(std::llround(rounded * 10.0));
    const std::int64_t abs_tenths = (tenths < 0) ? -tenths : tenths;
    const std::string sign = (tenths < 0) ? "-" : "";
    return sign + std::to_string(abs_tenths / 10) + "." + std::to_string(abs_tenths % 10);
}

DeliveryPhysicsResult make_invalid(std::string key, std::string msg) {
    DeliveryPhysicsResult r;
    r.is_valid_input = false;
    r.error_key = std::move(key);
    r.error_message = std::move(msg);
    return r;
}

double normalize_angle(double deg) noexcept {
    double a = std::fmod(deg, 360.0);
    if (a < 0.0) a += 360.0;
    return a;
}

std::string timing_label_from_delta(double delta_ms) {
    const double ad = std::fabs(delta_ms);
    if (ad <= 18.0) return "TIMING_PERFECT";
    if (ad <= 42.0) return "TIMING_GOOD";
    return (delta_ms < 0.0) ? "TIMING_EARLY" : "TIMING_LATE";
}

} // namespace

std::string_view to_string(DeliveryVariation v) noexcept {
    switch (v) {
        case DeliveryVariation::Stock:         return "stock";
        case DeliveryVariation::InSwing:       return "in_swing";
        case DeliveryVariation::OutSwing:      return "out_swing";
        case DeliveryVariation::Seam:          return "seam";
        case DeliveryVariation::SlowerCutter:  return "slower_cutter";
        case DeliveryVariation::Yorker:        return "yorker";
        case DeliveryVariation::Bouncer:       return "bouncer";
        case DeliveryVariation::OffBreak:      return "off_break";
        case DeliveryVariation::TopSpin:       return "top_spin";
        case DeliveryVariation::GooglyArmBall: return "googly_arm_ball";
    }
    return "stock";
}

PitchConditionState BallPhysicsKernel::make_initial_pitch_state(
    cl::core::PitchProfile profile,
    cl::core::BoundaryDimensions boundary_m,
    std::int32_t ball_size) {
    PitchConditionState st;
    st.profile = profile;
    st.boundary_m = boundary_m;
    st.ball_size = std::clamp(ball_size, 1, 3);
    st.ball_age_balls = 0;
    switch (profile) {
        case cl::core::PitchProfile::GreenSeam:
            st.hardness = 0.62f;
            st.grass_cover = 0.80f;
            st.moisture = 0.55f;
            break;
        case cl::core::PitchProfile::FlatRoad:
            st.hardness = 0.80f;
            st.grass_cover = 0.10f;
            st.moisture = 0.12f;
            break;
        case cl::core::PitchProfile::SpinTurner:
            st.hardness = 0.42f;
            st.grass_cover = 0.15f;
            st.moisture = 0.18f;
            break;
        case cl::core::PitchProfile::Balanced:
            st.hardness = 0.58f;
            st.grass_cover = 0.35f;
            st.moisture = 0.25f;
            break;
    }
    return st;
}

void BallPhysicsKernel::update_pitch_wear(PitchConditionState& state,
                                          cl::core::PitchZone zone,
                                          DeliveryVariation variation) noexcept {
    auto& zw = state.zones[zone_index(zone)];
    const float base_wear = (state.profile == cl::core::PitchProfile::SpinTurner) ? 0.012f
                            : (state.profile == cl::core::PitchProfile::FlatRoad) ? 0.005f
                                                                                  : 0.008f;
    const float var_bonus = (variation == DeliveryVariation::Seam ||
                             variation == DeliveryVariation::Bouncer ||
                             variation == DeliveryVariation::OffBreak ||
                             variation == DeliveryVariation::GooglyArmBall)
                                ? 0.004f
                                : 0.0f;
    zw.wear_01 = std::clamp(zw.wear_01 + base_wear + var_bonus, 0.0f, 1.0f);
    zw.rough_01 = std::clamp(zw.rough_01 + (base_wear * 0.90f + var_bonus), 0.0f, 1.0f);
    if (zw.wear_01 > 0.25f) {
        zw.crack_01 = std::clamp(zw.crack_01 + base_wear * 0.65f, 0.0f, 1.0f);
    }
    ++zw.deliveries_pitched;
    ++state.ball_age_balls;
}

double BallPhysicsKernel::boundary_distance_for_angle(const cl::core::BoundaryDimensions& b,
                                                      double shot_angle_deg) noexcept {
    const double rad = normalize_angle(shot_angle_deg) * (kPi / 180.0);
    const double s = std::fabs(std::cos(rad)); // 1 straight, 0 square
    return static_cast<double>(b.square_m) +
           (static_cast<double>(b.straight_m) - static_cast<double>(b.square_m)) * s;
}

DeliveryPhysicsResult BallPhysicsKernel::step_delivery_fixed(
    const DeliveryInput& delivery,
    const BatterActionInput& batter,
    const PitchConditionState& pitch_state,
    const FieldContext& field,
    cl::core::SeededRng& rng,
    double dt_sec) {
    // Strict numerical & input guards
    if (!std::isfinite(dt_sec) || dt_sec <= 0.0 || dt_sec > 0.1) {
        return make_invalid("PHYS_INVALID_DT", "Fixed timestep dt_sec must be finite and in (0, 0.1]");
    }
    if (!ratings_finite(delivery.bowler_ratings) || !ratings_finite(batter.batter_ratings) ||
        !state_finite(delivery.bowler_state) || !state_finite(batter.batter_state)) {
        return make_invalid("PHYS_NON_FINITE_INPUT", "Input ratings or dynamic state contain NaN/Inf");
    }
    if (!std::isfinite(delivery.effort_level) || delivery.effort_level < 0.0 || delivery.effort_level > 1.2) {
        return make_invalid("PHYS_INVALID_EFFORT", "effort_level must be finite and in [0, 1.2]");
    }
    if (!std::isfinite(field.boundary_protection_01) ||
        !std::isfinite(batter.preferred_shot_angle_deg) ||
        batter.balls_faced_this_innings < 0) {
        return make_invalid("PHYS_INVALID_CONTEXT", "Invalid field or batter context");
    }
    if (!pitch_valid(pitch_state)) {
        return make_invalid("PHYS_INVALID_PITCH", "PitchConditionState contains invalid dimensions or NaN/Inf");
    }

    DeliveryPhysicsResult out;
    out.is_valid_input = true;
    out.dt_used_sec = dt_sec;
    out.actual_pitch_zone = delivery.target_pitch_zone;
    out.actual_line_zone  = delivery.target_line_zone;

    const bool spin = is_spin_style(delivery.bowling_style);
    const auto& br = delivery.bowler_ratings;
    const auto& btr = batter.batter_ratings;
    const auto& zw = pitch_state.zones[zone_index(delivery.target_pitch_zone)];

    // Fatigue & form effects (RL-SIM-03)
    const double fatigue_01 = std::clamp(static_cast<double>(delivery.bowler_state.fatigue) / 100.0, 0.0, 1.0);
    const double bowler_form = std::clamp(static_cast<double>(delivery.bowler_state.current_form) / 15.0, -1.0, 1.0);
    const double accuracy_eff = std::clamp(
        static_cast<double>(br.bowl_accuracy) * (1.0 - 0.22 * fatigue_01) + 4.0 * bowler_form, 5.0, 100.0);

    // Ball-size scaling (MCC 2026: Size 1 men, Size 2 women, Size 3 junior)
    const double size_speed_scale = (pitch_state.ball_size == 1) ? 1.00
                                  : (pitch_state.ball_size == 2) ? 0.90
                                                                 : 0.82;
    const double size_bounce_scale = (pitch_state.ball_size == 1) ? 1.00
                                   : (pitch_state.ball_size == 2) ? 0.96
                                                                  : 0.92;

    // Speed calculation
    double base_kph = (br.bowl_speed_kph > 0.0) ? br.bowl_speed_kph : (spin ? 86.0 : 132.0);
    base_kph *= size_speed_scale * std::clamp(delivery.effort_level, 0.4, 1.05);
    base_kph *= (1.0 - 0.07 * fatigue_01);
    if (delivery.variation == DeliveryVariation::SlowerCutter) base_kph *= 0.84;
    if (delivery.variation == DeliveryVariation::Bouncer) base_kph *= 1.03;
    const double speed_jitter = (rng.next_double() - 0.5) * 4.0;
    out.release_speed_kph = std::clamp(base_kph + speed_jitter, 65.0, 160.0);
    out.impact_speed_kph  = out.release_speed_kph * (spin ? 0.89 : 0.86);

    // Ball age: conventional swing drops after ~45 balls; reverse/scuff seam & spin grip rise.
    const double age_01 = std::clamp(static_cast<double>(pitch_state.ball_age_balls) / 120.0, 0.0, 1.0);
    const double new_ball_factor = std::clamp(1.0 - 1.2 * age_01, 0.15, 1.0);
    const double reverse_factor = (out.release_speed_kph >= 134.0 && age_01 >= 0.45)
                                      ? std::clamp((age_01 - 0.45) * 1.4, 0.0, 0.75)
                                      : 0.0;

    // Pitch profile multipliers (authentic surface separation, preserving >1.8x spin turn ratio)
    double profile_swing = 1.0, profile_seam = 1.0, profile_spin = 1.0, profile_bounce = 1.0, profile_flat = 0.0;
    switch (pitch_state.profile) {
        case cl::core::PitchProfile::GreenSeam:
            profile_swing = 1.32; profile_seam = 1.44; profile_spin = 0.78; profile_bounce = 1.06; profile_flat = -0.025;
            break;
        case cl::core::PitchProfile::FlatRoad:
            profile_swing = 0.72; profile_seam = 0.66; profile_spin = 0.70; profile_bounce = 0.98; profile_flat = 0.032;
            break;
        case cl::core::PitchProfile::SpinTurner:
            profile_swing = 0.84; profile_seam = 0.84; profile_spin = 1.48; profile_bounce = 0.95; profile_flat = -0.015;
            break;
        case cl::core::PitchProfile::Balanced:
            profile_swing = 1.00; profile_seam = 1.00; profile_spin = 1.00; profile_bounce = 1.00; profile_flat = 0.000;
            break;
    }

    // Swing, seam, spin movement (degrees) — strictly tied to ratings, pitch, wear, ball age
    if (!spin) {
        const double swing_skill = static_cast<double>(br.bowl_swing) / 100.0;
        const double seam_skill  = static_cast<double>(br.bowl_seam) / 100.0;
        double var_swing = (delivery.variation == DeliveryVariation::InSwing ||
                            delivery.variation == DeliveryVariation::OutSwing) ? 1.30 : 1.0;
        double var_seam  = (delivery.variation == DeliveryVariation::Seam ||
                            delivery.variation == DeliveryVariation::SlowerCutter) ? 1.35 : 1.0;
        const double sign = (delivery.variation == DeliveryVariation::InSwing) ? -1.0
                          : (delivery.variation == DeliveryVariation::OutSwing) ? 1.0
                          : (rng.chance(0.5) ? 1.0 : -1.0);
        const double env_swing = 0.65 + 0.55 * static_cast<double>(pitch_state.moisture) +
                                 0.30 * static_cast<double>(pitch_state.grass_cover);
        out.swing_deg = sign * swing_skill * 2.6 * profile_swing * env_swing *
                        (new_ball_factor + reverse_factor) * var_swing * (0.75 + 0.5 * rng.next_double());
        out.seam_deg  = (rng.chance(0.5) ? 1.0 : -1.0) * seam_skill * 2.2 * profile_seam *
                        (0.60 + 0.50 * static_cast<double>(pitch_state.grass_cover) + 0.60 * zw.crack_01) *
                        var_seam * (0.65 + 0.7 * rng.next_double());
        out.spin_turn_deg = 0.0;
    } else {
        const double spin_skill = static_cast<double>(br.bowl_spin_turn) / 100.0;
        const double var_spin = (delivery.variation == DeliveryVariation::OffBreak ||
                                 delivery.variation == DeliveryVariation::GooglyArmBall) ? 1.25 : 1.0;
        const double sign = (delivery.variation == DeliveryVariation::GooglyArmBall) ? -1.0 : 1.0;
        out.swing_deg = 0.0;
        out.seam_deg  = 0.0;
        out.spin_turn_deg = sign * spin_skill * 3.8 * profile_spin *
                            (0.65 + 0.45 * age_01 + 0.65 * static_cast<double>(zw.rough_01) +
                             0.30 * static_cast<double>(zw.wear_01)) *
                            var_spin * (0.72 + 0.56 * rng.next_double());
    }

    // Bounce height at popping crease (meters)
    const double base_bounce = (delivery.target_pitch_zone == cl::core::PitchZone::FullYorker) ? 0.14
                             : (delivery.target_pitch_zone == cl::core::PitchZone::GoodLength) ? 0.72
                             : (delivery.target_pitch_zone == cl::core::PitchZone::BackOfLength) ? 1.15
                                                                                                 : 1.56;
    const double uneven = (rng.next_double() - 0.5) * 0.24 * static_cast<double>(zw.crack_01);
    out.bounce_height_m = std::clamp(
        (base_bounce * (0.75 + 0.45 * static_cast<double>(pitch_state.hardness)) * profile_bounce + uneven) *
            size_bounce_scale,
        0.05, 2.35);

    // Fixed-timestep trajectory integration (compact keyframe storage <= kMaxSamples)
    const double speed_mps = std::max(12.0, out.release_speed_kph / 3.6);
    const double bounce_x = kPitchLengthM * pitch_zone_bounce_frac(delivery.target_pitch_zone);
    const double y0 = line_to_target_y(delivery.target_line_zone);
    const double z0 = spin ? 1.90 : 2.08;
    const double t_total = kPitchLengthM / speed_mps;
    const double t_bounce = bounce_x / speed_mps;

    const std::int32_t expected_steps = std::clamp(static_cast<std::int32_t>(std::ceil(t_total / dt_sec)), 2, 2400);
    const std::int32_t sample_stride = std::max(1, expected_steps / static_cast<std::int32_t>(kMaxSamples - 2));
    out.trajectory_samples.reserve(kMaxSamples);

    const double lat_swing_m = std::tan(out.swing_deg * (kPi / 180.0)) * bounce_x;
    const double lat_post_m  = std::tan((out.seam_deg + out.spin_turn_deg) * (kPi / 180.0)) *
                               (kPitchLengthM - bounce_x);

    double t = 0.0;
    std::int32_t steps = 0;
    out.trajectory_samples.push_back({0.0, 0.0, y0, z0});
    while (t < t_total && steps < 2400) {
        t = std::min(t_total, t + dt_sec);
        ++steps;
        const double x = speed_mps * t;
        double y = y0;
        double z = 0.0;
        if (t <= t_bounce) {
            const double u = (t_bounce > 0.0) ? (t / t_bounce) : 1.0;
            y = y0 + lat_swing_m * u * u;
            z = std::max(0.0, z0 * (1.0 - u * u));
        } else {
            const double u = (t_total > t_bounce) ? ((t - t_bounce) / (t_total - t_bounce)) : 1.0;
            y = y0 + lat_swing_m + lat_post_m * u;
            z = std::max(0.0, out.bounce_height_m * (1.0 - 0.35 * (1.0 - u) * (1.0 - u)));
        }
        if ((steps % sample_stride == 0 && out.trajectory_samples.size() + 1 < kMaxSamples) ||
            t >= t_total) {
            out.trajectory_samples.push_back({t, std::min(kPitchLengthM, x), y, z});
        }
    }
    out.sim_steps = steps;

    // Extra legality candidates driven by bowler accuracy & fatigue (physics proposes!)
    const double err_spread = (100.0 - accuracy_eff) / 100.0;
    const double no_ball_prob = std::clamp(0.008 + 0.025 * err_spread * (spin ? 0.5 : 1.0), 0.004, 0.05);
    const double wide_prob = std::clamp(
        ((delivery.target_line_zone == cl::core::LineZone::WideOff ||
          delivery.target_line_zone == cl::core::LineZone::WideLeg)
             ? 0.110
             : 0.029) +
            0.038 * err_spread,
        0.015, 0.16);

    if (rng.chance(no_ball_prob)) {
        out.candidate_extra = cl::core::ExtraType::NoBall;
    } else if (rng.chance(wide_prob)) {
        out.candidate_extra = cl::core::ExtraType::Wide;
        out.candidate_extra_runs = 0; // base penalty handled by m02_rules_engine
        out.why_card.primary_cause_key = loc::kWhyExtraWideLine;
        out.why_card.pitch_zone = delivery.target_pitch_zone;
        out.why_card.timing_label = "TIMING_NA";
        out.why_card.ball_movement_deg = static_cast<float>(std::fabs(out.swing_deg) +
                                                            std::fabs(out.seam_deg) +
                                                            std::fabs(out.spin_turn_deg));
        out.why_card.batter_comfort_pct = static_cast<float>(
            spin ? batter.batter_state.comfort_vs_spin : batter.batter_state.comfort_vs_pace);
        out.why_card.summary_tokens["accuracy_eff"] = format_fixed_1(accuracy_eff);
        return out;
    }

    // Batter comfort, settling-in curve (CL-06), form, and intent risk
    const double settle_bonus = std::min(16.0, static_cast<double>(batter.balls_faced_this_innings) * 0.9);
    const double base_comfort = static_cast<double>(
        spin ? batter.batter_state.comfort_vs_spin : batter.batter_state.comfort_vs_pace);
    const double effective_comfort = std::clamp(base_comfort + settle_bonus, 15.0, 100.0);
    const double bat_skill = spin
                               ? (0.55 * btr.bat_spin + 0.30 * btr.bat_timing + 0.15 * btr.bat_temperament)
                               : (0.55 * btr.bat_pace + 0.30 * btr.bat_timing + 0.15 * btr.bat_temperament);
    const double batter_form = std::clamp(static_cast<double>(batter.batter_state.current_form) / 15.0, -1.0, 1.0);
    const double total_movement = std::fabs(out.swing_deg) + std::fabs(out.seam_deg) + std::fabs(out.spin_turn_deg);

    double intent_risk = 0.25, intent_power = 0.62, timing_spread = 28.0;
    switch (batter.intent) {
        case cl::core::BatIntent::Defend: intent_risk = 0.16; intent_power = 0.35; timing_spread = 22.0; break;
        case cl::core::BatIntent::Rotate: intent_risk = 0.34; intent_power = 0.62; timing_spread = 32.0; break;
        case cl::core::BatIntent::Attack: intent_risk = 0.68; intent_power = 1.12; timing_spread = 52.0; break;
    }

    // Timing delta (ms) shrinks as comfort, settling-in & skill rise; grows with movement & intent risk.
    const double skill_edge = (bat_skill - (spin ? static_cast<double>(br.bowl_accuracy) * 0.78
                                                 : static_cast<double>(br.bowl_accuracy) * 0.78)) / 100.0;
    const double comfort_scale = 1.25 - 0.55 * (effective_comfort / 100.0);
    const double movement_penalty = 1.0 + 0.065 * total_movement;
    const double raw_u = (rng.next_double() + rng.next_double() - 1.0); // Triangular [-1, 1]
    out.timing_delta_ms = std::clamp(
        raw_u * timing_spread * comfort_scale * movement_penalty * (1.0 - 0.18 * batter_form),
        -110.0, 110.0);

    // Contact quality [0..100]
    const double base_contact = 53.5 + 26.0 * skill_edge + 12.0 * (effective_comfort / 100.0) +
                                100.0 * profile_flat - 1.95 * total_movement -
                                0.48 * std::fabs(out.timing_delta_ms) +
                                5.0 * batter_form - 7.0 * static_cast<double>(zw.crack_01) * rng.next_double();
    out.contact_quality = std::clamp(base_contact, 0.0, 100.0);

    // Shot angle & boundary interpolation
    const double chosen_angle = (batter.preferred_shot_angle_deg >= 0.0)
                                    ? normalize_angle(batter.preferred_shot_angle_deg)
                                    : rng.next_double() * 360.0;
    out.shot_angle_deg = chosen_angle;
    out.boundary_at_angle_m = boundary_distance_for_angle(pitch_state.boundary_m, chosen_angle);

    // Resolve contact outcome -> runs / edges / wickets (physics proposes!)
    const bool beaten = (out.contact_quality < (20.5 + 11.0 * intent_risk));
    const bool edged  = (!beaten && out.contact_quality < (32.0 + 12.0 * intent_risk) && total_movement >= 1.1);
    double fielder_margin_ms = 0.0;

    if (beaten) {
        out.edge_type = ContactEdgeType::None;
        const bool stump_line = (delivery.target_line_zone == cl::core::LineZone::OffStump ||
                                 delivery.target_line_zone == cl::core::LineZone::Middle ||
                                 delivery.target_line_zone == cl::core::LineZone::LegStump);
        const bool full_or_good = (delivery.target_pitch_zone == cl::core::PitchZone::FullYorker ||
                                   delivery.target_pitch_zone == cl::core::PitchZone::GoodLength);
        if (stump_line && full_or_good && rng.chance(0.28 + 0.14 * intent_risk)) {
            out.candidate_dismissal = rng.chance(0.62) ? cl::core::DismissalType::Bowled
                                                       : cl::core::DismissalType::Lbw;
        } else if (spin && batter.intent == cl::core::BatIntent::Attack && rng.chance(0.08)) {
            out.candidate_dismissal = cl::core::DismissalType::Stumped;
            fielder_margin_ms = -15.0 - 45.0 * rng.next_double();
        } else if (rng.chance(0.22)) {
            out.candidate_extra = (out.candidate_extra == cl::core::ExtraType::NoBall)
                                      ? cl::core::ExtraType::NoBall
                                      : (rng.chance(0.42) ? cl::core::ExtraType::Bye : cl::core::ExtraType::LegBye);
            out.candidate_extra_runs = rng.chance(0.85) ? 1 : 2;
        }
    } else if (edged) {
        out.edge_type = (out.contact_quality < 29.0) ? ContactEdgeType::Thin : ContactEdgeType::Thick;
        out.is_in_air = true;
        out.distance_m = 6.0 + 18.0 * rng.next_double();
        const double catch_p = 0.18 + 0.10 * intent_risk;
        if (rng.chance(catch_p)) {
            out.candidate_dismissal = cl::core::DismissalType::Caught;
            fielder_margin_ms = 25.0 + 80.0 * rng.next_double();
        } else {
            out.candidate_runs_off_bat = rng.chance(0.32) ? 4 : (rng.chance(0.55) ? 1 : 0);
            if (out.candidate_runs_off_bat == 4) {
                out.distance_m = out.boundary_at_angle_m + 3.0;
                out.crossed_boundary = true;
                out.candidate_is_boundary_4 = true;
            }
        }
    } else {
        // Clean contact -> compute shot carry & runs
        const double power_norm = static_cast<double>(btr.bat_power) / 100.0;
        const double q_norm = out.contact_quality / 100.0;
        const double dist_raw = (10.0 + 94.0 * q_norm * (0.45 + 0.55 * power_norm)) * intent_power;
        out.distance_m = std::clamp(dist_raw + (rng.next_double() - 0.35) * 18.0, 2.0, 118.0);
        out.is_in_air = (batter.intent == cl::core::BatIntent::Attack && rng.chance(0.60 + 0.20 * (1.0 - q_norm)));
        out.crossed_boundary = (out.distance_m >= out.boundary_at_angle_m);

        if (out.is_in_air && out.contact_quality < 60.0 && !out.crossed_boundary &&
            rng.chance(0.06 + 0.09 * static_cast<double>(field.boundary_protection_01))) {
            out.edge_type = ContactEdgeType::TopEdge;
            out.candidate_dismissal = cl::core::DismissalType::Caught;
            fielder_margin_ms = 18.0 + 75.0 * rng.next_double();
        } else if (out.crossed_boundary) {
            if (out.is_in_air && out.distance_m >= out.boundary_at_angle_m + 1.5 &&
                out.contact_quality >= 54.0) {
                out.candidate_runs_off_bat = 6;
                out.candidate_is_boundary_6 = true;
            } else {
                out.candidate_runs_off_bat = 4;
                out.candidate_is_boundary_4 = true;
            }
        } else {
            const double stop_factor = field.is_powerplay ? 0.85 : (0.95 + 0.20 * static_cast<double>(field.boundary_protection_01));
            const double run_metric = (out.distance_m / std::max(1.0, out.boundary_at_angle_m)) / stop_factor;
            // Grounded piercing drives through gaps yield realistic 4s; mid-range shots yield 1s/2s/dots.
            if (batter.intent != cl::core::BatIntent::Defend && out.contact_quality >= 54.0 &&
                run_metric >= 0.50 && rng.chance(field.is_powerplay ? 0.44 : 0.30)) {
                out.candidate_runs_off_bat = 4;
                out.candidate_is_boundary_4 = true;
                out.distance_m = out.boundary_at_angle_m + 2.0;
                out.crossed_boundary = true;
            } else if (run_metric >= 0.76) {
                out.candidate_runs_off_bat = rng.chance(0.18) ? 3 : 2;
            } else if (run_metric >= 0.36) {
                out.candidate_runs_off_bat = (batter.intent == cl::core::BatIntent::Defend && rng.chance(0.62)) ? 0 : 1;
            } else {
                out.candidate_runs_off_bat = 0;
            }
            if (!out.candidate_is_boundary_4 && out.candidate_runs_off_bat > 0 && rng.chance(0.025)) {
                out.candidate_is_misfield = true;
                out.candidate_runs_off_bat += 1;
            } else if (!out.candidate_is_boundary_4 && out.candidate_runs_off_bat > 0 && rng.chance(0.012)) {
                out.candidate_overthrow_runs = 1;
            }
            if (!out.candidate_is_boundary_4 && out.candidate_runs_off_bat >= 1 &&
                batter.intent != cl::core::BatIntent::Defend && rng.chance(0.0050)) {
                out.candidate_dismissal = cl::core::DismissalType::RunOut;
                out.candidate_batters_crossed = rng.chance(0.5);
                fielder_margin_ms = -20.0 - 40.0 * rng.next_double();
            }
        }
    }

    // Build physically derived WhyItHappenedRecord (CL-03) — strictly from computed telemetry!
    auto& wc = out.why_card;
    wc.pitch_zone = out.actual_pitch_zone;
    wc.timing_label = timing_label_from_delta(out.timing_delta_ms);
    wc.ball_movement_deg = static_cast<float>(total_movement);
    wc.batter_comfort_pct = static_cast<float>(effective_comfort);
    wc.shot_risk_factor = static_cast<float>(intent_risk);
    wc.fielder_reflex_margin_ms = static_cast<float>(fielder_margin_ms);

    const double abs_swing = std::fabs(out.swing_deg);
    const double abs_seam  = std::fabs(out.seam_deg);
    const double abs_turn  = std::fabs(out.spin_turn_deg);

    if (out.candidate_extra == cl::core::ExtraType::NoBall) {
        wc.primary_cause_key = loc::kWhyExtraNoBall;
    } else if (out.candidate_dismissal == cl::core::DismissalType::RunOut) {
        wc.primary_cause_key = loc::kWhyRunOutRisk;
    } else if (out.candidate_dismissal == cl::core::DismissalType::Stumped) {
        wc.primary_cause_key = loc::kWhyStumpedReach;
    } else if (out.candidate_dismissal == cl::core::DismissalType::Caught && edged) {
        wc.primary_cause_key = loc::kWhyEdgedMovement;
    } else if (out.candidate_dismissal == cl::core::DismissalType::Caught) {
        wc.primary_cause_key = loc::kWhySharpCatch;
    } else if (beaten) {
        if (abs_turn >= abs_swing && abs_turn >= abs_seam && abs_turn >= 0.8) {
            wc.primary_cause_key = loc::kWhyBeatenTurn;
        } else if (abs_seam >= abs_swing && abs_seam >= 0.6) {
            wc.primary_cause_key = loc::kWhyBeatenSeam;
        } else if (abs_swing >= 0.6) {
            wc.primary_cause_key = loc::kWhyBeatenSwing;
        } else if (out.bounce_height_m >= 1.35 || out.bounce_height_m <= 0.25) {
            wc.primary_cause_key = loc::kWhyBeatenBounce;
        } else {
            wc.primary_cause_key = loc::kWhyMistimedAttack;
        }
    } else if (out.candidate_is_boundary_4 || out.candidate_is_boundary_6) {
        wc.primary_cause_key = loc::kWhyBoundaryClear;
    } else if (out.candidate_runs_off_bat > 0) {
        wc.primary_cause_key = (out.contact_quality >= 75.0) ? loc::kWhyCleanMiddle : loc::kWhyRotatedGap;
    } else {
        wc.primary_cause_key = (batter.intent == cl::core::BatIntent::Defend) ? loc::kWhySolidDefense
                                                                              : loc::kWhySafeDot;
    }

    wc.summary_tokens["speed_kph"] = format_fixed_1(out.release_speed_kph);
    wc.summary_tokens["movement_deg"] = format_fixed_1(total_movement);
    wc.summary_tokens["timing_ms"] = format_fixed_1(out.timing_delta_ms);
    wc.summary_tokens["contact_q"] = format_fixed_1(out.contact_quality);
    wc.summary_tokens["distance_m"] = format_fixed_1(out.distance_m);
    wc.summary_tokens["wear_pct"] = format_fixed_1(static_cast<double>(zw.wear_01) * 100.0);

    return out;
}

} // namespace cl::physics
