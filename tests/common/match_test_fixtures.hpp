#pragma once

#include "cl/career/team_manager.hpp"
#include "cl/core/models.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace cl::test_fx {

inline std::string format_player_id(std::int32_t numeric_id) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "PL_%04d", numeric_id);
    return std::string(buf);
}

inline std::int32_t clamp_r(std::int32_t v) noexcept {
    return std::clamp(v, 5, 99);
}

inline cl::core::Player make_player(const std::string& id,
                                    cl::core::PrimaryRole role,
                                    cl::core::BowlingStyle bstyle,
                                    cl::core::BattingHand hand,
                                    bool overseas,
                                    std::int32_t bat_delta,
                                    std::int32_t bowl_delta) {
    cl::core::Player p;
    p.id = id;
    p.full_name = "Fictional " + id;
    p.display_name = id;
    p.gender_pool = cl::core::GenderPool::Men;
    p.nationality_code = overseas ? "OS1" : "DOM";
    p.is_overseas_in_default_league = overseas;
    p.age = 26;
    p.peak_age = 29;
    p.primary_role = role;
    p.batting_hand = hand;
    p.bowling_style = bstyle;
    p.cap_status = cl::core::CapStatus::Capped;
    p.base_price = 1000000;
    p.potential_ceiling = 85;
    p.clutch_rating = 72;

    auto& r = p.ratings;
    if (role == cl::core::PrimaryRole::Batter) {
        r.bat_pace = clamp_r(76 + bat_delta);
        r.bat_spin = clamp_r(74 + bat_delta);
        r.bat_power = clamp_r(75 + bat_delta);
        r.bat_timing = clamp_r(77 + bat_delta);
        r.bat_rotation = clamp_r(74 + bat_delta);
        r.bat_temperament = clamp_r(72 + bat_delta);
        r.bowl_speed_kph = (bstyle == cl::core::BowlingStyle::None) ? 0.0 : 88.0;
        r.bowl_accuracy = (bstyle == cl::core::BowlingStyle::None) ? 0 : 40;
    } else if (role == cl::core::PrimaryRole::Wicketkeeper) {
        r.bat_pace = clamp_r(72 + bat_delta);
        r.bat_spin = clamp_r(70 + bat_delta);
        r.bat_power = clamp_r(73 + bat_delta);
        r.bat_timing = clamp_r(72 + bat_delta);
        r.bat_rotation = clamp_r(70 + bat_delta);
        r.bat_temperament = clamp_r(70 + bat_delta);
        r.keeping = 84;
    } else if (role == cl::core::PrimaryRole::BattingAllRounder) {
        r.bat_pace = clamp_r(72 + bat_delta);
        r.bat_spin = clamp_r(70 + bat_delta);
        r.bat_power = clamp_r(78 + bat_delta);
        r.bat_timing = clamp_r(71 + bat_delta);
        r.bat_rotation = clamp_r(68 + bat_delta);
        r.bat_temperament = clamp_r(68 + bat_delta);
        r.bowl_speed_kph = (bstyle == cl::core::BowlingStyle::OffSpin || bstyle == cl::core::BowlingStyle::LeftArmOrth) ? 88.0 : 132.0;
        r.bowl_accuracy = clamp_r(68 + bowl_delta);
        r.bowl_swing = clamp_r(62 + bowl_delta);
        r.bowl_seam = clamp_r(65 + bowl_delta);
        r.bowl_spin_turn = clamp_r(66 + bowl_delta);
        r.bowl_death = clamp_r(65 + bowl_delta);
    } else if (role == cl::core::PrimaryRole::BowlingAllRounder) {
        r.bat_pace = clamp_r(56 + bat_delta);
        r.bat_spin = clamp_r(54 + bat_delta);
        r.bat_power = clamp_r(64 + bat_delta);
        r.bat_timing = clamp_r(55 + bat_delta);
        r.bat_rotation = clamp_r(52 + bat_delta);
        r.bat_temperament = clamp_r(54 + bat_delta);
        r.bowl_speed_kph = (bstyle == cl::core::BowlingStyle::OffSpin || bstyle == cl::core::BowlingStyle::LeftArmOrth) ? 89.0 : 138.0;
        r.bowl_accuracy = clamp_r(76 + bowl_delta);
        r.bowl_swing = clamp_r(70 + bowl_delta);
        r.bowl_seam = clamp_r(74 + bowl_delta);
        r.bowl_spin_turn = clamp_r(75 + bowl_delta);
        r.bowl_death = clamp_r(74 + bowl_delta);
    } else if (role == cl::core::PrimaryRole::PaceBowler) {
        r.bat_pace = clamp_r(30 + bat_delta);
        r.bat_spin = clamp_r(28 + bat_delta);
        r.bat_power = clamp_r(36 + bat_delta);
        r.bat_timing = clamp_r(29 + bat_delta);
        r.bat_rotation = clamp_r(26 + bat_delta);
        r.bat_temperament = clamp_r(38 + bat_delta);
        r.bowl_speed_kph = (bstyle == cl::core::BowlingStyle::Fast) ? 143.0 : 134.0;
        r.bowl_accuracy = clamp_r(79 + bowl_delta);
        r.bowl_swing = clamp_r(78 + bowl_delta);
        r.bowl_seam = clamp_r(80 + bowl_delta);
        r.bowl_death = clamp_r(79 + bowl_delta);
    } else { // SpinBowler
        r.bat_pace = clamp_r(32 + bat_delta);
        r.bat_spin = clamp_r(35 + bat_delta);
        r.bat_power = clamp_r(34 + bat_delta);
        r.bat_timing = clamp_r(32 + bat_delta);
        r.bat_rotation = clamp_r(30 + bat_delta);
        r.bat_temperament = clamp_r(40 + bat_delta);
        r.bowl_speed_kph = 88.5;
        r.bowl_accuracy = clamp_r(80 + bowl_delta);
        r.bowl_spin_turn = clamp_r(82 + bowl_delta);
        r.bowl_death = clamp_r(70 + bowl_delta);
    }
    r.field_reflex = 76;
    r.field_throw = 75;
    return p;
}

