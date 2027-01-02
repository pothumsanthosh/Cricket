#include "cl/save/save_serializer.hpp"

#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace cl::save {

namespace {

using cl::core::ErrorCode;
using cl::core::JsonValue;
using cl::core::Result;
using Obj = JsonValue::Object;
using Arr = JsonValue::Array;

// ---------------- Strict JSON field helpers ----------------
template <typename T>
Result<T> fail_s(ErrorCode c, std::string msg, std::string key) {
    return Result<T>::fail(c, std::move(msg), std::move(key));
}

const JsonValue* req_obj_field(const Obj& o, const char* k) {
    auto it = o.find(k);
    return (it == o.end()) ? nullptr : &it->second;
}

bool get_str(const Obj& o, const char* k, std::string& out) {
    const auto* v = req_obj_field(o, k);
    if (!v || !v->is_string()) return false;
    out = v->as_string();
    return true;
}

bool get_str_opt(const Obj& o, const char* k, std::string& out) {
    const auto* v = req_obj_field(o, k);
    if (!v || v->is_null()) {
        out.clear();
        return true;
    }
    if (!v->is_string()) return false;
    out = v->as_string();
    return true;
}

bool get_bool(const Obj& o, const char* k, bool& out) {
    const auto* v = req_obj_field(o, k);
    if (!v || !v->is_bool()) return false;
    out = v->as_bool();
    return true;
}

bool get_i32(const Obj& o, const char* k, std::int32_t& out) {
    const auto* v = req_obj_field(o, k);
    if (!v || !v->is_int()) return false;
    const auto iv = v->as_int();
    if (iv < -2147483648LL || iv > 2147483647LL) return false;
    out = static_cast<std::int32_t>(iv);
    return true;
}

bool get_i64(const Obj& o, const char* k, std::int64_t& out) {
    const auto* v = req_obj_field(o, k);
    if (!v || !v->is_int()) return false;
    out = v->as_int();
    return true;
}

bool get_u64_hex(const Obj& o, const char* k, std::uint64_t& out) {
    std::string h;
    if (!get_str(o, k, h)) return false;
    auto r = SaveSerializer::hex16_to_u64(h);
    if (!r) return false;
    out = r.value();
    return true;
}

bool get_u32_hex(const Obj& o, const char* k, std::uint32_t& out) {
    std::uint64_t v = 0;
    if (!get_u64_hex(o, k, v) || v > 0xFFFFFFFFULL) return false;
    out = static_cast<std::uint32_t>(v);
    return true;
}

bool get_f32_bits(const Obj& o, const char* k, float& out) {
    std::string h;
    if (!get_str(o, k, h)) return false;
    auto r = SaveSerializer::hex8_to_finite_float(h);
    if (!r) return false;
    out = r.value();
    return true;
}

bool get_f64_bits(const Obj& o, const char* k, double& out) {
    std::string h;
    if (!get_str(o, k, h)) return false;
    auto r = SaveSerializer::hex16_to_finite_double(h);
    if (!r) return false;
    out = r.value();
    return true;
}

bool get_opt_i32(const Obj& o, const char* k, std::optional<std::int32_t>& out) {
    const auto* v = req_obj_field(o, k);
    if (!v || v->is_null()) {
        out.reset();
        return true;
    }
    if (!v->is_int()) return false;
    const auto iv = v->as_int();
    if (iv < -2147483648LL || iv > 2147483647LL) return false;
    out = static_cast<std::int32_t>(iv);
    return true;
}

bool get_opt_i64(const Obj& o, const char* k, std::optional<std::int64_t>& out) {
    const auto* v = req_obj_field(o, k);
    if (!v || v->is_null()) {
        out.reset();
        return true;
    }
    if (!v->is_int()) return false;
    out = v->as_int();
    return true;
}

bool get_opt_str(const Obj& o, const char* k, std::optional<std::string>& out) {
    const auto* v = req_obj_field(o, k);
    if (!v || v->is_null()) {
        out.reset();
        return true;
    }
    if (!v->is_string()) return false;
    out = v->as_string();
    return true;
}

JsonValue enc_str_vec(const std::vector<std::string>& v) {
    Arr a;
    a.reserve(v.size());
    for (const auto& s : v) a.push_back(JsonValue(s));
    return JsonValue(std::move(a));
}

bool dec_str_vec(const Obj& o, const char* k, std::vector<std::string>& out) {
    const auto* v = req_obj_field(o, k);
    if (!v || !v->is_array()) return false;
    out.clear();
    out.reserve(v->as_array().size());
    for (const auto& e : v->as_array()) {
        if (!e.is_string()) return false;
        out.push_back(e.as_string());
    }
    return true;
}

JsonValue enc_i32_vec(const std::vector<std::int32_t>& v) {
    Arr a;
    a.reserve(v.size());
    for (auto x : v) a.push_back(JsonValue(x));
    return JsonValue(std::move(a));
}

bool dec_i32_vec(const Obj& o, const char* k, std::vector<std::int32_t>& out) {
    const auto* v = req_obj_field(o, k);
    if (!v || !v->is_array()) return false;
    out.clear();
    out.reserve(v->as_array().size());
    for (const auto& e : v->as_array()) {
        if (!e.is_int()) return false;
        const auto iv = e.as_int();
        if (iv < -2147483648LL || iv > 2147483647LL) return false;
        out.push_back(static_cast<std::int32_t>(iv));
    }
    return true;
}

JsonValue enc_str_set(const std::set<std::string>& s) {
    Arr a;
    a.reserve(s.size());
    for (const auto& x : s) a.push_back(JsonValue(x));
    return JsonValue(std::move(a));
}

bool dec_str_set(const Obj& o, const char* k, std::set<std::string>& out) {
    const auto* v = req_obj_field(o, k);
    if (!v || !v->is_array()) return false;
    out.clear();
    for (const auto& e : v->as_array()) {
        if (!e.is_string()) return false;
        out.insert(e.as_string());
    }
    return true;
}

JsonValue enc_str_map(const std::map<std::string, std::string>& m) {
    Obj o;
    for (const auto& [k, v] : m) o.insert_or_assign(k, JsonValue(v));
    return JsonValue(std::move(o));
}

bool dec_str_map(const Obj& o, const char* k, std::map<std::string, std::string>& out) {
    const auto* v = req_obj_field(o, k);
    if (!v || !v->is_object()) return false;
    out.clear();
    for (const auto& [ek, ev] : v->as_object()) {
        if (!ev.is_string()) return false;
        out.insert_or_assign(ek, ev.as_string());
    }
    return true;
}

template <typename EnumT>
bool get_enum_u8(const Obj& o, const char* k, EnumT& out, std::uint32_t max_valid) {
    std::int32_t iv = 0;
    if (!get_i32(o, k, iv) || iv < 0 || static_cast<std::uint32_t>(iv) > max_valid) return false;
    out = static_cast<EnumT>(static_cast<std::uint8_t>(iv));
    return true;
}

// ---------------- Shared Core Struct Codecs ----------------
JsonValue enc_ratings(const cl::core::PlayerRatings& r) {
    Obj o;
    o["bat_pace"] = r.bat_pace;
    o["bat_spin"] = r.bat_spin;
    o["bat_power"] = r.bat_power;
    o["bat_timing"] = r.bat_timing;
    o["bat_rotation"] = r.bat_rotation;
    o["bat_temperament"] = r.bat_temperament;
    o["bowl_speed_bits"] = SaveSerializer::double_to_hex16(r.bowl_speed_kph);
    o["bowl_accuracy"] = r.bowl_accuracy;
    o["bowl_swing"] = r.bowl_swing;
    o["bowl_seam"] = r.bowl_seam;
    o["bowl_spin_turn"] = r.bowl_spin_turn;
    o["bowl_death"] = r.bowl_death;
    o["field_reflex"] = r.field_reflex;
    o["field_throw"] = r.field_throw;
    o["keeping"] = r.keeping;
    return JsonValue(std::move(o));
}

bool dec_ratings(const JsonValue& jv, cl::core::PlayerRatings& r) {
    if (!jv.is_object()) return false;
    const auto& o = jv.as_object();
    return get_i32(o, "bat_pace", r.bat_pace) &&
           get_i32(o, "bat_spin", r.bat_spin) &&
           get_i32(o, "bat_power", r.bat_power) &&
           get_i32(o, "bat_timing", r.bat_timing) &&
           get_i32(o, "bat_rotation", r.bat_rotation) &&
           get_i32(o, "bat_temperament", r.bat_temperament) &&
           get_f64_bits(o, "bowl_speed_bits", r.bowl_speed_kph) &&
           get_i32(o, "bowl_accuracy", r.bowl_accuracy) &&
           get_i32(o, "bowl_swing", r.bowl_swing) &&
           get_i32(o, "bowl_seam", r.bowl_seam) &&
           get_i32(o, "bowl_spin_turn", r.bowl_spin_turn) &&
           get_i32(o, "bowl_death", r.bowl_death) &&
           get_i32(o, "field_reflex", r.field_reflex) &&
           get_i32(o, "field_throw", r.field_throw) &&
           get_i32(o, "keeping", r.keeping);
}

JsonValue enc_player(const cl::core::Player& p) {
    Obj o;
    o["id"] = p.id;
    o["full_name"] = p.full_name;
    o["display_name"] = p.display_name;
    o["gender_pool"] = static_cast<std::int32_t>(p.gender_pool);
    o["nationality_code"] = p.nationality_code;
    o["is_overseas"] = p.is_overseas_in_default_league;
    o["age"] = p.age;
    o["peak_age"] = p.peak_age;
    o["primary_role"] = static_cast<std::int32_t>(p.primary_role);
    o["archetype_tags"] = enc_str_vec(p.archetype_tags);
    o["batting_hand"] = static_cast<std::int32_t>(p.batting_hand);
    o["bowling_style"] = static_cast<std::int32_t>(p.bowling_style);
    o["cap_status"] = static_cast<std::int32_t>(p.cap_status);
    o["base_price"] = p.base_price;
    o["potential_ceiling"] = p.potential_ceiling;
    o["previous_team_id"] = p.previous_team_id ? JsonValue(*p.previous_team_id) : JsonValue(nullptr);
    o["retained_salary"] = p.retained_salary ? JsonValue(*p.retained_salary) : JsonValue(nullptr);
    o["clutch_rating"] = p.clutch_rating;
    o["ratings"] = enc_ratings(p.ratings);
    return JsonValue(std::move(o));
}

bool dec_player(const JsonValue& jv, cl::core::Player& p) {
    if (!jv.is_object()) return false;
    const auto& o = jv.as_object();
    const auto* rj = req_obj_field(o, "ratings");
    return rj &&
           get_str(o, "id", p.id) &&
           get_str(o, "full_name", p.full_name) &&
           get_str(o, "display_name", p.display_name) &&
           get_enum_u8(o, "gender_pool", p.gender_pool, 1) &&
           get_str(o, "nationality_code", p.nationality_code) &&
           get_bool(o, "is_overseas", p.is_overseas_in_default_league) &&
           get_i32(o, "age", p.age) &&
           get_i32(o, "peak_age", p.peak_age) &&
           get_enum_u8(o, "primary_role", p.primary_role, 5) &&
           dec_str_vec(o, "archetype_tags", p.archetype_tags) &&
           get_enum_u8(o, "batting_hand", p.batting_hand, 1) &&
           get_enum_u8(o, "bowling_style", p.bowling_style, 7) &&
           get_enum_u8(o, "cap_status", p.cap_status, 2) &&
           get_i64(o, "base_price", p.base_price) &&
           get_i32(o, "potential_ceiling", p.potential_ceiling) &&
           get_opt_str(o, "previous_team_id", p.previous_team_id) &&
           get_opt_i64(o, "retained_salary", p.retained_salary) &&
           get_i32(o, "clutch_rating", p.clutch_rating) &&
           dec_ratings(*rj, p.ratings);
}

JsonValue enc_dyn_state(const cl::core::PlayerDynamicState& ds) {
    Obj o;
    o["player_id"] = ds.player_id;
    o["form_bits"] = SaveSerializer::float_to_hex8(ds.current_form);
    o["fatigue_bits"] = SaveSerializer::float_to_hex8(ds.fatigue);
    o["comfort_pace_bits"] = SaveSerializer::float_to_hex8(ds.comfort_vs_pace);
    o["comfort_spin_bits"] = SaveSerializer::float_to_hex8(ds.comfort_vs_spin);
    o["career_memory_ref"] = ds.career_memory_ref;
    return JsonValue(std::move(o));
}

bool dec_dyn_state(const JsonValue& jv, cl::core::PlayerDynamicState& ds) {
    if (!jv.is_object()) return false;
    const auto& o = jv.as_object();
    return get_str(o, "player_id", ds.player_id) &&
           get_f32_bits(o, "form_bits", ds.current_form) &&
           get_f32_bits(o, "fatigue_bits", ds.fatigue) &&
           get_f32_bits(o, "comfort_pace_bits", ds.comfort_vs_pace) &&
           get_f32_bits(o, "comfort_spin_bits", ds.comfort_vs_spin) &&
           get_str_opt(o, "career_memory_ref", ds.career_memory_ref);
}

JsonValue enc_team(const cl::core::Team& t) {
    Obj o;
    o["id"] = t.id;
    o["name"] = t.name;
    o["short_code"] = t.short_code;
    o["city"] = t.city;
    o["primary_color_hex"] = t.primary_color_hex;
    o["secondary_color_hex"] = t.secondary_color_hex;
    o["home_pitch_profile"] = static_cast<std::int32_t>(t.home_pitch_profile);
    o["straight_m"] = t.home_boundary_m.straight_m;
    o["square_m"] = t.home_boundary_m.square_m;
    o["is_human_controlled"] = t.is_human_controlled;
    o["ai_personality"] = static_cast<std::int32_t>(t.ai_personality);
    return JsonValue(std::move(o));
}

bool dec_team(const JsonValue& jv, cl::core::Team& t) {
    if (!jv.is_object()) return false;
    const auto& o = jv.as_object();
    return get_str(o, "id", t.id) &&
           get_str(o, "name", t.name) &&
           get_str(o, "short_code", t.short_code) &&
           get_str(o, "city", t.city) &&
           get_str(o, "primary_color_hex", t.primary_color_hex) &&
           get_str(o, "secondary_color_hex", t.secondary_color_hex) &&
           get_enum_u8(o, "home_pitch_profile", t.home_pitch_profile, 3) &&
           get_i32(o, "straight_m", t.home_boundary_m.straight_m) &&
           get_i32(o, "square_m", t.home_boundary_m.square_m) &&
           get_bool(o, "is_human_controlled", t.is_human_controlled) &&
           get_enum_u8(o, "ai_personality", t.ai_personality, 5);
}

JsonValue enc_selection(const cl::career::MatchdaySelection& s) {
    Obj o;
    o["team_id"] = s.xi.team_id;
    o["playing_xi_ids"] = enc_str_vec(s.xi.playing_xi_ids);
    o["captain_id"] = s.xi.captain_id;
    o["wicketkeeper_id"] = s.xi.wicketkeeper_id;
    o["batting_order_ids"] = enc_str_vec(s.xi.batting_order_ids);
    o["bowling_priority_ids"] = enc_str_vec(s.xi.bowling_priority_ids);
    o["substitute_ids"] = enc_str_vec(s.substitute_ids);
    o["reserve_ids"] = enc_str_vec(s.reserve_ids);
    return JsonValue(std::move(o));
}

bool dec_selection(const JsonValue& jv, cl::career::MatchdaySelection& s) {
    if (!jv.is_object()) return false;
    const auto& o = jv.as_object();
    return get_str_opt(o, "team_id", s.xi.team_id) &&
           dec_str_vec(o, "playing_xi_ids", s.xi.playing_xi_ids) &&
           get_str_opt(o, "captain_id", s.xi.captain_id) &&
           get_str_opt(o, "wicketkeeper_id", s.xi.wicketkeeper_id) &&
           dec_str_vec(o, "batting_order_ids", s.xi.batting_order_ids) &&
           dec_str_vec(o, "bowling_priority_ids", s.xi.bowling_priority_ids) &&
           dec_str_vec(o, "substitute_ids", s.substitute_ids) &&
           dec_str_vec(o, "reserve_ids", s.reserve_ids);
}

JsonValue enc_xi_rules(const cl::core::XIRestrictions& r) {
    Obj o;
    o["xi_size"] = r.xi_size;
    o["max_overseas_xi"] = r.max_overseas_xi;
    o["min_wicketkeepers_xi"] = r.min_wicketkeepers_xi;
    o["min_bowling_options_xi"] = r.min_bowling_options_xi;
    return JsonValue(std::move(o));
}

bool dec_xi_rules(const JsonValue& jv, cl::core::XIRestrictions& r) {
    if (!jv.is_object()) return false;
    const auto& o = jv.as_object();
    return get_i32(o, "xi_size", r.xi_size) &&
           get_i32(o, "max_overseas_xi", r.max_overseas_xi) &&
           get_i32(o, "min_wicketkeepers_xi", r.min_wicketkeepers_xi) &&
           get_i32(o, "min_bowling_options_xi", r.min_bowling_options_xi);
}

JsonValue enc_squad_policy(const cl::career::SquadRulesPolicy& p) {
    Obj o;
    o["min_keeper_rating"] = p.min_keeper_rating;
    o["min_bowler_accuracy"] = p.min_bowler_accuracy;
    o["enforce_gender_pool"] = p.enforce_gender_pool;
    o["required_gender_pool"] = static_cast<std::int32_t>(p.required_gender_pool);
    return JsonValue(std::move(o));
}

bool dec_squad_policy(const JsonValue& jv, cl::career::SquadRulesPolicy& p) {
    if (!jv.is_object()) return false;
    const auto& o = jv.as_object();
    return get_i32(o, "min_keeper_rating", p.min_keeper_rating) &&
           get_i32(o, "min_bowler_accuracy", p.min_bowler_accuracy) &&
           get_bool(o, "enforce_gender_pool", p.enforce_gender_pool) &&
           get_enum_u8(o, "required_gender_pool", p.required_gender_pool, 1);
}

JsonValue enc_match_preset(const cl::core::MatchPreset& p) {
    Obj o;
    o["overs_per_innings"] = p.overs_per_innings;
    o["balls_per_over"] = p.balls_per_over;
    o["powerplay_overs"] = p.powerplay_overs;
    o["max_overs_per_bowler"] = p.max_overs_per_bowler;
    o["max_wickets"] = p.max_wickets;
    return JsonValue(std::move(o));
}

bool dec_match_preset(const JsonValue& jv, cl::core::MatchPreset& p) {
    if (!jv.is_object()) return false;
    const auto& o = jv.as_object();
    return get_i32(o, "overs_per_innings", p.overs_per_innings) &&
           get_i32(o, "balls_per_over", p.balls_per_over) &&
           get_i32(o, "powerplay_overs", p.powerplay_overs) &&
           get_i32(o, "max_overs_per_bowler", p.max_overs_per_bowler) &&
           get_i32(o, "max_wickets", p.max_wickets);
}

JsonValue enc_so_rules(const cl::core::SuperOverRules& r) {
    Obj o;
    o["overs_per_innings"] = r.overs_per_innings;
    o["balls_per_over"] = r.balls_per_over;
    o["max_wickets"] = r.max_wickets;
    o["repeat_on_tie"] = r.repeat_on_tie;
    o["lock_previous_bowler_on_repeat"] = r.lock_previous_bowler_on_repeat;
    o["lock_dismissed_batters_on_repeat"] = r.lock_dismissed_batters_on_repeat;
    return JsonValue(std::move(o));
}

bool dec_so_rules(const JsonValue& jv, cl::core::SuperOverRules& r) {
    if (!jv.is_object()) return false;
    const auto& o = jv.as_object();
    return get_i32(o, "overs_per_innings", r.overs_per_innings) &&
           get_i32(o, "balls_per_over", r.balls_per_over) &&
           get_i32(o, "max_wickets", r.max_wickets) &&
           get_bool(o, "repeat_on_tie", r.repeat_on_tie) &&
           get_bool(o, "lock_previous_bowler_on_repeat", r.lock_previous_bowler_on_repeat) &&
           get_bool(o, "lock_dismissed_batters_on_repeat", r.lock_dismissed_batters_on_repeat);
}

JsonValue enc_so_nom(const cl::rules::SuperOverNomination& n) {
    Obj o;
    o["batter_ids"] = enc_str_vec(n.batter_ids);
    o["bowler_id"] = n.bowler_id;
    return JsonValue(std::move(o));
}

bool dec_so_nom(const JsonValue& jv, cl::rules::SuperOverNomination& n) {
    if (!jv.is_object()) return false;
    const auto& o = jv.as_object();
    return dec_str_vec(o, "batter_ids", n.batter_ids) &&
           get_str(o, "bowler_id", n.bowler_id);
}

JsonValue enc_pitch_state(const cl::physics::PitchConditionState& ps) {
    Obj o;
    o["profile"] = static_cast<std::int32_t>(ps.profile);
    o["hardness_bits"] = SaveSerializer::float_to_hex8(ps.hardness);
    o["grass_bits"] = SaveSerializer::float_to_hex8(ps.grass_cover);
    o["moisture_bits"] = SaveSerializer::float_to_hex8(ps.moisture);
    o["ball_age_balls"] = ps.ball_age_balls;
    o["ball_size"] = ps.ball_size;
    o["straight_m"] = ps.boundary_m.straight_m;
    o["square_m"] = ps.boundary_m.square_m;
    Arr zones;
    for (const auto& z : ps.zones) {
        Obj zo;
        zo["wear_bits"] = SaveSerializer::float_to_hex8(z.wear_01);
        zo["rough_bits"] = SaveSerializer::float_to_hex8(z.rough_01);
        zo["crack_bits"] = SaveSerializer::float_to_hex8(z.crack_01);
        zo["deliveries"] = z.deliveries_pitched;
        zones.push_back(JsonValue(std::move(zo)));
    }
    o["zones"] = JsonValue(std::move(zones));
    return JsonValue(std::move(o));
}

bool dec_pitch_state(const JsonValue& jv, cl::physics::PitchConditionState& ps) {
    if (!jv.is_object()) return false;
    const auto& o = jv.as_object();
    const auto* zj = req_obj_field(o, "zones");
    if (!zj || !zj->is_array() || zj->as_array().size() != 4) return false;
    if (!(get_enum_u8(o, "profile", ps.profile, 3) &&
          get_f32_bits(o, "hardness_bits", ps.hardness) &&
          get_f32_bits(o, "grass_bits", ps.grass_cover) &&
          get_f32_bits(o, "moisture_bits", ps.moisture) &&
          get_i32(o, "ball_age_balls", ps.ball_age_balls) &&
          get_i32(o, "ball_size", ps.ball_size) &&
          get_i32(o, "straight_m", ps.boundary_m.straight_m) &&
          get_i32(o, "square_m", ps.boundary_m.square_m))) {
        return false;
    }
    for (std::size_t i = 0; i < 4; ++i) {
        const auto& e = zj->as_array()[i];
        if (!e.is_object()) return false;
        const auto& zo = e.as_object();
        if (!(get_f32_bits(zo, "wear_bits", ps.zones[i].wear_01) &&
              get_f32_bits(zo, "rough_bits", ps.zones[i].rough_01) &&
              get_f32_bits(zo, "crack_bits", ps.zones[i].crack_01) &&
              get_i32(zo, "deliveries", ps.zones[i].deliveries_pitched))) {
            return false;
        }
    }
    return true;
}

// ---------------- Match Scorecard / Event Codecs ----------------
JsonValue enc_partnership(const cl::match::PartnershipEntry& p) {
    Obj o;
    o["wicket_index"] = p.wicket_index;
    o["batter_a_id"] = p.batter_a_id;
    o["batter_b_id"] = p.batter_b_id;
    o["runs"] = p.runs;
    o["legal_balls"] = p.legal_balls;
    o["is_unbroken"] = p.is_unbroken;
    return JsonValue(std::move(o));
}

bool dec_partnership(const JsonValue& jv, cl::match::PartnershipEntry& p) {
    if (!jv.is_object()) return false;
    const auto& o = jv.as_object();
    return get_i32(o, "wicket_index", p.wicket_index) &&
           get_str_opt(o, "batter_a_id", p.batter_a_id) &&
           get_str_opt(o, "batter_b_id", p.batter_b_id) &&
           get_i32(o, "runs", p.runs) &&
           get_i32(o, "legal_balls", p.legal_balls) &&
           get_bool(o, "is_unbroken", p.is_unbroken);
}

JsonValue enc_innings_card(const cl::match::InningsScorecard& c) {
    Obj o;
    o["batting_team_id"] = c.batting_team_id;
    o["bowling_team_id"] = c.bowling_team_id;
    o["is_super_over"] = c.is_super_over;
    o["super_over_number"] = c.super_over_number;
    o["innings_index"] = c.innings_index;
    o["total_runs"] = c.total_runs;
    o["total_wickets"] = c.total_wickets;
    o["legal_balls"] = c.legal_balls;
    o["balls_per_over"] = c.balls_per_over;
    o["overs_display"] = c.overs_display;
    o["is_all_out"] = c.is_all_out;
    o["target_runs"] = c.target_runs ? JsonValue(*c.target_runs) : JsonValue(nullptr);
    o["crr_bits"] = SaveSerializer::double_to_hex16(c.current_run_rate);
    o["rrr_bits"] = SaveSerializer::double_to_hex16(c.required_run_rate);

    Obj ex;
    ex["wides"] = c.extras.wides;
    ex["no_balls"] = c.extras.no_balls;
    ex["byes"] = c.extras.byes;
    ex["leg_byes"] = c.extras.leg_byes;
    ex["penalties"] = c.extras.penalties;
    ex["overthrows"] = c.extras.overthrows;
    ex["total_extras"] = c.extras.total_extras;
    o["extras"] = JsonValue(std::move(ex));

    Arr bat;
    for (const auto& b : c.batting_card) {
        Obj bo;
        bo["player_id"] = b.player_id;
        bo["pos"] = b.batting_position;
        bo["did_bat"] = b.did_bat;
        bo["is_out"] = b.is_out;
        bo["runs"] = b.runs;
        bo["balls"] = b.balls_faced;
        bo["fours"] = b.fours;
        bo["sixes"] = b.sixes;
        bo["sr_bits"] = SaveSerializer::double_to_hex16(b.strike_rate);
        bo["dismissal_type"] = static_cast<std::int32_t>(b.dismissal_type);
        bo["bowler_id"] = b.dismissal_bowler_id;
        bo["fielder_id"] = b.dismissal_fielder_id;
        bo["dismissal_key"] = b.dismissal_key;
        bat.push_back(JsonValue(std::move(bo)));
    }
    o["batting_card"] = JsonValue(std::move(bat));

    Arr bowl;
    for (const auto& bw : c.bowling_card) {
        Obj bo;
        bo["player_id"] = bw.player_id;
        bo["legal_balls"] = bw.legal_balls_bowled;
        bo["maidens"] = bw.maidens;
        bo["runs"] = bw.runs_conceded;
        bo["wickets"] = bw.wickets;
        bo["econ_bits"] = SaveSerializer::double_to_hex16(bw.economy);
        bo["wides"] = bw.wides;
        bo["no_balls"] = bw.no_balls;
        bo["dots"] = bw.dot_balls;
        bowl.push_back(JsonValue(std::move(bo)));
    }
    o["bowling_card"] = JsonValue(std::move(bowl));

    Arr fow;
    for (const auto& f : c.fall_of_wickets) {
        Obj fo;
        fo["wicket_number"] = f.wicket_number;
        fo["runs"] = f.runs_at_fall;
        fo["balls"] = f.legal_balls_at_fall;
        fo["batter_out_id"] = f.batter_out_id;
        fo["dismissal_type"] = static_cast<std::int32_t>(f.dismissal_type);
        fo["bowler_id"] = f.bowler_id;
        fow.push_back(JsonValue(std::move(fo)));
    }
    o["fall_of_wickets"] = JsonValue(std::move(fow));

    Arr parts;
    for (const auto& p : c.partnerships) parts.push_back(enc_partnership(p));
    o["partnerships"] = JsonValue(std::move(parts));
    return JsonValue(std::move(o));
}

bool dec_innings_card(const JsonValue& jv, cl::match::InningsScorecard& c) {
    if (!jv.is_object()) return false;
    const auto& o = jv.as_object();
    const auto* exj = req_obj_field(o, "extras");
    const auto* batj = req_obj_field(o, "batting_card");
    const auto* bowj = req_obj_field(o, "bowling_card");
    const auto* fowj = req_obj_field(o, "fall_of_wickets");
    const auto* prtj = req_obj_field(o, "partnerships");
    if (!exj || !exj->is_object() || !batj || !batj->is_array() ||
        !bowj || !bowj->is_array() || !fowj || !fowj->is_array() ||
        !prtj || !prtj->is_array()) {
        return false;
    }
    if (!(get_str_opt(o, "batting_team_id", c.batting_team_id) &&
          get_str_opt(o, "bowling_team_id", c.bowling_team_id) &&
          get_bool(o, "is_super_over", c.is_super_over) &&
          get_i32(o, "super_over_number", c.super_over_number) &&
          get_i32(o, "innings_index", c.innings_index) &&
          get_i32(o, "total_runs", c.total_runs) &&
          get_i32(o, "total_wickets", c.total_wickets) &&
          get_i32(o, "legal_balls", c.legal_balls) &&
          get_i32(o, "balls_per_over", c.balls_per_over) &&
          get_str_opt(o, "overs_display", c.overs_display) &&
          get_bool(o, "is_all_out", c.is_all_out) &&
          get_opt_i32(o, "target_runs", c.target_runs) &&
          get_f64_bits(o, "crr_bits", c.current_run_rate) &&
          get_f64_bits(o, "rrr_bits", c.required_run_rate))) {
        return false;
    }
    const auto& exo = exj->as_object();
    if (!(get_i32(exo, "wides", c.extras.wides) &&
          get_i32(exo, "no_balls", c.extras.no_balls) &&
          get_i32(exo, "byes", c.extras.byes) &&
          get_i32(exo, "leg_byes", c.extras.leg_byes) &&
          get_i32(exo, "penalties", c.extras.penalties) &&
          get_i32(exo, "overthrows", c.extras.overthrows) &&
          get_i32(exo, "total_extras", c.extras.total_extras))) {
        return false;
    }
    c.batting_card.clear();
    for (const auto& e : batj->as_array()) {
        if (!e.is_object()) return false;
        const auto& bo = e.as_object();
        cl::match::BatterScorecardEntry b;
        if (!(get_str(bo, "player_id", b.player_id) &&
              get_i32(bo, "pos", b.batting_position) &&
              get_bool(bo, "did_bat", b.did_bat) &&
              get_bool(bo, "is_out", b.is_out) &&
              get_i32(bo, "runs", b.runs) &&
              get_i32(bo, "balls", b.balls_faced) &&
              get_i32(bo, "fours", b.fours) &&
              get_i32(bo, "sixes", b.sixes) &&
              get_f64_bits(bo, "sr_bits", b.strike_rate) &&
              get_enum_u8(bo, "dismissal_type", b.dismissal_type, 6) &&
              get_str_opt(bo, "bowler_id", b.dismissal_bowler_id) &&
              get_str_opt(bo, "fielder_id", b.dismissal_fielder_id) &&
              get_str_opt(bo, "dismissal_key", b.dismissal_key))) {
            return false;
        }
        c.batting_card.push_back(std::move(b));
    }
    c.bowling_card.clear();
    for (const auto& e : bowj->as_array()) {
        if (!e.is_object()) return false;
        const auto& bo = e.as_object();
        cl::match::BowlingScorecardEntry bw;
        if (!(get_str(bo, "player_id", bw.player_id) &&
              get_i32(bo, "legal_balls", bw.legal_balls_bowled) &&
              get_i32(bo, "maidens", bw.maidens) &&
              get_i32(bo, "runs", bw.runs_conceded) &&
              get_i32(bo, "wickets", bw.wickets) &&
              get_f64_bits(bo, "econ_bits", bw.economy) &&
              get_i32(bo, "wides", bw.wides) &&
              get_i32(bo, "no_balls", bw.no_balls) &&
              get_i32(bo, "dots", bw.dot_balls))) {
            return false;
        }
        c.bowling_card.push_back(std::move(bw));
    }
    c.fall_of_wickets.clear();
    for (const auto& e : fowj->as_array()) {
        if (!e.is_object()) return false;
        const auto& fo = e.as_object();
        cl::match::FallOfWicket f;
        if (!(get_i32(fo, "wicket_number", f.wicket_number) &&
              get_i32(fo, "runs", f.runs_at_fall) &&
              get_i32(fo, "balls", f.legal_balls_at_fall) &&
              get_str(fo, "batter_out_id", f.batter_out_id) &&
              get_enum_u8(fo, "dismissal_type", f.dismissal_type, 6) &&
              get_str_opt(fo, "bowler_id", f.bowler_id))) {
            return false;
        }
        c.fall_of_wickets.push_back(std::move(f));
    }
    c.partnerships.clear();
    for (const auto& e : prtj->as_array()) {
        cl::match::PartnershipEntry p;
        if (!dec_partnership(e, p)) return false;
        c.partnerships.push_back(std::move(p));
    }
    return true;
}

JsonValue enc_match_event(const cl::match::MatchEventRecord& ev, bool include_samples) {
    Obj o;
    o["seq_hex"] = SaveSerializer::u64_to_hex16(ev.sequence_index);
    o["is_so"] = ev.is_super_over;
    o["so_num"] = ev.super_over_number;
    o["is_pp"] = ev.is_powerplay;
    o["is_fh"] = ev.is_free_hit;
    o["next_fh"] = ev.next_ball_is_free_hit;
    o["over_done"] = ev.over_completed;
    o["credit_bw"] = ev.credit_bowler_wicket;
    o["d_ns"] = ev.dismissed_non_striker;
    o["batter_out_id"] = ev.batter_out_id;
    o["r_bat"] = ev.runs_added_to_batter;
    o["r_ext"] = ev.runs_added_to_extras;
    o["r_pen"] = ev.penalty_runs_added;
    o["r_ot"] = ev.overthrow_runs_added;
    o["r_bw"] = ev.bowler_runs_charged;
    o["r_tot"] = ev.total_runs_added;
    o["misfield"] = ev.is_misfield;
    o["post_r"] = ev.post_total_runs;
    o["post_w"] = ev.post_total_wickets;
    o["post_b"] = ev.post_legal_balls;
    o["bat_rk"] = ev.batting_reason_key;
    o["bowl_rk"] = ev.bowling_reason_key;
    o["viol_rk"] = ev.rule_violation_key;

    const auto& b = ev.ball;
    Obj bo;
    bo["inn"] = b.innings_index;
    bo["ov"] = b.over_number;
    bo["bi"] = b.ball_in_over;
    bo["legal"] = b.is_legal_delivery;
    bo["str"] = b.striker_id;
    bo["nstr"] = b.non_striker_id;
    bo["bwl"] = b.bowler_id;
    bo["pz"] = static_cast<std::int32_t>(b.pitch_zone);
    bo["lz"] = static_cast<std::int32_t>(b.line_zone);
    bo["dt"] = b.delivery_type;
    bo["int"] = static_cast<std::int32_t>(b.bat_intent);
    bo["cq_bits"] = SaveSerializer::float_to_hex8(b.contact_quality);
    bo["td_bits"] = SaveSerializer::float_to_hex8(b.timing_delta_ms);
    bo["rob"] = b.runs_off_bat;
    bo["ext_t"] = static_cast<std::int32_t>(b.extra_type);
    bo["ext_r"] = b.extra_runs;
    bo["b4"] = b.is_boundary_4;
    bo["b6"] = b.is_boundary_6;
    bo["wk"] = b.is_wicket;
    bo["dis"] = static_cast<std::int32_t>(b.dismissal_type);
    bo["fld"] = b.fielder_id;
    bo["ang_bits"] = SaveSerializer::float_to_hex8(b.shot_angle_deg);
    bo["dst_bits"] = SaveSerializer::float_to_hex8(b.distance_m);
    bo["loc_key"] = b.localization_key;

    Obj wc;
    wc["cause"] = b.why_card.primary_cause_key;
    wc["tlabel"] = b.why_card.timing_label;
    wc["pz"] = static_cast<std::int32_t>(b.why_card.pitch_zone);
    wc["mov_bits"] = SaveSerializer::float_to_hex8(b.why_card.ball_movement_deg);
    wc["comf_bits"] = SaveSerializer::float_to_hex8(b.why_card.batter_comfort_pct);
    wc["risk_bits"] = SaveSerializer::float_to_hex8(b.why_card.shot_risk_factor);
    wc["fld_bits"] = SaveSerializer::float_to_hex8(b.why_card.fielder_reflex_margin_ms);
    wc["tokens"] = enc_str_map(b.why_card.summary_tokens);
    bo["why"] = JsonValue(std::move(wc));
    o["ball"] = JsonValue(std::move(bo));

    if (include_samples && !ev.trajectory_samples.empty()) {
        Arr sa;
        sa.reserve(ev.trajectory_samples.size());
        for (const auto& s : ev.trajectory_samples) {
            Arr pt;
            pt.push_back(SaveSerializer::double_to_hex16(s.t_sec));
            pt.push_back(SaveSerializer::double_to_hex16(s.x_m));
            pt.push_back(SaveSerializer::double_to_hex16(s.y_m));
            pt.push_back(SaveSerializer::double_to_hex16(s.z_m));
            sa.push_back(JsonValue(std::move(pt)));
        }
        o["samples"] = JsonValue(std::move(sa));
    }
    return JsonValue(std::move(o));
}

bool dec_match_event(const JsonValue& jv, cl::match::MatchEventRecord& ev) {
    if (!jv.is_object()) return false;
    const auto& o = jv.as_object();
    std::uint32_t seq32 = 0;
    const auto* bj = req_obj_field(o, "ball");
    if (!bj || !bj->is_object()) return false;
    if (!(get_u32_hex(o, "seq_hex", seq32) &&
          get_bool(o, "is_so", ev.is_super_over) &&
          get_i32(o, "so_num", ev.super_over_number) &&
          get_bool(o, "is_pp", ev.is_powerplay) &&
          get_bool(o, "is_fh", ev.is_free_hit) &&
          get_bool(o, "next_fh", ev.next_ball_is_free_hit) &&
          get_bool(o, "over_done", ev.over_completed) &&
          get_bool(o, "credit_bw", ev.credit_bowler_wicket) &&
          get_bool(o, "d_ns", ev.dismissed_non_striker) &&
          get_str_opt(o, "batter_out_id", ev.batter_out_id) &&
          get_i32(o, "r_bat", ev.runs_added_to_batter) &&
          get_i32(o, "r_ext", ev.runs_added_to_extras) &&
          get_i32(o, "r_pen", ev.penalty_runs_added) &&
          get_i32(o, "r_ot", ev.overthrow_runs_added) &&
          get_i32(o, "r_bw", ev.bowler_runs_charged) &&
          get_i32(o, "r_tot", ev.total_runs_added) &&
          get_bool(o, "misfield", ev.is_misfield) &&
          get_i32(o, "post_r", ev.post_total_runs) &&
          get_i32(o, "post_w", ev.post_total_wickets) &&
          get_i32(o, "post_b", ev.post_legal_balls) &&
          get_str_opt(o, "bat_rk", ev.batting_reason_key) &&
          get_str_opt(o, "bowl_rk", ev.bowling_reason_key) &&
          get_str_opt(o, "viol_rk", ev.rule_violation_key))) {
        return false;
    }
    ev.sequence_index = seq32;

    const auto& bo = bj->as_object();
    auto& b = ev.ball;
    const auto* wj = req_obj_field(bo, "why");
    if (!wj || !wj->is_object()) return false;
    if (!(get_i32(bo, "inn", b.innings_index) &&
          get_i32(bo, "ov", b.over_number) &&
          get_i32(bo, "bi", b.ball_in_over) &&
          get_bool(bo, "legal", b.is_legal_delivery) &&
          get_str_opt(bo, "str", b.striker_id) &&
          get_str_opt(bo, "nstr", b.non_striker_id) &&
          get_str_opt(bo, "bwl", b.bowler_id) &&
          get_enum_u8(bo, "pz", b.pitch_zone, 3) &&
          get_enum_u8(bo, "lz", b.line_zone, 4) &&
          get_str_opt(bo, "dt", b.delivery_type) &&
          get_enum_u8(bo, "int", b.bat_intent, 2) &&
          get_f32_bits(bo, "cq_bits", b.contact_quality) &&
          get_f32_bits(bo, "td_bits", b.timing_delta_ms) &&
          get_i32(bo, "rob", b.runs_off_bat) &&
          get_enum_u8(bo, "ext_t", b.extra_type, 4) &&
          get_i32(bo, "ext_r", b.extra_runs) &&
          get_bool(bo, "b4", b.is_boundary_4) &&
          get_bool(bo, "b6", b.is_boundary_6) &&
          get_bool(bo, "wk", b.is_wicket) &&
          get_enum_u8(bo, "dis", b.dismissal_type, 6) &&
          get_str_opt(bo, "fld", b.fielder_id) &&
          get_f32_bits(bo, "ang_bits", b.shot_angle_deg) &&
          get_f32_bits(bo, "dst_bits", b.distance_m) &&
          get_str_opt(bo, "loc_key", b.localization_key))) {
        return false;
    }
    const auto& wc = wj->as_object();
    if (!(get_str_opt(wc, "cause", b.why_card.primary_cause_key) &&
          get_str_opt(wc, "tlabel", b.why_card.timing_label) &&
          get_enum_u8(wc, "pz", b.why_card.pitch_zone, 3) &&
          get_f32_bits(wc, "mov_bits", b.why_card.ball_movement_deg) &&
          get_f32_bits(wc, "comf_bits", b.why_card.batter_comfort_pct) &&
          get_f32_bits(wc, "risk_bits", b.why_card.shot_risk_factor) &&
          get_f32_bits(wc, "fld_bits", b.why_card.fielder_reflex_margin_ms) &&
          dec_str_map(wc, "tokens", b.why_card.summary_tokens))) {
        return false;
    }

    if (const auto* sj = req_obj_field(o, "samples")) {
        if (!sj->is_array()) return false;
        ev.trajectory_samples.clear();
        for (const auto& pt : sj->as_array()) {
            if (!pt.is_array() || pt.as_array().size() != 4) return false;
            cl::physics::TrajectorySample ts;
            if (!pt.as_array()[0].is_string() || !pt.as_array()[1].is_string() ||
                !pt.as_array()[2].is_string() || !pt.as_array()[3].is_string()) {
                return false;
            }
            auto t0 = SaveSerializer::hex16_to_finite_double(pt.as_array()[0].as_string());
            auto t1 = SaveSerializer::hex16_to_finite_double(pt.as_array()[1].as_string());
            auto t2 = SaveSerializer::hex16_to_finite_double(pt.as_array()[2].as_string());
            auto t3 = SaveSerializer::hex16_to_finite_double(pt.as_array()[3].as_string());
            if (!t0 || !t1 || !t2 || !t3) return false;
            ts = {t0.value(), t1.value(), t2.value(), t3.value()};
            ev.trajectory_samples.push_back(ts);
        }
    }
    return true;
}

const char* save_kind_to_str(SaveKind k) noexcept {
    switch (k) {
        case SaveKind::Career:  return "career";
        case SaveKind::Auction: return "auction";
        case SaveKind::Match:   return "match";
    }
    return "match";
}

std::optional<SaveKind> str_to_save_kind(const std::string& s) noexcept {
    if (s == "career") return SaveKind::Career;
    if (s == "auction") return SaveKind::Auction;
    if (s == "match") return SaveKind::Match;
    return std::nullopt;
}

} // namespace

