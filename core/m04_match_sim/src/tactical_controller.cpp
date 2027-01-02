#include "cl/match/tactical_controller.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace cl::match {

namespace {

bool is_spin_style(cl::core::BowlingStyle s) noexcept {
    return s == cl::core::BowlingStyle::OffSpin ||
           s == cl::core::BowlingStyle::LeftArmOrth ||
           s == cl::core::BowlingStyle::WristSpin ||
           s == cl::core::BowlingStyle::LeftArmWrist;
}

double batter_attack_rating(const cl::core::PlayerRatings& r) noexcept {
    return 0.45 * static_cast<double>(r.bat_power) +
           0.35 * static_cast<double>(r.bat_timing) +
           0.20 * static_cast<double>(0.5 * (r.bat_pace + r.bat_spin));
}

double player_batting_nom_score(const cl::core::Player& p) noexcept {
    const auto& r = p.ratings;
    return 0.30 * r.bat_pace + 0.25 * r.bat_spin + 0.25 * r.bat_power + 0.20 * r.bat_timing;
}

double player_bowling_nom_score(const cl::core::Player& p) noexcept {
    if (p.bowling_style == cl::core::BowlingStyle::None) return -1.0;
    const auto& r = p.ratings;
    return 0.40 * r.bowl_accuracy + 0.35 * r.bowl_death +
           0.15 * std::max(r.bowl_seam, r.bowl_spin_turn) + 0.10 * r.bowl_swing;
}

} // namespace

TossDecision DefaultTacticalController::choose_toss_decision(const MatchPublicSnapshot& snapshot,
                                                             cl::core::SeededRng& rng) const {
    // Realistic T20 toss logic: green seamers / chases often bowl first; flat/spin turners often bat first.
    double bowl_prob = 0.52;
    switch (snapshot.pitch_profile) {
        case cl::core::PitchProfile::GreenSeam:  bowl_prob = 0.72; break;
        case cl::core::PitchProfile::SpinTurner: bowl_prob = 0.35; break;
        case cl::core::PitchProfile::FlatRoad:   bowl_prob = 0.58; break;
        case cl::core::PitchProfile::Balanced:   bowl_prob = 0.50; break;
    }
    return rng.chance(bowl_prob) ? TossDecision::Bowl : TossDecision::Bat;
}

cl::core::PlayerId DefaultTacticalController::choose_next_bowler(const MatchPublicSnapshot& snapshot,
                                                                 cl::core::SeededRng& rng) const {
    const double progress = (snapshot.max_legal_balls > 0)
                                ? static_cast<double>(snapshot.legal_balls) /
                                      static_cast<double>(snapshot.max_legal_balls)
                                : 0.0;
    const bool is_death = (!snapshot.is_super_over && progress >= 0.75);
    const bool is_pp = snapshot.is_powerplay;
    const bool spin_friendly = (snapshot.pitch_profile == cl::core::PitchProfile::SpinTurner ||
                                snapshot.good_length_wear_01 >= 0.25f);

    double best_score = -1e9;
    cl::core::PlayerId best_id;

    for (const auto& opt : snapshot.bowling_options) {
        if (!opt.eligible_this_over) continue;
        const bool spin = is_spin_style(opt.bowling_style);
        const bool can_bowl_real = (opt.bowling_style != cl::core::BowlingStyle::None);
        double score = can_bowl_real ? 40.0 : 0.0;
        score += 0.55 * static_cast<double>(opt.bowl_accuracy);
        score -= 0.28 * static_cast<double>(opt.fatigue);

        if (is_death) {
            score += 0.65 * static_cast<double>(opt.bowl_death);
            if (!spin) score += 10.0;
        } else if (is_pp) {
            score += 0.40 * static_cast<double>(std::max(opt.bowl_swing, opt.bowl_seam));
            if (spin && snapshot.pitch_profile == cl::core::PitchProfile::GreenSeam) score -= 12.0;
        } else {
            if (spin && spin_friendly) score += 18.0 + 0.30 * static_cast<double>(opt.bowl_spin_turn);
            else if (spin) score += 8.0 + 0.18 * static_cast<double>(opt.bowl_spin_turn);
            else score += 0.20 * static_cast<double>(opt.bowl_seam);
        }

        // Tiny deterministic jitter so identical bowlers rotate naturally.
        score += rng.next_double() * 3.5;

        if (score > best_score) {
            best_score = score;
            best_id = opt.player_id;
        }
    }
    return best_id;
}