inline void register_fictional_xi_team(cl::career::TeamManager& mgr,
                                       const std::string& team_id,
                                       const std::string& code,
                                       std::int32_t bat_delta,
                                       std::int32_t bowl_delta,
                                       bool spin_heavy = false) {
    cl::core::Team t;
    t.id = team_id;
    t.name = "Team " + team_id;
    t.short_code = code;
    t.city = "Testville";
    if (!mgr.create_team(t).is_ok()) std::abort();

    cl::core::AuctionPreset ap;
    ap.min_squad = 11;
    ap.max_squad = 15;
    ap.max_overseas_squad = 4;

    const std::int32_t base_pid = static_cast<std::int32_t>((mgr.team_count() + 1) * 100);
    const auto p = [&](int idx, cl::core::PrimaryRole role, cl::core::BowlingStyle bs,
                       cl::core::BattingHand hand, bool os) {
        return make_player(format_player_id(base_pid + idx), role, bs, hand, os, bat_delta, bowl_delta);
    };

    const std::vector<cl::core::Player> roster = {
        p(1,  cl::core::PrimaryRole::Batter,            cl::core::BowlingStyle::None,         cl::core::BattingHand::RHB, false),
        p(2,  cl::core::PrimaryRole::Batter,            cl::core::BowlingStyle::None,         cl::core::BattingHand::LHB, true),
        p(3,  cl::core::PrimaryRole::Batter,            cl::core::BowlingStyle::None,         cl::core::BattingHand::RHB, false),
        p(4,  cl::core::PrimaryRole::Wicketkeeper,      cl::core::BowlingStyle::None,         cl::core::BattingHand::RHB, false),
        p(5,  cl::core::PrimaryRole::BattingAllRounder, cl::core::BowlingStyle::FastMed,      cl::core::BattingHand::RHB, true),
        p(6,  cl::core::PrimaryRole::BattingAllRounder, cl::core::BowlingStyle::OffSpin,      cl::core::BattingHand::LHB, false),
        p(7,  cl::core::PrimaryRole::BowlingAllRounder, spin_heavy ? cl::core::BowlingStyle::LeftArmOrth : cl::core::BowlingStyle::FastMed, cl::core::BattingHand::LHB, false),
        p(8,  cl::core::PrimaryRole::PaceBowler,        cl::core::BowlingStyle::Fast,         cl::core::BattingHand::RHB, false),
        p(9,  spin_heavy ? cl::core::PrimaryRole::SpinBowler : cl::core::PrimaryRole::PaceBowler,
              spin_heavy ? cl::core::BowlingStyle::WristSpin : cl::core::BowlingStyle::FastMed, cl::core::BattingHand::RHB, true),
        p(10, cl::core::PrimaryRole::SpinBowler,        cl::core::BowlingStyle::OffSpin,      cl::core::BattingHand::RHB, false),
        p(11, cl::core::PrimaryRole::PaceBowler,        cl::core::BowlingStyle::Fast,         cl::core::BattingHand::LHB, false)
    };

    cl::career::MatchdaySelection sel;
    for (const auto& pl : roster) {
        if (!mgr.register_player(pl).is_ok()) std::abort();
        if (!mgr.assign_player_to_team(team_id, pl.id, ap).is_ok()) std::abort();
        sel.xi.playing_xi_ids.push_back(pl.id);
        sel.xi.batting_order_ids.push_back(pl.id);
    }
    sel.xi.team_id = team_id;
    sel.xi.captain_id = roster[0].id;
    sel.xi.wicketkeeper_id = roster[3].id;
    sel.xi.bowling_priority_ids = {roster[7].id, roster[8].id, roster[9].id, roster[10].id, roster[6].id, roster[4].id};

    cl::core::XIRestrictions xi_rules{11, 4, 1, 5};
    cl::career::MatchdaySelectionLimits lim;
    if (!mgr.set_matchday_selection(team_id, sel, xi_rules, lim).is_ok()) std::abort();
}

} // namespace cl::test_fx