// ---------------- Hex / Bit-Cast / Checksum Helpers ----------------
std::string SaveSerializer::u64_to_hex16(std::uint64_t v) {
    static constexpr const char kHex[] = "0123456789abcdef";
    std::string out(16, '0');
    for (int i = 15; i >= 0; --i) {
        out[static_cast<std::size_t>(i)] = kHex[v & 0xFULL];
        v >>= 4U;
    }
    return out;
}

Result<std::uint64_t> SaveSerializer::hex16_to_u64(const std::string& hex) {
    if (hex.size() != 16) {
        return fail_s<std::uint64_t>(ErrorCode::InvalidValue,
                                     "uint64 hex string must be exactly 16 characters",
                                     "SAVE_BAD_HEX16");
    }
    std::uint64_t out = 0;
    for (char c : hex) {
        std::uint64_t d = 0;
        if (c >= '0' && c <= '9') d = static_cast<std::uint64_t>(c - '0');
        else if (c >= 'a' && c <= 'f') d = static_cast<std::uint64_t>(10 + c - 'a');
        else if (c >= 'A' && c <= 'F') d = static_cast<std::uint64_t>(10 + c - 'A');
        else {
            return fail_s<std::uint64_t>(ErrorCode::InvalidValue, "Invalid hex digit", "SAVE_BAD_HEX16");
        }
        out = (out << 4U) | d;
    }
    return Result<std::uint64_t>::ok(out);
}

