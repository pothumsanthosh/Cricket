#include "cl/core/data_loader.hpp"
#include "cl/core/enums.hpp"
#include "cl/core/json.hpp"
#include "cl/core/models.hpp"
#include "cl/core/seeded_rng.hpp"
#include "cl/core/types.hpp"

#include <cmath>
#include <cstdint>
#include <iostream>
#include <string>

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

#define EXPECT(expr) expect_true((expr), #expr, __LINE__)

void test_types_and_enums() {
    EXPECT(sizeof(cl::core::Credits) == 8);
    EXPECT(sizeof(cl::core::Seed) == 8);
    EXPECT(__cplusplus == 202002L);

    EXPECT(cl::core::parse_gender_pool("men") == cl::core::GenderPool::Men);
    EXPECT(cl::core::parse_gender_pool("women") == cl::core::GenderPool::Women);
    EXPECT(!cl::core::parse_gender_pool("invalid").has_value());

    EXPECT(cl::core::to_string(cl::core::PrimaryRole::BattingAllRounder) == "BattingAllRounder");
    EXPECT(cl::core::parse_primary_role("Wicketkeeper") == cl::core::PrimaryRole::Wicketkeeper);
    EXPECT(!cl::core::parse_primary_role("Coach").has_value());

    EXPECT(cl::core::parse_pitch_profile("green_seam") == cl::core::PitchProfile::GreenSeam);
    EXPECT(cl::core::parse_ai_personality("value_analyst") == cl::core::AIPersonality::ValueAnalyst);
    EXPECT(cl::core::parse_bowling_style("WristSpin") == cl::core::BowlingStyle::WristSpin);
    EXPECT(cl::core::parse_cap_status("marquee") == cl::core::CapStatus::Marquee);
    EXPECT(cl::core::to_string(cl::core::AIExitReasonCode::RoleFilled) == "AI_STOP_ROLE_FILLED");

    auto ok_res = cl::core::Result<int32_t>::ok(42);
    EXPECT(ok_res.is_ok() && ok_res.value() == 42);
    auto err_res = cl::core::Result<int32_t>::fail(cl::core::ErrorCode::OutOfRange, "boom", "KEY");
    EXPECT(!err_res.is_ok() && err_res.error().code == cl::core::ErrorCode::OutOfRange);
}

void test_seeded_rng() {
    cl::core::SeededRng a(123456789ULL);
    cl::core::SeededRng b(123456789ULL);
    cl::core::SeededRng c(987654321ULL);

    bool diff_found = false;
    for (int i = 0; i < 100; ++i) {
        const auto va = a.next_u64();
        const auto vb = b.next_u64();
        const auto vc = c.next_u64();
        EXPECT(va == vb);
        if (va != vc) diff_found = true;
    }
    EXPECT(diff_found);

    // State save & restore determinism
    const auto saved = a.state();
    const auto next1 = a.next_u64();
    const auto next2 = a.next_u64();
    a.set_state(saved);
    EXPECT(a.next_u64() == next1);
    EXPECT(a.next_u64() == next2);

    // Uniform bounds check
    int64_t min_seen = 100;
    int64_t max_seen = -100;
    for (int i = 0; i < 500; ++i) {
        const double d = a.next_double();
        EXPECT(d >= 0.0 && d < 1.0);
        const int64_t n = a.uniform_int(1, 6);
        EXPECT(n >= 1 && n <= 6);
        if (n < min_seen) min_seen = n;
        if (n > max_seen) max_seen = n;
    }
    EXPECT(min_seen == 1 && max_seen == 6);
    EXPECT(!a.chance(0.0));
    EXPECT(a.chance(1.0));
}

void test_json_parser_and_serializer() {
    const std::string sample =
        R"({"name":"Aurelia\n\"Bay\"","count":100000000,"ratio":146.5,"ok":true,"empty":null,"arr":[1,2,3],"u":"\u0041"})";
    auto parsed = cl::core::parse_json(sample);
    EXPECT(parsed.is_ok());
    if (parsed) {
        const auto& v = parsed.value();
        EXPECT(v.is_object());
        EXPECT(v.find("name")->as_string() == "Aurelia\n\"Bay\"");
        EXPECT(v.find("count")->as_int() == 100000000LL);
        EXPECT(std::fabs(v.find("ratio")->as_double() - 146.5) < 1e-9);
        EXPECT(v.find("ok")->as_bool() == true);
        EXPECT(v.find("empty")->is_null());
        EXPECT(v.find("arr")->as_array().size() == 3);
        EXPECT(v.find("u")->as_string() == "A");

        // Round-trip dump -> re-parse
        const std::string dumped = cl::core::dump_json(v, true);
        auto reparsed = cl::core::parse_json(dumped);
        EXPECT(reparsed.is_ok());
        EXPECT(reparsed.value().find("count")->as_int() == 100000000LL);
        EXPECT(reparsed.value().find("name")->as_string() == "Aurelia\n\"Bay\"");
    }

    // Malformed JSON error checks
    EXPECT(!cl::core::parse_json("{bad}").is_ok());
    EXPECT(!cl::core::parse_json("[1, 2,]").is_ok());
    EXPECT(!cl::core::parse_json("\"unterminated").is_ok());
    EXPECT(!cl::core::parse_json("123 trailing").is_ok());
    EXPECT(!cl::core::parse_json("{\"a\":1,\"b\":2").is_ok());

    // UTF-8 BOM tolerance
    const std::string with_bom = "\xEF\xBB\xBF{\"x\":7}";
    auto bom_res = cl::core::parse_json(with_bom);
    EXPECT(bom_res.is_ok() && bom_res.value().find("x")->as_int() == 7);
}

