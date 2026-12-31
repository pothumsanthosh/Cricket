#include "cl/core/data_loader.hpp"

#include <cctype>
#include <set>
#include <sstream>

namespace cl::core {

namespace {

bool is_valid_player_id(std::string_view s) noexcept {
    // Pattern: ^PL_[0-9]{4,}$
    if (s.size() < 7 || s.substr(0, 3) != "PL_") return false;
    for (std::size_t i = 3; i < s.size(); ++i) {
        if (s[i] < '0' || s[i] > '9') return false;
    }
    return true;
}

bool is_valid_team_id(std::string_view s) noexcept {
    // Pattern: ^TM_[A-Z0-9_]+$
    if (s.size() < 4 || s.substr(0, 3) != "TM_") return false;
    for (std::size_t i = 3; i < s.size(); ++i) {
        const char c = s[i];
        const bool ok = (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || (c == '_');
        if (!ok) return false;
    }
    return true;
}

bool is_valid_hex_color(std::string_view s) noexcept {
    // Pattern: ^#[0-9A-Fa-f]{6}$
    if (s.size() != 7 || s[0] != '#') return false;
    for (std::size_t i = 1; i < 7; ++i) {
        if (!std::isxdigit(static_cast<unsigned char>(s[i]))) return false;
    }
    return true;
}

std::string join_issues(const ValidationReport& report) {
    std::ostringstream oss;
    for (std::size_t i = 0; i < report.issues.size(); ++i) {
        if (i > 0) oss << "; ";
        oss << report.issues[i].path << ": " << report.issues[i].message;
    }
    return oss.str();
}

void check_rating(ValidationReport& rep, const std::string& base,
                  std::string_view name, std::int32_t val) {
    if (val < 0 || val > 100) {
        rep.add(ErrorCode::OutOfRange, base + "." + std::string(name),
                "Rating must be within [0, 100]");
    }
}

const JsonValue* req_string(const JsonValue& obj, std::string_view key,
                            const std::string& ctx, ValidationReport& rep) {
    const JsonValue* v = obj.find(key);
    if (!v || !v->is_string()) {
        rep.add(ErrorCode::SchemaValidationError, ctx + "." + std::string(key),
                "Missing or non-string field");
        return nullptr;
    }
    return v;
}

const JsonValue* req_int(const JsonValue& obj, std::string_view key,
                         const std::string& ctx, ValidationReport& rep) {
    const JsonValue* v = obj.find(key);
    if (!v || !v->is_int()) {
        rep.add(ErrorCode::SchemaValidationError, ctx + "." + std::string(key),
                "Missing or non-integer field");
        return nullptr;
    }
    return v;
}

const JsonValue* req_number(const JsonValue& obj, std::string_view key,
                            const std::string& ctx, ValidationReport& rep) {
    const JsonValue* v = obj.find(key);
    if (!v || !v->is_number()) {
        rep.add(ErrorCode::SchemaValidationError, ctx + "." + std::string(key),
                "Missing or non-numeric field");
        return nullptr;
    }
    return v;
}

const JsonValue* req_bool(const JsonValue& obj, std::string_view key,
                          const std::string& ctx, ValidationReport& rep) {
    const JsonValue* v = obj.find(key);
    if (!v || !v->is_bool()) {
        rep.add(ErrorCode::SchemaValidationError, ctx + "." + std::string(key),
                "Missing or non-boolean field");
        return nullptr;
    }
    return v;
}

} // namespace

// ---------------- LocalizationTable ----------------
void LocalizationTable::set(std::string key, std::string text) {
    entries_.insert_or_assign(std::move(key), std::move(text));
}

bool LocalizationTable::has(std::string_view key) const noexcept {
    return entries_.find(key) != entries_.end();
}

std::string LocalizationTable::get(std::string_view key) const {
    auto it = entries_.find(key);
    return (it != entries_.end()) ? it->second : std::string(key);
}

std::string LocalizationTable::format(std::string_view key,
                                      const std::map<std::string, std::string>& tokens) const {
    std::string out = get(key);
    for (const auto& [name, val] : tokens) {
        const std::string placeholder = "{" + name + "}";
        std::size_t pos = 0;
        while ((pos = out.find(placeholder, pos)) != std::string::npos) {
            out.replace(pos, placeholder.size(), val);
            pos += val.size();
        }
    }
    return out;
}

// ---------------- Validators ----------------
ValidationReport validate_teams(const std::vector<Team>& teams) {
    ValidationReport rep;
    std::set<std::string> seen;
    for (std::size_t i = 0; i < teams.size(); ++i) {
        const auto& t = teams[i];
        const std::string ctx = "teams[" + std::to_string(i) + "]";
        if (!is_valid_team_id(t.id)) {
            rep.add(ErrorCode::SchemaValidationError, ctx + ".id", "Invalid TeamId format");
        } else if (!seen.insert(t.id).second) {
            rep.add(ErrorCode::DuplicateId, ctx + ".id", "Duplicate TeamId: " + t.id);
        }
        if (t.name.size() < 2) {
            rep.add(ErrorCode::InvalidValue, ctx + ".name", "Team name must be at least 2 characters");
        }
        if (t.short_code.size() < 2 || t.short_code.size() > 4) {
            rep.add(ErrorCode::InvalidValue, ctx + ".short_code", "Short code must be 2-4 characters");
        }
        if (t.city.size() < 2) {
            rep.add(ErrorCode::InvalidValue, ctx + ".city", "City must be at least 2 characters");
        }
        if (!is_valid_hex_color(t.primary_color_hex)) {
            rep.add(ErrorCode::InvalidValue, ctx + ".primary_color_hex", "Invalid #RRGGBB hex color");
        }
        if (!is_valid_hex_color(t.secondary_color_hex)) {
            rep.add(ErrorCode::InvalidValue, ctx + ".secondary_color_hex", "Invalid #RRGGBB hex color");
        }
        if (t.home_boundary_m.straight_m < 55 || t.home_boundary_m.straight_m > 88) {
            rep.add(ErrorCode::OutOfRange, ctx + ".home_boundary_m.straight", "Must be in [55, 88]");
        }
        if (t.home_boundary_m.square_m < 55 || t.home_boundary_m.square_m > 82) {
            rep.add(ErrorCode::OutOfRange, ctx + ".home_boundary_m.square", "Must be in [55, 82]");
        }
    }
    return rep;
}

ValidationReport validate_players(const std::vector<Player>& players,
                                  const std::vector<Team>* known_teams) {
    ValidationReport rep;
    std::set<std::string> seen;
    std::set<std::string> team_ids;
    if (known_teams != nullptr) {
        for (const auto& t : *known_teams) {
            team_ids.insert(t.id);
        }
    }

    for (std::size_t i = 0; i < players.size(); ++i) {
        const auto& p = players[i];
        const std::string ctx = "players[" + std::to_string(i) + "]";
        if (!is_valid_player_id(p.id)) {
            rep.add(ErrorCode::SchemaValidationError, ctx + ".id", "Invalid PlayerId format");
        } else if (!seen.insert(p.id).second) {
            rep.add(ErrorCode::DuplicateId, ctx + ".id", "Duplicate PlayerId: " + p.id);
        }
        if (p.full_name.size() < 2) {
            rep.add(ErrorCode::InvalidValue, ctx + ".full_name", "Full name too short");
        }
        if (p.display_name.size() < 2) {
            rep.add(ErrorCode::InvalidValue, ctx + ".display_name", "Display name too short");
        }
        if (p.nationality_code.size() < 2 || p.nationality_code.size() > 3) {
            rep.add(ErrorCode::InvalidValue, ctx + ".nationality_code", "Nationality code must be 2-3 chars");
        }
        if (p.age < 16 || p.age > 44) {
            rep.add(ErrorCode::OutOfRange, ctx + ".age", "Age must be in [16, 44]");
        }
        if (p.peak_age < 22 || p.peak_age > 36) {
            rep.add(ErrorCode::OutOfRange, ctx + ".peak_age", "Peak age must be in [22, 36]");
        }
        if (p.base_price < 100000) {
            rep.add(ErrorCode::OutOfRange, ctx + ".base_price", "Base price must be >= 100000");
        }
        if (p.potential_ceiling < 30 || p.potential_ceiling > 100) {
            rep.add(ErrorCode::OutOfRange, ctx + ".potential_ceiling", "Must be in [30, 100]");
        }
        if (p.clutch_rating < 0 || p.clutch_rating > 100) {
            rep.add(ErrorCode::OutOfRange, ctx + ".clutch_rating", "Must be in [0, 100]");
        }
        if (p.previous_team_id.has_value() && known_teams != nullptr &&
            team_ids.find(*p.previous_team_id) == team_ids.end()) {
            rep.add(ErrorCode::InvalidReference, ctx + ".previous_team_id",
                    "Unknown team reference: " + *p.previous_team_id);
        }

        const std::string rctx = ctx + ".ratings";
        check_rating(rep, rctx, "bat_pace", p.ratings.bat_pace);
        check_rating(rep, rctx, "bat_spin", p.ratings.bat_spin);
        check_rating(rep, rctx, "bat_power", p.ratings.bat_power);
        check_rating(rep, rctx, "bat_timing", p.ratings.bat_timing);
        check_rating(rep, rctx, "bat_rotation", p.ratings.bat_rotation);
        check_rating(rep, rctx, "bat_temperament", p.ratings.bat_temperament);
        if (p.ratings.bowl_speed_kph < 0.0 || p.ratings.bowl_speed_kph > 160.0) {
            rep.add(ErrorCode::OutOfRange, rctx + ".bowl_speed_kph", "Must be in [0, 160]");
        }
        check_rating(rep, rctx, "bowl_accuracy", p.ratings.bowl_accuracy);
        check_rating(rep, rctx, "bowl_swing", p.ratings.bowl_swing);
        check_rating(rep, rctx, "bowl_seam", p.ratings.bowl_seam);
        check_rating(rep, rctx, "bowl_spin_turn", p.ratings.bowl_spin_turn);
        check_rating(rep, rctx, "bowl_death", p.ratings.bowl_death);
        check_rating(rep, rctx, "field_reflex", p.ratings.field_reflex);
        check_rating(rep, rctx, "field_throw", p.ratings.field_throw);
        check_rating(rep, rctx, "keeping", p.ratings.keeping);
    }
    return rep;
}

ValidationReport validate_ruleset(const Ruleset& rs) {
    ValidationReport rep;
    if (rs.ruleset_id.empty()) {
        rep.add(ErrorCode::SchemaValidationError, "ruleset_id", "Must be non-empty");
    }
    if (rs.ball_size < 1 || rs.ball_size > 3) {
        rep.add(ErrorCode::OutOfRange, "ball_size", "MCC 2026 ball size must be 1, 2, or 3");
    }
    if (rs.match_presets.empty()) {
        rep.add(ErrorCode::SchemaValidationError, "match_presets", "At least one match preset required");
    }
    if (rs.super_over.overs_per_innings != 1 || rs.super_over.balls_per_over != 6 ||
        rs.super_over.max_wickets != 2) {
        rep.add(ErrorCode::InvalidValue, "super_over", "Super Over must be 1 over, 6 balls, max 2 wickets");
    }
    if (rs.auction_presets.empty()) {
        rep.add(ErrorCode::SchemaValidationError, "auction_presets", "At least one auction preset required");
    }
    for (const auto& [name, ap] : rs.auction_presets) {
        const std::string ctx = "auction_presets." + name;
        if (ap.starting_purse <= 0 || ap.min_squad < 11 || ap.max_squad < ap.min_squad) {
            rep.add(ErrorCode::InvalidValue, ctx, "Invalid squad or purse bounds");
        }
        if (ap.lowest_base_price <= 0) {
            rep.add(ErrorCode::InvalidValue, ctx + ".lowest_base_price", "Must be positive");
        }
        if (static_cast<std::int32_t>(ap.retention_slabs.size()) < ap.max_retentions) {
            rep.add(ErrorCode::InvalidValue, ctx + ".retention_slabs",
                    "Need at least max_retentions slab entries");
        }
    }
    Credits prev = 0;
    for (std::size_t i = 0; i < rs.increment_tiers.size(); ++i) {
        const auto& tier = rs.increment_tiers[i];
        if (tier.step <= 0) {
            rep.add(ErrorCode::InvalidValue, "increment_tiers[" + std::to_string(i) + "].step",
                    "Step must be > 0");
        }
        if (tier.below_amount.has_value()) {
            if (*tier.below_amount <= prev) {
                rep.add(ErrorCode::InvalidValue, "increment_tiers[" + std::to_string(i) + "].below_amount",
                        "Increment tier bounds must strictly ascend");
            }
            prev = *tier.below_amount;
        }
    }
    return rep;
}

// ---------------- Loaders ----------------
Result<std::vector<Team>> load_teams_from_json(const JsonValue& root) {
    if (!root.is_array()) {
        return Result<std::vector<Team>>::fail(ErrorCode::SchemaValidationError,
                                               "Teams root JSON must be an array");
    }
    std::vector<Team> teams;
    ValidationReport rep;
    const auto& arr = root.as_array();
    teams.reserve(arr.size());

    for (std::size_t i = 0; i < arr.size(); ++i) {
        const auto& obj = arr[i];
        const std::string ctx = "teams[" + std::to_string(i) + "]";
        if (!obj.is_object()) {
            rep.add(ErrorCode::SchemaValidationError, ctx, "Team entry must be an object");
            continue;
        }
        Team t;
        if (auto* v = req_string(obj, "id", ctx, rep)) t.id = v->as_string();
        if (auto* v = req_string(obj, "name", ctx, rep)) t.name = v->as_string();
        if (auto* v = req_string(obj, "short_code", ctx, rep)) t.short_code = v->as_string();
        if (auto* v = req_string(obj, "city", ctx, rep)) t.city = v->as_string();
        if (auto* v = req_string(obj, "primary_color_hex", ctx, rep)) t.primary_color_hex = v->as_string();
        if (auto* v = req_string(obj, "secondary_color_hex", ctx, rep)) t.secondary_color_hex = v->as_string();
        if (auto* v = req_string(obj, "home_pitch_profile", ctx, rep)) {
            if (auto pp = parse_pitch_profile(v->as_string())) t.home_pitch_profile = *pp;
            else rep.add(ErrorCode::InvalidValue, ctx + ".home_pitch_profile", "Unknown pitch profile");
        }
        if (auto* b = obj.find("home_boundary_m"); b && b->is_object()) {
            if (auto* st = req_int(*b, "straight", ctx + ".home_boundary_m", rep)) {
                t.home_boundary_m.straight_m = static_cast<std::int32_t>(st->as_int());
            }
            if (auto* sq = req_int(*b, "square", ctx + ".home_boundary_m", rep)) {
                t.home_boundary_m.square_m = static_cast<std::int32_t>(sq->as_int());
            }
        } else {
            rep.add(ErrorCode::SchemaValidationError, ctx + ".home_boundary_m", "Missing object");
        }
        if (auto* v = req_string(obj, "ai_personality", ctx, rep)) {
            if (auto ap = parse_ai_personality(v->as_string())) t.ai_personality = *ap;
            else rep.add(ErrorCode::InvalidValue, ctx + ".ai_personality", "Unknown AI personality");
        }
        if (auto* h = obj.find("is_human_controlled"); h && h->is_bool()) {
            t.is_human_controlled = h->as_bool();
        }
        teams.push_back(std::move(t));
    }

    if (!rep.valid()) {
        return Result<std::vector<Team>>::fail(ErrorCode::SchemaValidationError, join_issues(rep));
    }
    const auto vrep = validate_teams(teams);
    if (!vrep.valid()) {
        return Result<std::vector<Team>>::fail(vrep.issues.front().code, join_issues(vrep));
    }
    return Result<std::vector<Team>>::ok(std::move(teams));
}

Result<std::vector<Team>> load_teams_from_file(const std::string& utf8_path) {
    auto json = parse_json_file(utf8_path);
    if (!json) {
        return Result<std::vector<Team>>::fail(json.error().code, json.error().message, json.error().key);
    }
    return load_teams_from_json(json.value());
}

Result<std::vector<Player>> load_players_from_json(const JsonValue& root,
                                                   const std::vector<Team>* known_teams) {
    const JsonValue* list_val = nullptr;
    if (root.is_array()) {
        list_val = &root;
    } else if (root.is_object() && root.contains("players")) {
        list_val = root.find("players");
    }
    if (!list_val || !list_val->is_array()) {
        return Result<std::vector<Player>>::fail(ErrorCode::SchemaValidationError,
                                                 "Expected player array or object with 'players' array");
    }

    const auto& arr = list_val->as_array();
    std::vector<Player> players;
    ValidationReport rep;
    players.reserve(arr.size());

    for (std::size_t i = 0; i < arr.size(); ++i) {
        const auto& obj = arr[i];
        const std::string ctx = "players[" + std::to_string(i) + "]";
        if (!obj.is_object()) {
            rep.add(ErrorCode::SchemaValidationError, ctx, "Player entry must be an object");
            continue;
        }
        Player p;
        if (auto* v = req_string(obj, "id", ctx, rep)) p.id = v->as_string();
        if (auto* v = req_string(obj, "full_name", ctx, rep)) p.full_name = v->as_string();
        if (auto* v = req_string(obj, "display_name", ctx, rep)) p.display_name = v->as_string();
        if (auto* v = req_string(obj, "gender_pool", ctx, rep)) {
            if (auto gp = parse_gender_pool(v->as_string())) p.gender_pool = *gp;
            else rep.add(ErrorCode::InvalidValue, ctx + ".gender_pool", "Unknown gender pool");
        }
        if (auto* v = req_string(obj, "nationality_code", ctx, rep)) p.nationality_code = v->as_string();
        if (auto* v = req_bool(obj, "is_overseas_in_default_league", ctx, rep)) {
            p.is_overseas_in_default_league = v->as_bool();
        }
        if (auto* v = req_int(obj, "age", ctx, rep)) p.age = static_cast<std::int32_t>(v->as_int());
        if (auto* v = obj.find("peak_age"); v && v->is_int()) p.peak_age = static_cast<std::int32_t>(v->as_int());
        if (auto* v = req_string(obj, "primary_role", ctx, rep)) {
            if (auto pr = parse_primary_role(v->as_string())) p.primary_role = *pr;
            else rep.add(ErrorCode::InvalidValue, ctx + ".primary_role", "Unknown primary role");
        }
        if (auto* tags = obj.find("archetype_tags"); tags && tags->is_array()) {
            for (const auto& t : tags->as_array()) {
                if (t.is_string()) p.archetype_tags.push_back(t.as_string());
            }
        }
        if (auto* v = req_string(obj, "batting_hand", ctx, rep)) {
            if (auto bh = parse_batting_hand(v->as_string())) p.batting_hand = *bh;
            else rep.add(ErrorCode::InvalidValue, ctx + ".batting_hand", "Unknown batting hand");
        }
        if (auto* v = req_string(obj, "bowling_style", ctx, rep)) {
            if (auto bs = parse_bowling_style(v->as_string())) p.bowling_style = *bs;
            else rep.add(ErrorCode::InvalidValue, ctx + ".bowling_style", "Unknown bowling style");
        }
        if (auto* v = req_string(obj, "cap_status", ctx, rep)) {
            if (auto cs = parse_cap_status(v->as_string())) p.cap_status = *cs;
            else rep.add(ErrorCode::InvalidValue, ctx + ".cap_status", "Unknown cap status");
        }
        if (auto* v = req_int(obj, "base_price", ctx, rep)) p.base_price = v->as_int();
        if (auto* v = obj.find("potential_ceiling"); v && v->is_int()) {
            p.potential_ceiling = static_cast<std::int32_t>(v->as_int());
        }
        if (auto* v = obj.find("previous_team_id"); v && v->is_string()) {
            p.previous_team_id = v->as_string();
        }
        if (auto* v = obj.find("retained_salary"); v && v->is_int()) {
            p.retained_salary = v->as_int();
        }
        if (auto* v = obj.find("clutch_rating"); v && v->is_int()) {
            p.clutch_rating = static_cast<std::int32_t>(v->as_int());
        }

        if (auto* r = obj.find("ratings"); r && r->is_object()) {
            const std::string rctx = ctx + ".ratings";
            auto load_ri = [&](std::string_view k, std::int32_t& dst) {
                if (auto* v = req_int(*r, k, rctx, rep)) dst = static_cast<std::int32_t>(v->as_int());
            };
            load_ri("bat_pace", p.ratings.bat_pace);
            load_ri("bat_spin", p.ratings.bat_spin);
            load_ri("bat_power", p.ratings.bat_power);
            load_ri("bat_timing", p.ratings.bat_timing);
            load_ri("bat_rotation", p.ratings.bat_rotation);
            load_ri("bat_temperament", p.ratings.bat_temperament);
            if (auto* v = req_number(*r, "bowl_speed_kph", rctx, rep)) p.ratings.bowl_speed_kph = v->as_double();
            load_ri("bowl_accuracy", p.ratings.bowl_accuracy);
            load_ri("bowl_swing", p.ratings.bowl_swing);
            load_ri("bowl_seam", p.ratings.bowl_seam);
            load_ri("bowl_spin_turn", p.ratings.bowl_spin_turn);
            load_ri("bowl_death", p.ratings.bowl_death);
            load_ri("field_reflex", p.ratings.field_reflex);
            load_ri("field_throw", p.ratings.field_throw);
            load_ri("keeping", p.ratings.keeping);
        } else {
            rep.add(ErrorCode::SchemaValidationError, ctx + ".ratings", "Missing ratings object");
        }
        players.push_back(std::move(p));
    }

    if (!rep.valid()) {
        return Result<std::vector<Player>>::fail(ErrorCode::SchemaValidationError, join_issues(rep));
    }
    const auto vrep = validate_players(players, known_teams);
    if (!vrep.valid()) {
        return Result<std::vector<Player>>::fail(vrep.issues.front().code, join_issues(vrep));
    }
    return Result<std::vector<Player>>::ok(std::move(players));
}

Result<std::vector<Player>> load_players_from_file(const std::string& utf8_path,
                                                   const std::vector<Team>* known_teams) {
    auto json = parse_json_file(utf8_path);
    if (!json) {
        return Result<std::vector<Player>>::fail(json.error().code, json.error().message, json.error().key);
    }
    return load_players_from_json(json.value(), known_teams);
}

Result<Ruleset> load_ruleset_from_json(const JsonValue& root) {
    if (!root.is_object()) {
        return Result<Ruleset>::fail(ErrorCode::SchemaValidationError, "Ruleset root must be an object");
    }
    Ruleset rs;
    ValidationReport rep;
    const std::string ctx = "ruleset";
    if (auto* v = req_string(root, "ruleset_id", ctx, rep)) rs.ruleset_id = v->as_string();
    if (auto* v = req_string(root, "ruleset_version", ctx, rep)) rs.ruleset_version = v->as_string();
    if (auto* v = req_string(root, "mcc_edition", ctx, rep)) rs.mcc_edition = v->as_string();
    if (auto* v = req_int(root, "ball_size", ctx, rep)) rs.ball_size = static_cast<std::int32_t>(v->as_int());

    if (auto* mp = root.find("match_presets"); mp && mp->is_object()) {
        for (const auto& [k, obj] : mp->as_object()) {
            if (!obj.is_object()) continue;
            const std::string mctx = "match_presets." + k;
            MatchPreset p;
            if (auto* v = req_int(obj, "overs_per_innings", mctx, rep)) p.overs_per_innings = static_cast<std::int32_t>(v->as_int());
            if (auto* v = req_int(obj, "balls_per_over", mctx, rep)) p.balls_per_over = static_cast<std::int32_t>(v->as_int());
            if (auto* v = req_int(obj, "powerplay_overs", mctx, rep)) p.powerplay_overs = static_cast<std::int32_t>(v->as_int());
            if (auto* v = req_int(obj, "max_overs_per_bowler", mctx, rep)) p.max_overs_per_bowler = static_cast<std::int32_t>(v->as_int());
            if (auto* v = req_int(obj, "max_wickets", mctx, rep)) p.max_wickets = static_cast<std::int32_t>(v->as_int());
            rs.match_presets.insert_or_assign(k, p);
        }
    } else {
        rep.add(ErrorCode::SchemaValidationError, "match_presets", "Missing match_presets object");
    }

    if (auto* so = root.find("super_over"); so && so->is_object()) {
        if (auto* v = req_int(*so, "overs_per_innings", "super_over", rep)) rs.super_over.overs_per_innings = static_cast<std::int32_t>(v->as_int());
        if (auto* v = req_int(*so, "balls_per_over", "super_over", rep)) rs.super_over.balls_per_over = static_cast<std::int32_t>(v->as_int());
        if (auto* v = req_int(*so, "max_wickets", "super_over", rep)) rs.super_over.max_wickets = static_cast<std::int32_t>(v->as_int());
        if (auto* v = req_bool(*so, "repeat_on_tie", "super_over", rep)) rs.super_over.repeat_on_tie = v->as_bool();
        if (auto* v = so->find("lock_previous_bowler_on_repeat"); v && v->is_bool()) {
            rs.super_over.lock_previous_bowler_on_repeat = v->as_bool();
        }
        if (auto* v = so->find("lock_dismissed_batters_on_repeat"); v && v->is_bool()) {
            rs.super_over.lock_dismissed_batters_on_repeat = v->as_bool();
        }
    } else {
        rep.add(ErrorCode::SchemaValidationError, "super_over", "Missing super_over object");
    }

    if (auto* xi = root.find("xi_restrictions"); xi && xi->is_object()) {
        if (auto* v = req_int(*xi, "xi_size", "xi_restrictions", rep)) rs.xi_restrictions.xi_size = static_cast<std::int32_t>(v->as_int());
        if (auto* v = req_int(*xi, "max_overseas_xi", "xi_restrictions", rep)) rs.xi_restrictions.max_overseas_xi = static_cast<std::int32_t>(v->as_int());
        if (auto* v = req_int(*xi, "min_wicketkeepers_xi", "xi_restrictions", rep)) rs.xi_restrictions.min_wicketkeepers_xi = static_cast<std::int32_t>(v->as_int());
        if (auto* v = req_int(*xi, "min_bowling_options_xi", "xi_restrictions", rep)) rs.xi_restrictions.min_bowling_options_xi = static_cast<std::int32_t>(v->as_int());
    }

    if (auto* ap_root = root.find("auction_presets"); ap_root && ap_root->is_object()) {
        for (const auto& [k, val] : ap_root->as_object()) {
            if (k == "increment_tiers" || k == "base_price_bands") continue;
            if (!val.is_object()) continue;
            const std::string actx = "auction_presets." + k;
            AuctionPreset ap;
            if (auto* v = req_int(val, "starting_purse", actx, rep)) ap.starting_purse = v->as_int();
            if (auto* v = req_int(val, "min_squad", actx, rep)) ap.min_squad = static_cast<std::int32_t>(v->as_int());
            if (auto* v = req_int(val, "max_squad", actx, rep)) ap.max_squad = static_cast<std::int32_t>(v->as_int());
            if (auto* v = req_int(val, "max_overseas_squad", actx, rep)) ap.max_overseas_squad = static_cast<std::int32_t>(v->as_int());
            if (auto* v = req_int(val, "max_retentions", actx, rep)) ap.max_retentions = static_cast<std::int32_t>(v->as_int());
            if (auto* slabs = val.find("retention_slabs"); slabs && slabs->is_array()) {
                for (const auto& s : slabs->as_array()) {
                    if (s.is_int()) ap.retention_slabs.push_back(s.as_int());
                }
            }
            if (auto* v = req_int(val, "max_rtm_cards", actx, rep)) ap.max_rtm_cards = static_cast<std::int32_t>(v->as_int());
            if (auto* v = req_int(val, "lowest_base_price", actx, rep)) ap.lowest_base_price = v->as_int();
            rs.auction_presets.insert_or_assign(k, std::move(ap));
        }

        if (auto* inc = ap_root->find("increment_tiers"); inc && inc->is_array()) {
            for (const auto& item : inc->as_array()) {
                if (!item.is_object()) continue;
                IncrementTier t;
                if (auto* ba = item.find("below_amount"); ba && ba->is_int()) {
                    t.below_amount = ba->as_int();
                }
                if (auto* st = req_int(item, "step", "increment_tiers", rep)) t.step = st->as_int();
                rs.increment_tiers.push_back(t);
            }
        }
        if (auto* bpb = ap_root->find("base_price_bands"); bpb && bpb->is_object()) {
            for (const auto& [k, v] : bpb->as_object()) {
                if (v.is_int()) rs.base_price_bands.insert_or_assign(k, v.as_int());
            }
        }
    } else {
        rep.add(ErrorCode::SchemaValidationError, "auction_presets", "Missing auction_presets object");
    }

    if (!rep.valid()) {
        return Result<Ruleset>::fail(ErrorCode::SchemaValidationError, join_issues(rep));
    }
    const auto vrep = validate_ruleset(rs);
    if (!vrep.valid()) {
        return Result<Ruleset>::fail(vrep.issues.front().code, join_issues(vrep));
    }
    return Result<Ruleset>::ok(std::move(rs));
}

Result<Ruleset> load_ruleset_from_file(const std::string& utf8_path) {
    auto json = parse_json_file(utf8_path);
    if (!json) {
        return Result<Ruleset>::fail(json.error().code, json.error().message, json.error().key);
    }
    return load_ruleset_from_json(json.value());
}

Result<LocalizationTable> load_localization_from_json(const JsonValue& root) {
    if (!root.is_object()) {
        return Result<LocalizationTable>::fail(ErrorCode::SchemaValidationError,
                                                 "Localization root must be an object");
    }
    LocalizationTable table;
    if (auto* meta = root.find("_meta"); meta && meta->is_object()) {
        if (auto* loc = meta->find("locale"); loc && loc->is_string()) {
            table.set_locale(loc->as_string());
        }
    }
    for (const auto& [k, v] : root.as_object()) {
        if (k == "_meta") continue;
        if (v.is_string()) {
            table.set(k, v.as_string());
        }
    }
    return Result<LocalizationTable>::ok(std::move(table));
}

Result<LocalizationTable> load_localization_from_file(const std::string& utf8_path) {
    auto json = parse_json_file(utf8_path);
    if (!json) {
        return Result<LocalizationTable>::fail(json.error().code, json.error().message, json.error().key);
    }
    return load_localization_from_json(json.value());
}

} // namespace cl::core