std::string SaveSerializer::float_to_hex8(float v) {
    static constexpr const char kHex[] = "0123456789abcdef";
    std::uint32_t bits = std::bit_cast<std::uint32_t>(v);
    std::string out(8, '0');
    for (int i = 7; i >= 0; --i) {
        out[static_cast<std::size_t>(i)] = kHex[bits & 0xFU];
        bits >>= 4U;
    }
    return out;
}

Result<float> SaveSerializer::hex8_to_finite_float(const std::string& hex) {
    if (hex.size() != 8) {
        return fail_s<float>(ErrorCode::InvalidValue, "float hex string must be exactly 8 chars", "SAVE_BAD_FLOAT_HEX");
    }
    std::uint32_t bits = 0;
    for (char c : hex) {
        std::uint32_t d = 0;
        if (c >= '0' && c <= '9') d = static_cast<std::uint32_t>(c - '0');
        else if (c >= 'a' && c <= 'f') d = static_cast<std::uint32_t>(10 + c - 'a');
        else if (c >= 'A' && c <= 'F') d = static_cast<std::uint32_t>(10 + c - 'A');
        else return fail_s<float>(ErrorCode::InvalidValue, "Invalid hex digit in float", "SAVE_BAD_FLOAT_HEX");
        bits = (bits << 4U) | d;
    }
    const float v = std::bit_cast<float>(bits);
    if (!std::isfinite(v)) {
        return fail_s<float>(ErrorCode::OutOfRange, "Decoded float is NaN or Infinity", "SAVE_NON_FINITE_FLOAT");
    }
    return Result<float>::ok(v);
}