void test_real_sample_data_loading() {
    const std::string data_dir = CL_PROJECT_DATA_DIR;

    auto teams_res = cl::core::load_teams_from_file(data_dir + "/sample/fictional_teams.json");
    EXPECT(teams_res.is_ok());
    if (!teams_res) {
        std::cerr << "Teams load error: " << teams_res.error().message << '\n';
        return;
    }
    const auto& teams = teams_res.value();
    EXPECT(teams.size() == 8);
    EXPECT(teams[0].id == "TM_AURELIA");
    EXPECT(teams[0].ai_personality == cl::core::AIPersonality::Planner);

    auto players_res = cl::core::load_players_from_file(
        data_dir + "/sample/fictional_players_sample.json", &teams);
    EXPECT(players_res.is_ok());
    if (!players_res) {
        std::cerr << "Players load error: " << players_res.error().message << '\n';
        return;
    }
    const auto& players = players_res.value();
    EXPECT(players.size() == 24);
    EXPECT(players[0].id == "PL_0001");
    EXPECT(players[23].gender_pool == cl::core::GenderPool::Women);

    auto rs_res = cl::core::load_ruleset_from_file(data_dir + "/sample/prototype1_ruleset.json");
    EXPECT(rs_res.is_ok());
    if (!rs_res) {
        std::cerr << "Ruleset load error: " << rs_res.error().message << '\n';
        return;
    }
    const auto& rs = rs_res.value();
    EXPECT(rs.mcc_edition == "2026");
    EXPECT(rs.ball_size == 1);
    EXPECT(rs.match_presets.contains("quick_2"));
    EXPECT(rs.match_presets.contains("quick_5"));
    EXPECT(rs.match_presets.contains("full_t20"));
    EXPECT(rs.super_over.max_wickets == 2);
    EXPECT(rs.auction_presets.contains("quick_test_preset"));
    EXPECT(rs.auction_presets.contains("full_mega_preset"));
    EXPECT(rs.auction_presets.at("full_mega_preset").starting_purse == 100000000LL);
    EXPECT(rs.increment_tiers.size() == 4);

    auto loc_res = cl::core::load_localization_from_file(data_dir + "/localization/en_keys.json");
    EXPECT(loc_res.is_ok());
    if (loc_res) {
        const auto& loc = loc_res.value();
        EXPECT(loc.locale() == "en");
        EXPECT(loc.has(cl::core::loc::kUiAuctionMaxSafeBid));
        EXPECT(loc.has(cl::core::loc::kMatchSuperOverTrigger));
        const std::string formatted = loc.format(
            cl::core::loc::kUiAuctionSold,
            {{"team", "Aurelia Monarchs"}, {"amount", "4.5M"}}
        );
        EXPECT(formatted == "Sold to Aurelia Monarchs for 4.5M");
        EXPECT(loc.get("MISSING_KEY_EXAMPLE") == "MISSING_KEY_EXAMPLE");
    }

    // Non-existent file error path
    EXPECT(!cl::core::load_teams_from_file(data_dir + "/sample/does_not_exist.json").is_ok());
}

void test_negative_validation_rules() {
    cl::core::Team bad_team;
    bad_team.id = "BAD_ID";
    bad_team.name = "A";
    bad_team.short_code = "X";
    bad_team.city = "Z";
    bad_team.primary_color_hex = "not-hex";
    bad_team.secondary_color_hex = "#12345";
    bad_team.home_boundary_m.straight_m = 40;
    bad_team.home_boundary_m.square_m = 99;
    auto trep = cl::core::validate_teams({bad_team});
    EXPECT(!trep.valid());
    EXPECT(trep.issues.size() >= 7);

    // Duplicate Team IDs
    cl::core::Team t1;
    t1.id = "TM_TEST";
    t1.name = "Test One";
    t1.short_code = "T1";
    t1.city = "City A";
    cl::core::Team t2 = t1;
    t2.name = "Test Two";
    EXPECT(!cl::core::validate_teams({t1, t2}).valid());

    // Invalid Player rating, speed, ID, and broken FK reference
    cl::core::Player p;
    p.id = "PL_12"; // too short
    p.full_name = "Test Player";
    p.display_name = "T. Player";
    p.nationality_code = "DOM";
    p.age = 50;
    p.base_price = 50000;
    p.previous_team_id = "TM_GHOST";
    p.ratings.bat_pace = 105;
    p.ratings.bowl_speed_kph = 190.0;
    std::vector<cl::core::Team> known{t1};
    auto prep = cl::core::validate_players({p}, &known);
    EXPECT(!prep.valid());
    EXPECT(prep.issues.size() >= 5);

    // Ruleset validation failure (non-ascending increment tiers & bad ball size)
    cl::core::Ruleset bad_rs;
    bad_rs.ruleset_id = "";
    bad_rs.ball_size = 4;
    bad_rs.super_over.max_wickets = 3;
    bad_rs.increment_tiers = {
        {2000000LL, 50000},
        {1000000LL, 100000}
    };
    EXPECT(!cl::core::validate_ruleset(bad_rs).valid());
}

} // namespace

int main() {
    test_types_and_enums();
    test_seeded_rng();
    test_json_parser_and_serializer();
    test_real_sample_data_loading();
    test_negative_validation_rules();

    std::cout << "m01_core_types unit tests: " << (g_checks - g_failures)
              << "/" << g_checks << " checks passed";
    if (g_failures > 0) {
        std::cout << " (" << g_failures << " FAILED)\n";
        return 1;
    }
    std::cout << " [OK]\n";
    return 0;
}