CaptainDeliveryCommand DefaultTacticalController::choose_delivery_command(
    const MatchPublicSnapshot& snapshot,
    cl::core::SeededRng& rng) const {
    CaptainDeliveryCommand cmd;

    const double progress = (snapshot.max_legal_balls > 0)
                                ? static_cast<double>(snapshot.legal_balls) /
                                      static_cast<double>(snapshot.max_legal_balls)
                                : 0.0;
    const std::int32_t wickets_in_hand = std::max(0, snapshot.max_wickets - snapshot.total_wickets);
    const double bat_pwr = batter_attack_rating(snapshot.striker_ratings);
    const bool is_tail = (bat_pwr < 50.0);
    const bool is_death = (!snapshot.is_super_over && progress >= 0.75);

    // --- Batting intent decision (strictly public snapshot) ---
    if (snapshot.is_free_hit_active) {
        cmd.bat_intent = is_tail ? cl::core::BatIntent::Rotate : cl::core::BatIntent::Attack;
        cmd.batting_reason_key = loc::kTacFreeHitAttack;
    } else if (snapshot.is_super_over) {
        cmd.bat_intent = rng.chance(0.76) ? cl::core::BatIntent::Attack : cl::core::BatIntent::Rotate;
        cmd.batting_reason_key = loc::kTacDeathSurge;
    } else if (is_tail && wickets_in_hand <= 2 && progress < 0.85) {
        cmd.bat_intent = rng.chance(0.68) ? cl::core::BatIntent::Defend : cl::core::BatIntent::Rotate;
        cmd.batting_reason_key = loc::kTacTailProtect;
    } else if (snapshot.target_runs.has_value() && snapshot.required_run_rate > 10.5) {
        const double p_atk = std::clamp(0.42 + (snapshot.required_run_rate - 10.5) * 0.06, 0.35, 0.82);
        cmd.bat_intent = rng.chance(p_atk) ? cl::core::BatIntent::Attack
                       : (rng.chance(0.80) ? cl::core::BatIntent::Rotate : cl::core::BatIntent::Defend);
        cmd.batting_reason_key = loc::kTacChasePressure;
    } else if (wickets_in_hand <= 4 && progress < 0.72) {
        cmd.bat_intent = rng.chance(0.42) ? cl::core::BatIntent::Defend
                       : (rng.chance(0.84) ? cl::core::BatIntent::Rotate : cl::core::BatIntent::Attack);
        cmd.batting_reason_key = loc::kTacDefendCollapse;
    } else if (is_death && wickets_in_hand >= 3) {
        const double p_atk = (bat_pwr >= 70.0) ? 0.62 : 0.45;
        cmd.bat_intent = rng.chance(p_atk) ? cl::core::BatIntent::Attack
                       : (rng.chance(0.85) ? cl::core::BatIntent::Rotate : cl::core::BatIntent::Defend);
        cmd.batting_reason_key = loc::kTacDeathSurge;
    } else if (snapshot.striker_balls_faced < 6) {
        const double p_def = snapshot.is_powerplay ? 0.25 : 0.34;
        const double p_atk = snapshot.is_powerplay ? 0.24 : 0.14;
        const double u = rng.next_double();
        cmd.bat_intent = (u < p_def) ? cl::core::BatIntent::Defend
                       : (u < p_def + p_atk) ? cl::core::BatIntent::Attack
                                             : cl::core::BatIntent::Rotate;
        cmd.batting_reason_key = loc::kTacNewBatterSettle;
    } else if (snapshot.is_powerplay) {
        const double u = rng.next_double();
        cmd.bat_intent = (u < 0.38) ? cl::core::BatIntent::Attack
                       : (u < 0.80) ? cl::core::BatIntent::Rotate
                                    : cl::core::BatIntent::Defend;
        cmd.batting_reason_key = loc::kTacPowerplayPush;
    } else {
        const double p_atk = std::clamp(0.18 + (bat_pwr - 65.0) * 0.005, 0.12, 0.34);
        const double u = rng.next_double();
        cmd.bat_intent = (u < p_atk) ? cl::core::BatIntent::Attack
                       : (u < p_atk + 0.58) ? cl::core::BatIntent::Rotate
                                            : cl::core::BatIntent::Defend;
        cmd.batting_reason_key = loc::kTacRotateMiddle;
    }

    // --- Bowling plan decision ---
    const bool spin = is_spin_style(snapshot.current_bowler_style);
    if (spin) {
        cmd.bowler_effort_level = 0.82;
        cmd.target_pitch_zone = rng.chance(0.70) ? cl::core::PitchZone::GoodLength
                                                 : (rng.chance(0.65) ? cl::core::PitchZone::FullYorker
                                                                     : cl::core::PitchZone::BackOfLength);
        cmd.target_line_zone = rng.chance(0.45) ? cl::core::LineZone::OffStump
                             : (rng.chance(0.65) ? cl::core::LineZone::Middle : cl::core::LineZone::LegStump);
        if (snapshot.good_length_wear_01 >= 0.15f || snapshot.pitch_profile == cl::core::PitchProfile::SpinTurner) {
            cmd.variation = rng.chance(0.60) ? cl::physics::DeliveryVariation::OffBreak
                          : (rng.chance(0.50) ? cl::physics::DeliveryVariation::GooglyArmBall
                                              : cl::physics::DeliveryVariation::TopSpin);
            cmd.bowling_reason_key = loc::kTacBowlSpinWear;
        } else {
            cmd.variation = rng.chance(0.55) ? cl::physics::DeliveryVariation::Stock
                                             : cl::physics::DeliveryVariation::OffBreak;
            cmd.bowling_reason_key = loc::kTacBowlStockPlan;
        }
    } else if (is_death || snapshot.is_super_over) {
        cmd.bowler_effort_level = 0.94;
        if (rng.chance(0.48)) {
            cmd.target_pitch_zone = cl::core::PitchZone::FullYorker;
            cmd.target_line_zone = rng.chance(0.55) ? cl::core::LineZone::OffStump : cl::core::LineZone::Middle;
            cmd.variation = cl::physics::DeliveryVariation::Yorker;
            cmd.bowling_reason_key = loc::kTacBowlDeathYorker;
        } else {
            cmd.target_pitch_zone = rng.chance(0.65) ? cl::core::PitchZone::BackOfLength
                                                     : cl::core::PitchZone::GoodLength;
            cmd.target_line_zone = rng.chance(0.40) ? cl::core::LineZone::WideOff : cl::core::LineZone::OffStump;
            cmd.variation = cl::physics::DeliveryVariation::SlowerCutter;
            cmd.bowling_reason_key = loc::kTacBowlDeathCutter;
        }
    } else if (snapshot.is_powerplay && snapshot.ball_age_balls < 36) {
        cmd.bowler_effort_level = 0.90;
        cmd.target_pitch_zone = rng.chance(0.76) ? cl::core::PitchZone::GoodLength : cl::core::PitchZone::FullYorker;
        cmd.target_line_zone = rng.chance(0.60) ? cl::core::LineZone::OffStump : cl::core::LineZone::Middle;
        cmd.variation = rng.chance(0.45) ? cl::physics::DeliveryVariation::OutSwing
                      : (rng.chance(0.50) ? cl::physics::DeliveryVariation::InSwing
                                          : cl::physics::DeliveryVariation::Seam);
        cmd.bowling_reason_key = loc::kTacBowlSwingNew;
    } else {
        cmd.bowler_effort_level = 0.86;
        cmd.target_pitch_zone = rng.chance(0.60) ? cl::core::PitchZone::GoodLength
                              : (rng.chance(0.60) ? cl::core::PitchZone::BackOfLength : cl::core::PitchZone::Short);
        cmd.target_line_zone = rng.chance(0.50) ? cl::core::LineZone::OffStump
                             : (rng.chance(0.65) ? cl::core::LineZone::Middle : cl::core::LineZone::WideOff);
        cmd.variation = (cmd.target_pitch_zone == cl::core::PitchZone::Short)
                            ? cl::physics::DeliveryVariation::Bouncer
                            : (rng.chance(0.55) ? cl::physics::DeliveryVariation::Seam
                                                : cl::physics::DeliveryVariation::Stock);
        cmd.bowling_reason_key = loc::kTacBowlStockPlan;
    }

    return cmd;
}