std::string SaveSerializer::double_to_hex16(double v) {
    return u64_to_hex16(std::bit_cast<std::uint64_t>(v));
}

Result<double> SaveSerializer::hex16_to_finite_double(const std::string& hex) {
    auto u = hex16_to_u64(hex);
    if (!u) return fail_s<double>(u.error().code, u.error().message, u.error().key);
    const double v = std::bit_cast<double>(u.value());
    if (!std::isfinite(v)) {
        return fail_s<double>(ErrorCode::OutOfRange, "Decoded double is NaN or Infinity", "SAVE_NON_FINITE_DOUBLE");
    }
    return Result<double>::ok(v);
}

std::string SaveSerializer::compute_fnv1a64_hex(const std::string& data) {
    std::uint64_t h = 14695981039346656037ULL;
    for (unsigned char c : data) {
        h ^= static_cast<std::uint64_t>(c);
        h *= 1099511628211ULL;
    }
    return u64_to_hex16(h);
}

// ---------------- Migrations ----------------
Result<bool> SaveSerializer::register_migration(std::uint32_t from_version,
                                                std::uint32_t to_version,
                                                MigrationFn fn) {
    if (to_version != from_version + 1 || !fn) {
        return fail_s<bool>(ErrorCode::InvalidValue,
                            "Migration step must advance strictly by +1 version and be non-null",
                            "SAVE_BAD_MIGRATION");
    }
    migrations_.insert_or_assign(from_version, std::move(fn));
    return Result<bool>::ok(true);
}

Result<JsonValue> SaveSerializer::apply_migrations(const JsonValue& payload,
                                                   std::uint32_t from_version,
                                                   std::uint32_t target_version) const {
    if (from_version == target_version) return Result<JsonValue>::ok(payload);
    if (from_version > target_version) {
        return fail_s<JsonValue>(ErrorCode::InvalidValue,
                                 "Cannot downgrade future save version",
                                 "SAVE_ERR_UNSUPPORTED_FUTURE_VERSION");
    }
    JsonValue cur = payload;
    for (std::uint32_t v = from_version; v < target_version; ++v) {
        auto it = migrations_.find(v);
        if (it == migrations_.end()) {
            return fail_s<JsonValue>(ErrorCode::InvalidValue,
                                     "Missing migration step from v" + std::to_string(v),
                                     "SAVE_ERR_UNSUPPORTED_OLD_VERSION");
        }
        auto step = it->second(cur);
        if (!step) {
            return fail_s<JsonValue>(step.error().code, step.error().message, "SAVE_ERR_MIGRATION_FAILED");
        }
        cur = step.take_value();
    }
    return Result<JsonValue>::ok(std::move(cur));
}

// ---------------- Envelope Wrap / Unwrap ----------------
Result<std::string> SaveSerializer::wrap_envelope(SaveKind kind,
                                                  const SaveMetadata& base_meta,
                                                  const JsonValue& payload,
                                                  const SaveOptions& options) const {
    const std::string canonical_payload = cl::core::dump_json(payload, false);
    const std::string checksum = compute_fnv1a64_hex(canonical_payload);

    Obj env;
    env["schema_id"] = kSaveSchemaId;
    env["schema_version"] = static_cast<std::int32_t>(kCurrentSaveSchemaVersion);
    env["save_kind"] = save_kind_to_str(kind);
    env["app_version"] = base_meta.app_version.empty() ? kSaveAppVersion : base_meta.app_version;
    env["mcc_edition"] = base_meta.mcc_edition.empty() ? "2026" : base_meta.mcc_edition;
    env["ruleset_id"] = base_meta.ruleset_id.empty() ? "CL_PROTO1_DEFAULT" : base_meta.ruleset_id;
    env["saved_seq"] = u64_to_hex16(base_meta.saved_seq);
    env["summary_label"] = base_meta.summary_label;
    env["checksum_algo"] = kSaveChecksumAlgo;
    env["payload_checksum"] = checksum;
    env["payload"] = payload;

    std::string text = cl::core::dump_json(JsonValue(std::move(env)), options.pretty_print);
    if (text.size() > options.max_file_bytes) {
        return fail_s<std::string>(ErrorCode::OutOfRange,
                                   "Serialized save exceeds max_file_bytes",
                                   "SAVE_FILE_TOO_LARGE");
    }
    return Result<std::string>::ok(std::move(text));
}

Result<SaveSerializer::EnvelopeDecoded> SaveSerializer::unwrap_envelope(
    const std::string& json_text,
    std::optional<SaveKind> expected_kind,
    const SaveOptions& options) const {
    if (json_text.empty()) {
        return fail_s<EnvelopeDecoded>(ErrorCode::JsonParseError, "Empty save text", "SAVE_EMPTY_FILE");
    }
    if (json_text.size() > options.max_file_bytes) {
        return fail_s<EnvelopeDecoded>(ErrorCode::OutOfRange, "Save exceeds max_file_bytes", "SAVE_FILE_TOO_LARGE");
    }
    auto parsed = cl::core::parse_json(json_text);
    if (!parsed) {
        return fail_s<EnvelopeDecoded>(parsed.error().code, parsed.error().message, "SAVE_JSON_PARSE_ERROR");
    }
    if (!parsed.value().is_object()) {
        return fail_s<EnvelopeDecoded>(ErrorCode::SchemaValidationError, "Save root must be object", "SAVE_BAD_ROOT");
    }
    const auto& o = parsed.value().as_object();

    SaveMetadata meta;
    std::int32_t ver_i = 0;
    std::string kind_str;
    if (!get_str(o, "schema_id", meta.schema_id) || meta.schema_id != kSaveSchemaId) {
        return fail_s<EnvelopeDecoded>(ErrorCode::SchemaValidationError, "Invalid schema_id", "SAVE_BAD_SCHEMA_ID");
    }
    if (!get_i32(o, "schema_version", ver_i) || ver_i < 0) {
        return fail_s<EnvelopeDecoded>(ErrorCode::SchemaValidationError, "Invalid schema_version", "SAVE_BAD_VERSION");
    }
    meta.schema_version = static_cast<std::uint32_t>(ver_i);
    if (meta.schema_version > kCurrentSaveSchemaVersion) {
        return fail_s<EnvelopeDecoded>(ErrorCode::InvalidValue,
                                       "Unsupported future save version: " + std::to_string(meta.schema_version),
                                       "SAVE_ERR_UNSUPPORTED_FUTURE_VERSION");
    }
    if (!get_str(o, "save_kind", kind_str)) {
        return fail_s<EnvelopeDecoded>(ErrorCode::SchemaValidationError, "Missing save_kind", "SAVE_BAD_KIND");
    }
    const auto kind_opt = str_to_save_kind(kind_str);
    if (!kind_opt.has_value()) {
        return fail_s<EnvelopeDecoded>(ErrorCode::SchemaValidationError, "Unknown save_kind", "SAVE_BAD_KIND");
    }
    meta.save_kind = *kind_opt;
    if (expected_kind.has_value() && meta.save_kind != *expected_kind) {
        return fail_s<EnvelopeDecoded>(ErrorCode::SchemaValidationError, "Save kind mismatch", "SAVE_KIND_MISMATCH");
    }

    get_str_opt(o, "app_version", meta.app_version);
    get_str_opt(o, "mcc_edition", meta.mcc_edition);
    get_str_opt(o, "ruleset_id", meta.ruleset_id);
    get_u64_hex(o, "saved_seq", meta.saved_seq);
    get_str_opt(o, "summary_label", meta.summary_label);

    if (!get_str(o, "checksum_algo", meta.checksum_algo) || meta.checksum_algo != kSaveChecksumAlgo) {
        return fail_s<EnvelopeDecoded>(ErrorCode::SchemaValidationError, "Unsupported checksum_algo", "SAVE_BAD_CHECKSUM_ALGO");
    }
    if (!get_str(o, "payload_checksum", meta.payload_checksum) || meta.payload_checksum.size() != 16) {
        return fail_s<EnvelopeDecoded>(ErrorCode::SchemaValidationError, "Missing payload_checksum", "SAVE_BAD_CHECKSUM");
    }
    const auto* payload_val = req_obj_field(o, "payload");
    if (!payload_val || !payload_val->is_object()) {
        return fail_s<EnvelopeDecoded>(ErrorCode::SchemaValidationError, "Missing payload object", "SAVE_MISSING_PAYLOAD");
    }

    const std::string recomputed = compute_fnv1a64_hex(cl::core::dump_json(*payload_val, false));
    if (recomputed != meta.payload_checksum) {
        return fail_s<EnvelopeDecoded>(ErrorCode::SchemaValidationError,
                                       "Payload checksum mismatch (file corrupted or tampered)",
                                       "SAVE_CHECKSUM_MISMATCH");
    }

    EnvelopeDecoded out;
    out.metadata = meta;
    out.migrated_from_version = meta.schema_version;

    // Note unknown top-level envelope keys cleanly (ignored without crashing).
    static const std::set<std::string> kKnownEnvKeys = {
        "schema_id", "schema_version", "save_kind", "app_version", "mcc_edition",
        "ruleset_id", "saved_seq", "summary_label", "checksum_algo", "payload_checksum", "payload"
    };
    for (const auto& [k, _] : o) {
        if (!kKnownEnvKeys.contains(k)) {
            out.warning_keys.push_back("UNKNOWN_ENV_FIELD:" + k);
        }
    }

    if (meta.schema_version < kCurrentSaveSchemaVersion) {
        auto mig = apply_migrations(*payload_val, meta.schema_version, kCurrentSaveSchemaVersion);
        if (!mig) return fail_s<EnvelopeDecoded>(mig.error().code, mig.error().message, mig.error().key);
        out.payload = mig.take_value();
        out.metadata.schema_version = kCurrentSaveSchemaVersion;
    } else {
        out.payload = *payload_val;
    }
    return Result<EnvelopeDecoded>::ok(std::move(out));
}

Result<SaveMetadata> SaveSerializer::inspect_metadata(const std::string& json_text,
                                                      const SaveOptions& options) const {
    auto env = unwrap_envelope(json_text, std::nullopt, options);
    if (!env) return fail_s<SaveMetadata>(env.error().code, env.error().message, env.error().key);
    return Result<SaveMetadata>::ok(std::move(env.value().metadata));
}

// ---------------- Career Serialization ----------------
Result<std::string> SaveSerializer::serialize_career(
    const cl::career::CareerWorldSnapshot& snapshot,
    const SaveMetadata& metadata,
    const SaveOptions& options) const {
    Obj p;
    Arr teams;
    for (const auto& [_, t] : snapshot.teams) teams.push_back(enc_team(t));
    p["teams"] = JsonValue(std::move(teams));

    Obj cats;
    for (const auto& [tid, cat] : snapshot.team_categories) {
        cats[tid] = static_cast<std::int32_t>(cat);
    }
    p["team_categories"] = JsonValue(std::move(cats));

    Arr players;
    for (const auto& [_, pl] : snapshot.players) players.push_back(enc_player(pl));
    p["players"] = JsonValue(std::move(players));

    Obj squads;
    for (const auto& [tid, pids] : snapshot.squads) squads[tid] = enc_str_vec(pids);
    p["squads"] = JsonValue(std::move(squads));

    Obj sels;
    for (const auto& [tid, sel] : snapshot.selections) sels[tid] = enc_selection(sel);
    p["selections"] = JsonValue(std::move(sels));

    return wrap_envelope(SaveKind::Career, metadata, JsonValue(std::move(p)), options);
}

Result<LoadResult<cl::career::CareerWorldSnapshot>> SaveSerializer::deserialize_career(
    const std::string& json_text,
    const SaveOptions& options) const {
    auto env = unwrap_envelope(json_text, SaveKind::Career, options);
    if (!env) {
        return fail_s<LoadResult<cl::career::CareerWorldSnapshot>>(
            env.error().code, env.error().message, env.error().key);
    }
    const auto& po = env.value().payload.as_object();
    const auto* tj = req_obj_field(po, "teams");
    const auto* cj = req_obj_field(po, "team_categories");
    const auto* pj = req_obj_field(po, "players");
    const auto* sqj = req_obj_field(po, "squads");
    const auto* selj = req_obj_field(po, "selections");
    if (!tj || !tj->is_array() || !cj || !cj->is_object() ||
        !pj || !pj->is_array() || !sqj || !sqj->is_object() ||
        !selj || !selj->is_object()) {
        return fail_s<LoadResult<cl::career::CareerWorldSnapshot>>(
            ErrorCode::SchemaValidationError, "Career payload missing required fields", "SAVE_CAREER_MISSING_FIELDS");
    }

    cl::career::CareerWorldSnapshot snap;
    for (const auto& e : tj->as_array()) {
        cl::core::Team t;
        if (!dec_team(e, t)) {
            return fail_s<LoadResult<cl::career::CareerWorldSnapshot>>(
                ErrorCode::SchemaValidationError, "Invalid team entry", "SAVE_CAREER_BAD_TEAM");
        }
        snap.teams.insert_or_assign(t.id, std::move(t));
    }
    for (const auto& [tid, cv] : cj->as_object()) {
        if (!cv.is_int() || cv.as_int() < 0 || cv.as_int() > 2) {
            return fail_s<LoadResult<cl::career::CareerWorldSnapshot>>(
                ErrorCode::SchemaValidationError, "Invalid team category", "SAVE_CAREER_BAD_CAT");
        }
        snap.team_categories.insert_or_assign(tid, static_cast<cl::career::TeamCategory>(cv.as_int()));
    }
    for (const auto& e : pj->as_array()) {
        cl::core::Player pl;
        if (!dec_player(e, pl)) {
            return fail_s<LoadResult<cl::career::CareerWorldSnapshot>>(
                ErrorCode::SchemaValidationError, "Invalid player entry", "SAVE_CAREER_BAD_PLAYER");
        }
        snap.players.insert_or_assign(pl.id, std::move(pl));
    }
    for (const auto& [tid, sv] : sqj->as_object()) {
        if (!sv.is_array()) {
            return fail_s<LoadResult<cl::career::CareerWorldSnapshot>>(
                ErrorCode::SchemaValidationError, "Invalid squad array", "SAVE_CAREER_BAD_SQUAD");
        }
        std::vector<cl::core::PlayerId> pids;
        for (const auto& pid : sv.as_array()) {
            if (!pid.is_string()) {
                return fail_s<LoadResult<cl::career::CareerWorldSnapshot>>(
                    ErrorCode::SchemaValidationError, "Invalid squad player ID", "SAVE_CAREER_BAD_SQUAD");
            }
            pids.push_back(pid.as_string());
        }
        snap.squads.insert_or_assign(tid, std::move(pids));
    }
    for (const auto& [tid, sv] : selj->as_object()) {
        cl::career::MatchdaySelection sel;
        if (!dec_selection(sv, sel)) {
            return fail_s<LoadResult<cl::career::CareerWorldSnapshot>>(
                ErrorCode::SchemaValidationError, "Invalid selection entry", "SAVE_CAREER_BAD_SELECTION");
        }
        snap.selections.insert_or_assign(tid, std::move(sel));
    }

    // Reuse TeamManager atomic validator to catch any FK or duplicate violations!
    cl::career::TeamManager validator;
    auto vr = validator.import_snapshot(snap);
    if (!vr) {
        return fail_s<LoadResult<cl::career::CareerWorldSnapshot>>(
            vr.error().code, vr.error().message, vr.error().key);
    }

    LoadResult<cl::career::CareerWorldSnapshot> out;
    out.data = std::move(snap);
    out.metadata = std::move(env.value().metadata);
    out.migrated_from_version = env.value().migrated_from_version;
    out.warning_keys = std::move(env.value().warning_keys);
    return Result<LoadResult<cl::career::CareerWorldSnapshot>>::ok(std::move(out));
}

// ---------------- Auction Serialization ----------------
Result<std::string> SaveSerializer::serialize_auction(
    const cl::auction::AuctionCheckpointState& cp,
    const SaveMetadata& metadata,
    const SaveOptions& options) const {
    Obj p;
    p["phase"] = static_cast<std::int32_t>(cp.phase);
    p["participating_teams"] = enc_str_vec(cp.participating_teams);
    p["current_lot_index"] = cp.current_lot_index;
    p["is_accelerated_round"] = cp.is_accelerated_round;
    p["current_high_bidder_id"] = cp.current_high_bidder_id;
    p["current_high_bid"] = cp.current_high_bid;
    p["rtm_eligible_team_id"] = cp.rtm_eligible_team_id ? JsonValue(*cp.rtm_eligible_team_id) : JsonValue(nullptr);
    p["passed_teams"] = enc_str_set(cp.passed_teams);
    p["unsold_pool"] = enc_str_vec(cp.unsold_pool);
    p["next_event_seq"] = u64_to_hex16(cp.next_event_seq);
    p["total_bids_accepted"] = u64_to_hex16(static_cast<std::uint64_t>(cp.total_bids_accepted));
    p["total_bids_rejected"] = u64_to_hex16(static_cast<std::uint64_t>(cp.total_bids_rejected));

    // Config
    Obj cfg;
    cfg["starting_purse"] = cp.config.preset.starting_purse;
    cfg["min_squad"] = cp.config.preset.min_squad;
    cfg["max_squad"] = cp.config.preset.max_squad;
    cfg["max_overseas_squad"] = cp.config.preset.max_overseas_squad;
    cfg["max_retentions"] = cp.config.preset.max_retentions;
    Arr slabs;
    for (auto s : cp.config.preset.retention_slabs) slabs.push_back(JsonValue(s));
    cfg["retention_slabs"] = JsonValue(std::move(slabs));
    cfg["max_rtm_cards"] = cp.config.preset.max_rtm_cards;
    cfg["lowest_base_price"] = cp.config.preset.lowest_base_price;
    Arr tiers;
    for (const auto& t : cp.config.increment_tiers) {
        Obj to;
        to["below"] = t.below_amount ? JsonValue(*t.below_amount) : JsonValue(nullptr);
        to["step"] = t.step;
        tiers.push_back(JsonValue(std::move(to)));
    }
    cfg["increment_tiers"] = JsonValue(std::move(tiers));
    cfg["xi_rules"] = enc_xi_rules(cp.config.xi_rules);
    cfg["squad_policy"] = enc_squad_policy(cp.config.squad_policy);
    cfg["allow_rtm"] = cp.config.allow_rtm;
    cfg["allow_accelerated_round"] = cp.config.allow_accelerated_round;
    cfg["require_prev_team"] = cp.config.require_previous_team_for_retention;
    cfg["max_retained_overseas"] = cp.config.max_retained_overseas;
    cfg["lot_timer_sec"] = cp.config.lot_timer_sec;
    cfg["anti_snipe_sec"] = cp.config.anti_snipe_extension_sec;
    p["config"] = JsonValue(std::move(cfg));

    Obj tstates;
    for (const auto& [tid, ts] : cp.team_states) {
        Obj to;
        to["team_id"] = ts.team_id;
        to["starting_purse"] = ts.starting_purse;
        to["remaining_purse"] = ts.remaining_purse;
        to["retained_player_ids"] = enc_str_vec(ts.retained_player_ids);
        to["squad_player_ids"] = enc_str_vec(ts.squad_player_ids);
        to["rtm_cards_remaining"] = ts.rtm_cards_remaining;
        to["overseas_count"] = ts.overseas_count;
        Obj rc;
        for (const auto& [role, cnt] : ts.role_fill_counts) {
            rc[std::to_string(static_cast<std::int32_t>(role))] = cnt;
        }
        to["role_fill_counts"] = JsonValue(std::move(rc));
        tstates[tid] = JsonValue(std::move(to));
    }
    p["team_states"] = JsonValue(std::move(tstates));

    Obj rcosts;
    for (const auto& [pid, c] : cp.retained_costs) rcosts[pid] = c;
    p["retained_costs"] = JsonValue(std::move(rcosts));

    Arr lots;
    for (const auto& lot : cp.lots) {
        Obj lo;
        lo["lot_index"] = lot.lot_index;
        lo["set_name"] = lot.set_name;
        lo["player_id"] = lot.player_id;
        lo["base_price"] = lot.base_price;
        lo["status"] = static_cast<std::int32_t>(lot.status);
        lo["winning_team_id"] = lot.winning_team_id;
        lo["final_price"] = lot.final_price;
        Arr bh;
        for (const auto& be : lot.bid_history) {
            Obj bo;
            bo["team_id"] = be.team_id;
            bo["amount"] = be.amount;
            bo["seq_hex"] = u64_to_hex16(be.timestamp_seq);
            bo["is_rtm"] = be.is_rtm;
            bh.push_back(JsonValue(std::move(bo)));
        }
        lo["bid_history"] = JsonValue(std::move(bh));
        Arr exs;
        for (const auto& er : lot.ai_exit_reasons) {
            Obj eo;
            eo["team_id"] = er.team_id;
            eo["max_valuation"] = er.max_valuation;
            eo["reason_code"] = static_cast<std::int32_t>(er.reason_code);
            eo["tokens"] = enc_str_map(er.explanation_tokens);
            exs.push_back(JsonValue(std::move(eo)));
        }
        lo["ai_exit_reasons"] = JsonValue(std::move(exs));
        lots.push_back(JsonValue(std::move(lo)));
    }
    p["lots"] = JsonValue(std::move(lots));

    Arr evs;
    for (const auto& ev : cp.events) {
        Obj eo;
        eo["seq_hex"] = u64_to_hex16(ev.seq);
        eo["type"] = static_cast<std::int32_t>(ev.type);
        eo["lot_index"] = ev.lot_index;
        eo["team_id"] = ev.team_id;
        eo["player_id"] = ev.player_id;
        eo["amount"] = ev.amount;
        eo["code_key"] = ev.code_key;
        eo["detail"] = ev.detail;
        evs.push_back(JsonValue(std::move(eo)));
    }
    p["events"] = JsonValue(std::move(evs));

    return wrap_envelope(SaveKind::Auction, metadata, JsonValue(std::move(p)), options);
}