cl::rules::SuperOverNomination DefaultTacticalController::nominate_super_over(
    const std::vector<cl::core::Player>& xi_players,
    const cl::core::SuperOverRules& rules,
    const std::set<cl::core::PlayerId>& prior_bowler_ids,
    const std::set<cl::core::PlayerId>& dismissed_batter_ids,
    cl::core::SeededRng& rng) const {
    cl::rules::SuperOverNomination nom;
    if (xi_players.empty()) return nom;

    std::vector<std::size_t> bat_order(xi_players.size());
    std::iota(bat_order.begin(), bat_order.end(), 0);
    std::sort(bat_order.begin(), bat_order.end(), [&](std::size_t a, std::size_t b) {
        const bool a_locked = rules.lock_dismissed_batters_on_repeat &&
                              dismissed_batter_ids.contains(xi_players[a].id);
        const bool b_locked = rules.lock_dismissed_batters_on_repeat &&
                              dismissed_batter_ids.contains(xi_players[b].id);
        if (a_locked != b_locked) return !a_locked;
        return player_batting_nom_score(xi_players[a]) > player_batting_nom_score(xi_players[b]);
    });

    const std::size_t pick_count = std::min<std::size_t>(3, bat_order.size());
    for (std::size_t i = 0; i < pick_count; ++i) {
        nom.batter_ids.push_back(xi_players[bat_order[i]].id);
    }

    double best_bowl = -1e9;
    cl::core::PlayerId best_bowler = xi_players.front().id;
    for (const auto& p : xi_players) {
        const bool locked = rules.lock_previous_bowler_on_repeat && prior_bowler_ids.contains(p.id);
        double score = player_bowling_nom_score(p);
        if (locked) score -= 1000.0;
        score += rng.next_double() * 0.5;
        if (score > best_bowl) {
            best_bowl = score;
            best_bowler = p.id;
        }
    }
    nom.bowler_id = best_bowler;
    return nom;
}

} // namespace cl::match