Result<LoadResult<cl::auction::AuctionCheckpointState>> SaveSerializer::deserialize_auction(
    const std::string& json_text,
    const SaveOptions& options) const {
    auto env = unwrap_envelope(json_text, SaveKind::Auction, options);
    if (!env) {
        return fail_s<LoadResult<cl::auction::AuctionCheckpointState>>(
            env.error().code, env.error().message, env.error().key);
    }
    const auto& po = env.value().payload.as_object();
    cl::auction::AuctionCheckpointState cp;
    std::uint64_t acc = 0, rej = 0;

    const auto* cfgj = req_obj_field(po, "config");
    const auto* tsj = req_obj_field(po, "team_states");
    const auto* rcj = req_obj_field(po, "retained_costs");
    const auto* lj = req_obj_field(po, "lots");
    const auto* ej = req_obj_field(po, "events");
    if (!cfgj || !cfgj->is_object() || !tsj || !tsj->is_object() ||
        !rcj || !rcj->is_object() || !lj || !lj->is_array() || !ej || !ej->is_array()) {
        return fail_s<LoadResult<cl::auction::AuctionCheckpointState>>(
            ErrorCode::SchemaValidationError, "Auction payload missing required fields", "SAVE_AUCTION_BAD_FIELDS");
    }

    if (!(get_enum_u8(po, "phase", cp.phase, 6) &&
          dec_str_vec(po, "participating_teams", cp.participating_teams) &&
          get_i32(po, "current_lot_index", cp.current_lot_index) &&
          get_bool(po, "is_accelerated_round", cp.is_accelerated_round) &&
          get_str_opt(po, "current_high_bidder_id", cp.current_high_bidder_id) &&
          get_i64(po, "current_high_bid", cp.current_high_bid) &&
          get_opt_str(po, "rtm_eligible_team_id", cp.rtm_eligible_team_id) &&
          dec_str_set(po, "passed_teams", cp.passed_teams) &&
          dec_str_vec(po, "unsold_pool", cp.unsold_pool) &&
          get_u64_hex(po, "next_event_seq", cp.next_event_seq) &&
          get_u64_hex(po, "total_bids_accepted", acc) &&
          get_u64_hex(po, "total_bids_rejected", rej))) {
        return fail_s<LoadResult<cl::auction::AuctionCheckpointState>>(
            ErrorCode::SchemaValidationError, "Invalid auction header fields", "SAVE_AUCTION_BAD_HEADER");
    }
    cp.total_bids_accepted = static_cast<std::size_t>(acc);
    cp.total_bids_rejected = static_cast<std::size_t>(rej);

    const auto& co = cfgj->as_object();
    const auto* slj = req_obj_field(co, "retention_slabs");
    const auto* trj = req_obj_field(co, "increment_tiers");
    const auto* xij = req_obj_field(co, "xi_rules");
    const auto* spj = req_obj_field(co, "squad_policy");
    if (!slj || !slj->is_array() || !trj || !trj->is_array() || !xij || !spj) {
        return fail_s<LoadResult<cl::auction::AuctionCheckpointState>>(
            ErrorCode::SchemaValidationError, "Invalid auction config", "SAVE_AUCTION_BAD_CFG");
    }
    if (!(get_i64(co, "starting_purse", cp.config.preset.starting_purse) &&
          get_i32(co, "min_squad", cp.config.preset.min_squad) &&
          get_i32(co, "max_squad", cp.config.preset.max_squad) &&
          get_i32(co, "max_overseas_squad", cp.config.preset.max_overseas_squad) &&
          get_i32(co, "max_retentions", cp.config.preset.max_retentions) &&
          get_i32(co, "max_rtm_cards", cp.config.preset.max_rtm_cards) &&
          get_i64(co, "lowest_base_price", cp.config.preset.lowest_base_price) &&
          dec_xi_rules(*xij, cp.config.xi_rules) &&
          dec_squad_policy(*spj, cp.config.squad_policy) &&
          get_bool(co, "allow_rtm", cp.config.allow_rtm) &&
          get_bool(co, "allow_accelerated_round", cp.config.allow_accelerated_round) &&
          get_bool(co, "require_prev_team", cp.config.require_previous_team_for_retention) &&
          get_i32(co, "max_retained_overseas", cp.config.max_retained_overseas) &&
          get_i32(co, "lot_timer_sec", cp.config.lot_timer_sec) &&
          get_i32(co, "anti_snipe_sec", cp.config.anti_snipe_extension_sec))) {
        return fail_s<LoadResult<cl::auction::AuctionCheckpointState>>(
            ErrorCode::SchemaValidationError, "Invalid auction config values", "SAVE_AUCTION_BAD_CFG");
    }
    for (const auto& sv : slj->as_array()) {
        if (!sv.is_int()) return fail_s<LoadResult<cl::auction::AuctionCheckpointState>>(
            ErrorCode::SchemaValidationError, "Invalid slab", "SAVE_AUCTION_BAD_CFG");
        cp.config.preset.retention_slabs.push_back(sv.as_int());
    }
    for (const auto& tv : trj->as_array()) {
        if (!tv.is_object()) return fail_s<LoadResult<cl::auction::AuctionCheckpointState>>(
            ErrorCode::SchemaValidationError, "Invalid increment tier", "SAVE_AUCTION_BAD_CFG");
        cl::core::IncrementTier t;
        if (!get_opt_i64(tv.as_object(), "below", t.below_amount) ||
            !get_i64(tv.as_object(), "step", t.step)) {
            return fail_s<LoadResult<cl::auction::AuctionCheckpointState>>(
                ErrorCode::SchemaValidationError, "Invalid increment tier fields", "SAVE_AUCTION_BAD_CFG");
        }
        cp.config.increment_tiers.push_back(t);
    }

    for (const auto& [tid, tv] : tsj->as_object()) {
        if (!tv.is_object()) return fail_s<LoadResult<cl::auction::AuctionCheckpointState>>(
            ErrorCode::SchemaValidationError, "Invalid team state", "SAVE_AUCTION_BAD_TEAM");
        const auto& to = tv.as_object();
        cl::core::TeamAuctionState st;
        if (!(get_str(to, "team_id", st.team_id) &&
              get_i64(to, "starting_purse", st.starting_purse) &&
              get_i64(to, "remaining_purse", st.remaining_purse) &&
              dec_str_vec(to, "retained_player_ids", st.retained_player_ids) &&
              dec_str_vec(to, "squad_player_ids", st.squad_player_ids) &&
              get_i32(to, "rtm_cards_remaining", st.rtm_cards_remaining) &&
              get_i32(to, "overseas_count", st.overseas_count))) {
            return fail_s<LoadResult<cl::auction::AuctionCheckpointState>>(
                ErrorCode::SchemaValidationError, "Invalid team state fields", "SAVE_AUCTION_BAD_TEAM");
        }
        if (const auto* rfc = req_obj_field(to, "role_fill_counts"); rfc && rfc->is_object()) {
            for (const auto& [rk, rv] : rfc->as_object()) {
                if (!rv.is_int()) return fail_s<LoadResult<cl::auction::AuctionCheckpointState>>(
                    ErrorCode::SchemaValidationError, "Invalid role fill count", "SAVE_AUCTION_BAD_TEAM");
                if (rk.size() != 1 || rk[0] < '0' || rk[0] > '5') {
                    return fail_s<LoadResult<cl::auction::AuctionCheckpointState>>(
                        ErrorCode::SchemaValidationError, "Invalid role index", "SAVE_AUCTION_BAD_TEAM");
                }
                const int ri = rk[0] - '0';
                st.role_fill_counts.insert_or_assign(static_cast<cl::core::PrimaryRole>(ri),
                                                     static_cast<std::int32_t>(rv.as_int()));
            }
        }
        if (st.remaining_purse < 0) {
            return fail_s<LoadResult<cl::auction::AuctionCheckpointState>>(
                ErrorCode::OutOfRange, "Negative remaining purse in save", "SAVE_AUCTION_NEG_PURSE");
        }
        cp.team_states.insert_or_assign(tid, std::move(st));
    }

    for (const auto& [pid, cv] : rcj->as_object()) {
        if (!cv.is_int()) return fail_s<LoadResult<cl::auction::AuctionCheckpointState>>(
            ErrorCode::SchemaValidationError, "Invalid retained cost", "SAVE_AUCTION_BAD_RETAINED");
        cp.retained_costs.insert_or_assign(pid, cv.as_int());
    }

    for (const auto& lv : lj->as_array()) {
        if (!lv.is_object()) return fail_s<LoadResult<cl::auction::AuctionCheckpointState>>(
            ErrorCode::SchemaValidationError, "Invalid lot entry", "SAVE_AUCTION_BAD_LOT");
        const auto& lo = lv.as_object();
        cl::core::AuctionLotRecord lot;
        const auto* bhj = req_obj_field(lo, "bid_history");
        const auto* exj = req_obj_field(lo, "ai_exit_reasons");
        if (!bhj || !bhj->is_array() || !exj || !exj->is_array() ||
            !(get_i32(lo, "lot_index", lot.lot_index) &&
              get_str_opt(lo, "set_name", lot.set_name) &&
              get_str(lo, "player_id", lot.player_id) &&
              get_i64(lo, "base_price", lot.base_price) &&
              get_enum_u8(lo, "status", lot.status, 4) &&
              get_str_opt(lo, "winning_team_id", lot.winning_team_id) &&
              get_i64(lo, "final_price", lot.final_price))) {
            return fail_s<LoadResult<cl::auction::AuctionCheckpointState>>(
                ErrorCode::SchemaValidationError, "Invalid lot fields", "SAVE_AUCTION_BAD_LOT");
        }
        for (const auto& bv : bhj->as_array()) {
            if (!bv.is_object()) return fail_s<LoadResult<cl::auction::AuctionCheckpointState>>(
                ErrorCode::SchemaValidationError, "Invalid bid entry", "SAVE_AUCTION_BAD_BID");
            cl::core::BidEntry be;
            if (!(get_str(bv.as_object(), "team_id", be.team_id) &&
                  get_i64(bv.as_object(), "amount", be.amount) &&
                  get_u64_hex(bv.as_object(), "seq_hex", be.timestamp_seq) &&
                  get_bool(bv.as_object(), "is_rtm", be.is_rtm))) {
                return fail_s<LoadResult<cl::auction::AuctionCheckpointState>>(
                    ErrorCode::SchemaValidationError, "Invalid bid fields", "SAVE_AUCTION_BAD_BID");
            }
            lot.bid_history.push_back(std::move(be));
        }
        for (const auto& ev : exj->as_array()) {
            if (!ev.is_object()) return fail_s<LoadResult<cl::auction::AuctionCheckpointState>>(
                ErrorCode::SchemaValidationError, "Invalid AI exit entry", "SAVE_AUCTION_BAD_EXIT");
            cl::core::AIExitReason er;
            if (!(get_str(ev.as_object(), "team_id", er.team_id) &&
                  get_i64(ev.as_object(), "max_valuation", er.max_valuation) &&
                  get_enum_u8(ev.as_object(), "reason_code", er.reason_code, 7) &&
                  dec_str_map(ev.as_object(), "tokens", er.explanation_tokens))) {
                return fail_s<LoadResult<cl::auction::AuctionCheckpointState>>(
                    ErrorCode::SchemaValidationError, "Invalid AI exit fields", "SAVE_AUCTION_BAD_EXIT");
            }
            lot.ai_exit_reasons.push_back(std::move(er));
        }
        cp.lots.push_back(std::move(lot));
    }

    for (const auto& ev : ej->as_array()) {
        if (!ev.is_object()) return fail_s<LoadResult<cl::auction::AuctionCheckpointState>>(
            ErrorCode::SchemaValidationError, "Invalid auction event", "SAVE_AUCTION_BAD_EVENT");
        cl::auction::AuctionEvent ae;
        if (!(get_u64_hex(ev.as_object(), "seq_hex", ae.seq) &&
              get_enum_u8(ev.as_object(), "type", ae.type, 15) &&
              get_i32(ev.as_object(), "lot_index", ae.lot_index) &&
              get_str_opt(ev.as_object(), "team_id", ae.team_id) &&
              get_str_opt(ev.as_object(), "player_id", ae.player_id) &&
              get_i64(ev.as_object(), "amount", ae.amount) &&
              get_str_opt(ev.as_object(), "code_key", ae.code_key) &&
              get_str_opt(ev.as_object(), "detail", ae.detail))) {
            return fail_s<LoadResult<cl::auction::AuctionCheckpointState>>(
                ErrorCode::SchemaValidationError, "Invalid auction event fields", "SAVE_AUCTION_BAD_EVENT");
        }
        cp.events.push_back(std::move(ae));
    }

    LoadResult<cl::auction::AuctionCheckpointState> out;
    out.data = std::move(cp);
    out.metadata = std::move(env.value().metadata);
    out.migrated_from_version = env.value().migrated_from_version;
    out.warning_keys = std::move(env.value().warning_keys);
    return Result<LoadResult<cl::auction::AuctionCheckpointState>>::ok(std::move(out));
}

// ---------------- Match Serialization ----------------
Result<std::string> SaveSerializer::serialize_match(
    const cl::match::MatchCheckpointState& cp,
    const SaveMetadata& metadata,
    const SaveOptions& options) const {
    auto enc_team_cp = [](const cl::match::MatchTeamCheckpoint& t) {
        Obj o;
        o["team"] = enc_team(t.team);
        o["selection"] = enc_selection(t.selection);
        Arr pls;
        for (const auto& p : t.xi_players) pls.push_back(enc_player(p));
        o["xi_players"] = JsonValue(std::move(pls));
        Arr ds;
        for (const auto& d : t.dyn_states) ds.push_back(enc_dyn_state(d));
        o["dyn_states"] = JsonValue(std::move(ds));
        o["legal_balls_bowled"] = enc_i32_vec(t.legal_balls_bowled);
        o["overs_completed"] = enc_i32_vec(t.overs_completed);
        o["so_prior_bowlers"] = enc_str_set(t.so_prior_bowlers);
        o["so_dismissed_batters"] = enc_str_set(t.so_dismissed_batters);
        o["keeper_idx"] = t.keeper_idx;
        return JsonValue(std::move(o));
    };

    Obj p;
    p["phase"] = static_cast<std::int32_t>(cp.phase);
    p["rng_seed_hex"] = u64_to_hex16(cp.rng_initial_seed);
    Arr rs;
    for (auto w : cp.rng_state) rs.push_back(JsonValue(u64_to_hex16(w)));
    p["rng_state_hex"] = JsonValue(std::move(rs));
    p["digest_hex"] = u64_to_hex16(cp.digest_hash);
    p["next_event_seq"] = u64_to_hex16(cp.next_event_seq);
    p["super_overs_completed"] = cp.super_overs_completed;
    p["main_inn2_batted_a"] = cp.main_innings_2_batted_a;
    p["pending_so_second_nom"] = cp.pending_so_second_nom ? enc_so_nom(*cp.pending_so_second_nom) : JsonValue(nullptr);
    p["pitch_state"] = enc_pitch_state(cp.pitch_state);
    p["team_a"] = enc_team_cp(cp.team_a);
    p["team_b"] = enc_team_cp(cp.team_b);

    // Config
    Obj cfg;
    cfg["match_id"] = cp.config.match_id;
    cfg["ruleset_id"] = cp.config.ruleset_id;
    cfg["preset"] = enc_match_preset(cp.config.preset);
    cfg["super_over_rules"] = enc_so_rules(cp.config.super_over_rules);
    cfg["xi_rules"] = enc_xi_rules(cp.config.xi_rules);
    cfg["squad_policy"] = enc_squad_policy(cp.config.squad_policy);
    cfg["max_subs"] = cp.config.selection_limits.max_substitutes;
    cfg["max_res"] = cp.config.selection_limits.max_reserves;
    cfg["allow_subs"] = cp.config.selection_limits.allow_substitutes;
    cfg["allow_res"] = cp.config.selection_limits.allow_reserves;
    cfg["ball_size"] = cp.config.ball_size;
    cfg["pitch_profile"] = static_cast<std::int32_t>(cp.config.pitch_profile);
    cfg["straight_m"] = cp.config.boundary_m.straight_m;
    cfg["square_m"] = cp.config.boundary_m.square_m;
    cfg["dt_bits"] = double_to_hex16(cp.config.physics_dt_sec);
    cfg["max_super_overs"] = cp.config.max_super_overs;
    cfg["record_ball_events"] = cp.config.record_ball_events;
    cfg["record_traj"] = cp.config.record_trajectory_samples;
    p["config"] = JsonValue(std::move(cfg));

    // Active innings
    Obj ac;
    ac["is_so"] = cp.active.is_super_over;
    ac["so_num"] = cp.active.super_over_number;
    ac["inn_idx"] = cp.active.innings_index;
    ac["bat_is_a"] = cp.active.batting_is_a;
    ac["preset"] = enc_match_preset(cp.active.preset);
    Obj rst;
    rst["legal_balls"] = cp.active.rules_state.legal_balls_in_innings;
    rst["total_runs"] = cp.active.rules_state.total_runs;
    rst["wickets_lost"] = cp.active.rules_state.wickets_lost;
    rst["over_number"] = cp.active.rules_state.over_number;
    rst["ball_in_over"] = cp.active.rules_state.ball_in_over;
    rst["free_hit"] = cp.active.rules_state.is_free_hit_active;
    rst["striker_id"] = cp.active.rules_state.striker_id;
    rst["non_striker_id"] = cp.active.rules_state.non_striker_id;
    rst["prev_bowler_id"] = cp.active.rules_state.previous_over_bowler_id;
    rst["target_runs"] = cp.active.rules_state.target_runs ? JsonValue(*cp.active.rules_state.target_runs) : JsonValue(nullptr);
    ac["rules_state"] = JsonValue(std::move(rst));
    ac["card"] = enc_innings_card(cp.active.card);
    ac["batter_order_indices"] = enc_i32_vec(cp.active.batter_order_indices);
    ac["bat_card_slot"] = enc_i32_vec(cp.active.bat_card_slot);
    ac["bowl_card_slot"] = enc_i32_vec(cp.active.bowl_card_slot);
    ac["balls_faced"] = enc_i32_vec(cp.active.balls_faced_this_innings);
    ac["striker_pos"] = cp.active.striker_order_pos;
    ac["non_striker_pos"] = cp.active.non_striker_order_pos;
    ac["next_batter_pos"] = cp.active.next_batter_order_pos;
    ac["cur_bowler_idx"] = cp.active.current_bowler_xi_idx;
    ac["need_new_bowler"] = cp.active.need_new_bowler;
    ac["cur_ov_runs"] = cp.active.current_over_bowler_runs;
    ac["active_partnership"] = enc_partnership(cp.active.active_partnership);
    ac["so_allowed_bowlers"] = enc_i32_vec(cp.active.so_allowed_bowler_xi);
    ac["so_max_wickets"] = cp.active.so_max_wickets;
    ac["inn_overs_bowled"] = enc_i32_vec(cp.active.innings_overs_bowled_by_xi);
    p["active"] = JsonValue(std::move(ac));

    // Scorecard
    Obj sc;
    sc["match_id"] = cp.scorecard.match_id;
    sc["seed_hex"] = u64_to_hex16(cp.scorecard.seed);
    sc["ruleset_id"] = cp.scorecard.ruleset_id;
    sc["team_a_id"] = cp.scorecard.team_a_id;
    sc["team_b_id"] = cp.scorecard.team_b_id;
    Obj toss;
    toss["caller"] = cp.scorecard.toss.caller_team_id;
    toss["winner"] = cp.scorecard.toss.winner_team_id;
    toss["decision"] = static_cast<std::int32_t>(cp.scorecard.toss.decision);
    toss["key"] = cp.scorecard.toss.decision_key;
    sc["toss"] = JsonValue(std::move(toss));
    sc["innings_1"] = enc_innings_card(cp.scorecard.innings_1);
    sc["innings_2"] = enc_innings_card(cp.scorecard.innings_2);
    Arr sos;
    for (const auto& so : cp.scorecard.super_overs) {
        Obj s;
        s["num"] = so.super_over_number;
        s["inn1"] = enc_innings_card(so.innings_1);
        s["inn2"] = enc_innings_card(so.innings_2);
        s["status"] = static_cast<std::int32_t>(so.outcome.status);
        s["winner_side"] = static_cast<std::int32_t>(so.outcome.winner_side);
        s["margin_runs"] = so.outcome.margin_runs;
        s["margin_wickets"] = so.outcome.margin_wickets;
        s["loc_key"] = so.outcome.localization_key;
        sos.push_back(JsonValue(std::move(s)));
    }
    sc["super_overs"] = JsonValue(std::move(sos));
    sc["winner_team_id"] = cp.scorecard.winner_team_id;
    sc["outcome_status"] = static_cast<std::int32_t>(cp.scorecard.outcome_status);
    sc["margin_runs"] = cp.scorecard.margin_runs;
    sc["margin_wickets"] = cp.scorecard.margin_wickets;
    sc["win_margin_key"] = cp.scorecard.win_margin_key;
    sc["is_tie"] = cp.scorecard.is_tie;
    sc["is_standalone_so"] = cp.scorecard.is_standalone_super_over;
    sc["digest_hex"] = u64_to_hex16(cp.scorecard.event_digest_hash);
    p["scorecard"] = JsonValue(std::move(sc));

    Arr evs;
    evs.reserve(cp.event_log.size());
    for (const auto& ev : cp.event_log) {
        evs.push_back(enc_match_event(ev, options.include_trajectory_samples));
    }
    p["events"] = JsonValue(std::move(evs));

    return wrap_envelope(SaveKind::Match, metadata, JsonValue(std::move(p)), options);
}

Result<LoadResult<cl::match::MatchCheckpointState>> SaveSerializer::deserialize_match(
    const std::string& json_text,
    const SaveOptions& options) const {
    auto env = unwrap_envelope(json_text, SaveKind::Match, options);
    if (!env) {
        return fail_s<LoadResult<cl::match::MatchCheckpointState>>(
            env.error().code, env.error().message, env.error().key);
    }
    const auto& po = env.value().payload.as_object();
    cl::match::MatchCheckpointState cp;

    auto dec_team_cp = [](const JsonValue& jv, cl::match::MatchTeamCheckpoint& t) -> bool {
        if (!jv.is_object()) return false;
        const auto& o = jv.as_object();
        const auto* tj = req_obj_field(o, "team");
        const auto* sj = req_obj_field(o, "selection");
        const auto* pj = req_obj_field(o, "xi_players");
        const auto* dj = req_obj_field(o, "dyn_states");
        if (!tj || !sj || !pj || !pj->is_array() || !dj || !dj->is_array()) return false;
        if (!dec_team(*tj, t.team) || !dec_selection(*sj, t.selection)) return false;
        t.xi_players.clear();
        for (const auto& e : pj->as_array()) {
            cl::core::Player pl;
            if (!dec_player(e, pl)) return false;
            t.xi_players.push_back(std::move(pl));
        }
        t.dyn_states.clear();
        for (const auto& e : dj->as_array()) {
            cl::core::PlayerDynamicState ds;
            if (!dec_dyn_state(e, ds)) return false;
            t.dyn_states.push_back(std::move(ds));
        }
        return dec_i32_vec(o, "legal_balls_bowled", t.legal_balls_bowled) &&
               dec_i32_vec(o, "overs_completed", t.overs_completed) &&
               dec_str_set(o, "so_prior_bowlers", t.so_prior_bowlers) &&
               dec_str_set(o, "so_dismissed_batters", t.so_dismissed_batters) &&
               get_i32(o, "keeper_idx", t.keeper_idx);
    };

    const auto* rngj = req_obj_field(po, "rng_state_hex");
    const auto* psj = req_obj_field(po, "pitch_state");
    const auto* taj = req_obj_field(po, "team_a");
    const auto* tbj = req_obj_field(po, "team_b");
    const auto* cfgj = req_obj_field(po, "config");
    const auto* acj = req_obj_field(po, "active");
    const auto* scj = req_obj_field(po, "scorecard");
    const auto* evj = req_obj_field(po, "events");
    if (!rngj || !rngj->is_array() || rngj->as_array().size() != 4 ||
        !psj || !taj || !tbj || !cfgj || !cfgj->is_object() ||
        !acj || !acj->is_object() || !scj || !scj->is_object() ||
        !evj || !evj->is_array()) {
        return fail_s<LoadResult<cl::match::MatchCheckpointState>>(
            ErrorCode::SchemaValidationError, "Match payload missing required fields", "SAVE_MATCH_BAD_FIELDS");
    }

    std::uint32_t next_seq32 = 0;
    if (!(get_enum_u8(po, "phase", cp.phase, 9) &&
          get_u64_hex(po, "rng_seed_hex", cp.rng_initial_seed) &&
          get_u64_hex(po, "digest_hex", cp.digest_hash) &&
          get_u32_hex(po, "next_event_seq", next_seq32) &&
          get_i32(po, "super_overs_completed", cp.super_overs_completed) &&
          get_bool(po, "main_inn2_batted_a", cp.main_innings_2_batted_a))) {
        return fail_s<LoadResult<cl::match::MatchCheckpointState>>(
            ErrorCode::SchemaValidationError, "Invalid match header fields", "SAVE_MATCH_BAD_HEADER");
    }
    cp.next_event_seq = next_seq32;

    for (std::size_t i = 0; i < 4; ++i) {
        if (!rngj->as_array()[i].is_string()) {
            return fail_s<LoadResult<cl::match::MatchCheckpointState>>(
                ErrorCode::SchemaValidationError, "RNG state entry must be hex16 string", "SAVE_MATCH_BAD_RNG");
        }
        auto w = hex16_to_u64(rngj->as_array()[i].as_string());
        if (!w) return fail_s<LoadResult<cl::match::MatchCheckpointState>>(
            w.error().code, w.error().message, "SAVE_MATCH_BAD_RNG");
        cp.rng_state[i] = w.value();
    }
    if (cp.phase != cl::match::MatchPhase::Uninitialized &&
        cp.rng_state[0] == 0 && cp.rng_state[1] == 0 &&
        cp.rng_state[2] == 0 && cp.rng_state[3] == 0) {
        return fail_s<LoadResult<cl::match::MatchCheckpointState>>(
            ErrorCode::InvalidValue, "Degenerate all-zero RNG state rejected", "SAVE_MATCH_ZERO_RNG");
    }

    if (const auto* nomj = req_obj_field(po, "pending_so_second_nom"); nomj && !nomj->is_null()) {
        cl::rules::SuperOverNomination nom;
        if (!dec_so_nom(*nomj, nom)) {
            return fail_s<LoadResult<cl::match::MatchCheckpointState>>(
                ErrorCode::SchemaValidationError, "Invalid pending_so_second_nom", "SAVE_MATCH_BAD_NOM");
        }
        cp.pending_so_second_nom = std::move(nom);
    }

    if (!dec_pitch_state(*psj, cp.pitch_state)) {
        return fail_s<LoadResult<cl::match::MatchCheckpointState>>(
            ErrorCode::SchemaValidationError, "Invalid or non-finite pitch_state", "SAVE_MATCH_BAD_PITCH");
    }
    if (!dec_team_cp(*taj, cp.team_a) || !dec_team_cp(*tbj, cp.team_b)) {
        return fail_s<LoadResult<cl::match::MatchCheckpointState>>(
            ErrorCode::SchemaValidationError, "Invalid team checkpoint data", "SAVE_MATCH_BAD_TEAM");
    }

    // Config
    const auto& co = cfgj->as_object();
    const auto* prj = req_obj_field(co, "preset");
    const auto* srj = req_obj_field(co, "super_over_rules");
    const auto* xrj = req_obj_field(co, "xi_rules");
    const auto* spj = req_obj_field(co, "squad_policy");
    if (!prj || !srj || !xrj || !spj ||
        !(get_str(co, "match_id", cp.config.match_id) &&
          get_str(co, "ruleset_id", cp.config.ruleset_id) &&
          dec_match_preset(*prj, cp.config.preset) &&
          dec_so_rules(*srj, cp.config.super_over_rules) &&
          dec_xi_rules(*xrj, cp.config.xi_rules) &&
          dec_squad_policy(*spj, cp.config.squad_policy) &&
          get_i32(co, "max_subs", cp.config.selection_limits.max_substitutes) &&
          get_i32(co, "max_res", cp.config.selection_limits.max_reserves) &&
          get_bool(co, "allow_subs", cp.config.selection_limits.allow_substitutes) &&
          get_bool(co, "allow_res", cp.config.selection_limits.allow_reserves) &&
          get_i32(co, "ball_size", cp.config.ball_size) &&
          get_enum_u8(co, "pitch_profile", cp.config.pitch_profile, 3) &&
          get_i32(co, "straight_m", cp.config.boundary_m.straight_m) &&
          get_i32(co, "square_m", cp.config.boundary_m.square_m) &&
          get_f64_bits(co, "dt_bits", cp.config.physics_dt_sec) &&
          get_i32(co, "max_super_overs", cp.config.max_super_overs) &&
          get_bool(co, "record_ball_events", cp.config.record_ball_events) &&
          get_bool(co, "record_traj", cp.config.record_trajectory_samples))) {
        return fail_s<LoadResult<cl::match::MatchCheckpointState>>(
            ErrorCode::SchemaValidationError, "Invalid match config in save", "SAVE_MATCH_BAD_CFG");
    }

    // Active innings
    const auto& ao = acj->as_object();
    const auto* apj = req_obj_field(ao, "preset");
    const auto* rsj = req_obj_field(ao, "rules_state");
    const auto* cj = req_obj_field(ao, "card");
    const auto* ptj = req_obj_field(ao, "active_partnership");
    if (!apj || !rsj || !rsj->is_object() || !cj || !ptj ||
        !(get_bool(ao, "is_so", cp.active.is_super_over) &&
          get_i32(ao, "so_num", cp.active.super_over_number) &&
          get_i32(ao, "inn_idx", cp.active.innings_index) &&
          get_bool(ao, "bat_is_a", cp.active.batting_is_a) &&
          dec_match_preset(*apj, cp.active.preset) &&
          dec_innings_card(*cj, cp.active.card) &&
          dec_i32_vec(ao, "batter_order_indices", cp.active.batter_order_indices) &&
          dec_i32_vec(ao, "bat_card_slot", cp.active.bat_card_slot) &&
          dec_i32_vec(ao, "bowl_card_slot", cp.active.bowl_card_slot) &&
          dec_i32_vec(ao, "balls_faced", cp.active.balls_faced_this_innings) &&
          get_i32(ao, "striker_pos", cp.active.striker_order_pos) &&
          get_i32(ao, "non_striker_pos", cp.active.non_striker_order_pos) &&
          get_i32(ao, "next_batter_pos", cp.active.next_batter_order_pos) &&
          get_i32(ao, "cur_bowler_idx", cp.active.current_bowler_xi_idx) &&
          get_bool(ao, "need_new_bowler", cp.active.need_new_bowler) &&
          get_i32(ao, "cur_ov_runs", cp.active.current_over_bowler_runs) &&
          dec_partnership(*ptj, cp.active.active_partnership) &&
          dec_i32_vec(ao, "so_allowed_bowlers", cp.active.so_allowed_bowler_xi) &&
          get_i32(ao, "so_max_wickets", cp.active.so_max_wickets) &&
          dec_i32_vec(ao, "inn_overs_bowled", cp.active.innings_overs_bowled_by_xi))) {
        return fail_s<LoadResult<cl::match::MatchCheckpointState>>(
            ErrorCode::SchemaValidationError, "Invalid active innings data", "SAVE_MATCH_BAD_ACTIVE");
    }
    const auto& rso = rsj->as_object();
    if (!(get_i32(rso, "legal_balls", cp.active.rules_state.legal_balls_in_innings) &&
          get_i32(rso, "total_runs", cp.active.rules_state.total_runs) &&
          get_i32(rso, "wickets_lost", cp.active.rules_state.wickets_lost) &&
          get_i32(rso, "over_number", cp.active.rules_state.over_number) &&
          get_i32(rso, "ball_in_over", cp.active.rules_state.ball_in_over) &&
          get_bool(rso, "free_hit", cp.active.rules_state.is_free_hit_active) &&
          get_str_opt(rso, "striker_id", cp.active.rules_state.striker_id) &&
          get_str_opt(rso, "non_striker_id", cp.active.rules_state.non_striker_id) &&
          get_str_opt(rso, "prev_bowler_id", cp.active.rules_state.previous_over_bowler_id) &&
          get_opt_i32(rso, "target_runs", cp.active.rules_state.target_runs))) {
        return fail_s<LoadResult<cl::match::MatchCheckpointState>>(
            ErrorCode::SchemaValidationError, "Invalid rules_state in save", "SAVE_MATCH_BAD_RULES_STATE");
    }

    // Scorecard
    const auto& sco = scj->as_object();
    const auto* tsso = req_obj_field(sco, "toss");
    const auto* i1j = req_obj_field(sco, "innings_1");
    const auto* i2j = req_obj_field(sco, "innings_2");
    const auto* soaj = req_obj_field(sco, "super_overs");
    if (!tsso || !tsso->is_object() || !i1j || !i2j || !soaj || !soaj->is_array() ||
        !(get_str_opt(sco, "match_id", cp.scorecard.match_id) &&
          get_u64_hex(sco, "seed_hex", cp.scorecard.seed) &&
          get_str_opt(sco, "ruleset_id", cp.scorecard.ruleset_id) &&
          get_str_opt(sco, "team_a_id", cp.scorecard.team_a_id) &&
          get_str_opt(sco, "team_b_id", cp.scorecard.team_b_id) &&
          dec_innings_card(*i1j, cp.scorecard.innings_1) &&
          dec_innings_card(*i2j, cp.scorecard.innings_2) &&
          get_str_opt(sco, "winner_team_id", cp.scorecard.winner_team_id) &&
          get_enum_u8(sco, "outcome_status", cp.scorecard.outcome_status, 3) &&
          get_i32(sco, "margin_runs", cp.scorecard.margin_runs) &&
          get_i32(sco, "margin_wickets", cp.scorecard.margin_wickets) &&
          get_str_opt(sco, "win_margin_key", cp.scorecard.win_margin_key) &&
          get_bool(sco, "is_tie", cp.scorecard.is_tie) &&
          get_bool(sco, "is_standalone_so", cp.scorecard.is_standalone_super_over) &&
          get_u64_hex(sco, "digest_hex", cp.scorecard.event_digest_hash))) {
        return fail_s<LoadResult<cl::match::MatchCheckpointState>>(
            ErrorCode::SchemaValidationError, "Invalid match scorecard", "SAVE_MATCH_BAD_SCORECARD");
    }
    if (!(get_str_opt(tsso->as_object(), "caller", cp.scorecard.toss.caller_team_id) &&
          get_str_opt(tsso->as_object(), "winner", cp.scorecard.toss.winner_team_id) &&
          get_enum_u8(tsso->as_object(), "decision", cp.scorecard.toss.decision, 1) &&
          get_str_opt(tsso->as_object(), "key", cp.scorecard.toss.decision_key))) {
        return fail_s<LoadResult<cl::match::MatchCheckpointState>>(
            ErrorCode::SchemaValidationError, "Invalid toss record", "SAVE_MATCH_BAD_TOSS");
    }
    for (const auto& se : soaj->as_array()) {
        if (!se.is_object()) return fail_s<LoadResult<cl::match::MatchCheckpointState>>(
            ErrorCode::SchemaValidationError, "Invalid super over entry", "SAVE_MATCH_BAD_SO");
        const auto& so = se.as_object();
        const auto* s1 = req_obj_field(so, "inn1");
        const auto* s2 = req_obj_field(so, "inn2");
        cl::match::SuperOverSummary sum;
        if (!s1 || !s2 ||
            !(get_i32(so, "num", sum.super_over_number) &&
              dec_innings_card(*s1, sum.innings_1) &&
              dec_innings_card(*s2, sum.innings_2) &&
              get_enum_u8(so, "status", sum.outcome.status, 3) &&
              get_enum_u8(so, "winner_side", sum.outcome.winner_side, 2) &&
              get_i32(so, "margin_runs", sum.outcome.margin_runs) &&
              get_i32(so, "margin_wickets", sum.outcome.margin_wickets) &&
              get_str_opt(so, "loc_key", sum.outcome.localization_key))) {
            return fail_s<LoadResult<cl::match::MatchCheckpointState>>(
                ErrorCode::SchemaValidationError, "Invalid super over fields", "SAVE_MATCH_BAD_SO");
        }
        cp.scorecard.super_overs.push_back(std::move(sum));
    }

    for (const auto& ee : evj->as_array()) {
        cl::match::MatchEventRecord ev;
        if (!dec_match_event(ee, ev)) {
            return fail_s<LoadResult<cl::match::MatchCheckpointState>>(
                ErrorCode::SchemaValidationError, "Invalid match event record", "SAVE_MATCH_BAD_EVENT");
        }
        cp.event_log.push_back(std::move(ev));
    }

    // Reuse MatchSimEngine atomic validator before returning!
    cl::match::MatchSimEngine validator;
    auto vr = validator.import_checkpoint(cp);
    if (!vr) {
        return fail_s<LoadResult<cl::match::MatchCheckpointState>>(
            vr.error().code, vr.error().message, vr.error().key);
    }

    LoadResult<cl::match::MatchCheckpointState> out;
    out.data = std::move(cp);
    out.metadata = std::move(env.value().metadata);
    out.migrated_from_version = env.value().migrated_from_version;
    out.warning_keys = std::move(env.value().warning_keys);
    return Result<LoadResult<cl::match::MatchCheckpointState>>::ok(std::move(out));
}

} // namespace cl::save
