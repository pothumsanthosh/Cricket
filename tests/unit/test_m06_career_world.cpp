#include "cl/career/team_manager.hpp"
#include "cl/core/data_loader.hpp"

#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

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

cl::career::MatchdaySelection build_valid_selection_from_first_11(
    const cl::core::TeamId& team_id,
    const std::vector<cl::core::PlayerId>& xi_ids,
    const cl::core::PlayerId& captain,
    const cl::core::PlayerId& wk,
    const std::vector<cl::core::PlayerId>& subs = {},
    const std::vector<cl::core::PlayerId>& reserves = {}) {
    cl::career::MatchdaySelection sel;
    sel.xi.team_id = team_id;
    sel.xi.playing_xi_ids = xi_ids;
    sel.xi.captain_id = captain;
    sel.xi.wicketkeeper_id = wk;
    sel.substitute_ids = subs;
    sel.reserve_ids = reserves;
    return sel;
}

void test_team_creation_editing_and_removal() {
    cl::career::TeamManager mgr;
    const std::string data_dir = CL_PROJECT_DATA_DIR;

    auto teams_res = cl::core::load_teams_from_file(data_dir + "/sample/fictional_teams.json");
    EXPECT(teams_res.is_ok());
    EXPECT(mgr.register_teams(teams_res.value()).is_ok());
    EXPECT(mgr.team_count() == 8);

    // Duplicate team rejected
    EXPECT(!mgr.create_team(teams_res.value()[0]).is_ok());

    // Create custom valid franchise
    cl::core::Team custom;
    custom.id = "TM_CUSTOM_ONE";
    custom.name = "Horizon Titans";
    custom.short_code = "HRT";
    custom.city = "Skyport";
    custom.primary_color_hex = "#123456";
    custom.secondary_color_hex = "#FEDCBA";
    custom.home_pitch_profile = cl::core::PitchProfile::FlatRoad;
    custom.home_boundary_m = {69, 64};
    custom.is_human_controlled = true;
    custom.ai_personality = cl::core::AIPersonality::None;
    EXPECT(mgr.create_team(custom).is_ok());
    EXPECT(mgr.team_count() == 9);
    EXPECT(mgr.find_team("TM_CUSTOM_ONE") != nullptr);

    // Edit team metadata
    custom.name = "Horizon Guardians";
    custom.city = "Harbor Ridge";
    EXPECT(mgr.update_team(custom).is_ok());
    EXPECT(mgr.find_team("TM_CUSTOM_ONE")->name == "Horizon Guardians");

    // Reject invalid edit (bad colour) and verify original preserved
    cl::core::Team bad_edit = custom;
    bad_edit.primary_color_hex = "INVALID";
    EXPECT(!mgr.update_team(bad_edit).is_ok());
    EXPECT(mgr.find_team("TM_CUSTOM_ONE")->primary_color_hex == "#123456");

    // Reject update/remove on unknown team
    bad_edit.id = "TM_UNKNOWN";
    EXPECT(!mgr.update_team(bad_edit).is_ok());
    EXPECT(!mgr.remove_team("TM_UNKNOWN").is_ok());

    // Remove custom team cleanly
    EXPECT(mgr.remove_team("TM_CUSTOM_ONE").is_ok());
    EXPECT(mgr.team_count() == 8);
    EXPECT(mgr.find_team("TM_CUSTOM_ONE") == nullptr);
}

void test_squad_assignment_caps_and_validation() {
    cl::career::TeamManager mgr;
    const std::string data_dir = CL_PROJECT_DATA_DIR;

    auto teams = cl::core::load_teams_from_file(data_dir + "/sample/fictional_teams.json").take_value();
    auto players = cl::core::load_players_from_file(
                       data_dir + "/sample/fictional_players_sample.json", &teams)
                       .take_value();
    auto rs = cl::core::load_ruleset_from_file(data_dir + "/sample/prototype1_ruleset.json").take_value();

    EXPECT(mgr.register_teams(teams).is_ok());
    EXPECT(mgr.register_players(players).is_ok());
    EXPECT(mgr.player_count() == 24);
    EXPECT(mgr.get_unassigned_player_ids().size() == 24);

    // Duplicate player registration rejected
    EXPECT(!mgr.register_player(players[0]).is_ok());

    const auto& preset = rs.auction_presets.at("quick_test_preset"); // min 12, max 15, max OS 5

    // Unknown team/player assignment rejected
    EXPECT(!mgr.assign_player_to_team("TM_GHOST", "PL_0001", preset).is_ok());
    EXPECT(!mgr.assign_player_to_team("TM_AURELIA", "PL_9999", preset).is_ok());

    // Assign 14 balanced players (4 overseas, 2 keepers, 8 bowling options) to TM_AURELIA
    const std::vector<cl::core::PlayerId> assign_ids = {
        "PL_0001", // Dom Bat
        "PL_0002", // OS Bat (OffSpin)
        "PL_0003", // Dom Bat
        "PL_0004", // Dom Bat
        "PL_0005", // Dom WK
        "PL_0006", // OS WK
        "PL_0009", // Dom Fast
        "PL_0010", // OS FastMed
        "PL_0011", // Dom Fast
        "PL_0012", // Dom Med
        "PL_0013", // OS WristSpin
        "PL_0014", // Dom LeftArmOrth
        "PL_0017", // Dom BatAR
        "PL_0021"  // Dom BowlAR
    };
    for (const auto& pid : assign_ids) {
        EXPECT(mgr.assign_player_to_team("TM_AURELIA", pid, preset).is_ok());
    }

    // Cannot assign same player to another team
    EXPECT(!mgr.assign_player_to_team("TM_SOLARIS", "PL_0001", preset).is_ok());
    EXPECT(mgr.find_player_team("PL_0001").value() == "TM_AURELIA");

    auto summary = mgr.summarize_squad("TM_AURELIA");
    EXPECT(summary.total_players == 14);
    EXPECT(summary.overseas_players == 4);
    EXPECT(summary.domestic_players == 10);
    EXPECT(summary.wicketkeepers == 2);
    EXPECT(summary.bowling_options >= 8);

    // Valid squad under quick_test_preset
    EXPECT(mgr.validate_squad("TM_AURELIA", preset, rs.xi_restrictions).valid());

    // Add 5th overseas player (allowed), then 6th overseas MUST be rejected (max_overseas_squad = 5)
    EXPECT(mgr.assign_player_to_team("TM_AURELIA", "PL_0016", preset).is_ok()); // 5th OS, 15th player (FULL)
    EXPECT(!mgr.assign_player_to_team("TM_AURELIA", "PL_0018", preset).is_ok()); // rejected (full & OS)

    // Test overseas cap specifically before squad-full cap on TM_SOLARIS
    cl::core::AuctionPreset os_tight = preset;
    os_tight.max_overseas_squad = 1;
    EXPECT(mgr.assign_player_to_team("TM_SOLARIS", "PL_0018", os_tight).is_ok()); // 1st OS
    auto os_fail = mgr.assign_player_to_team("TM_SOLARIS", "PL_0020", os_tight); // 2nd OS -> fail
    EXPECT(!os_fail.is_ok());
    EXPECT(os_fail.error().key == cl::core::loc::kBidErrOverseasCap);

    // Validate under full_mega_preset (min 18) -> fails below min
    EXPECT(!mgr.validate_squad("TM_AURELIA", rs.auction_presets.at("full_mega_preset"), rs.xi_restrictions).valid());

    // Unassigning player not on team fails
    EXPECT(!mgr.unassign_player_from_team("TM_AURELIA", "PL_0018").is_ok());
}

void test_playing_xi_substitutes_and_reserves() {
    cl::career::TeamManager mgr;
    const std::string data_dir = CL_PROJECT_DATA_DIR;

    auto teams = cl::core::load_teams_from_file(data_dir + "/sample/fictional_teams.json").take_value();
    auto players = cl::core::load_players_from_file(
                       data_dir + "/sample/fictional_players_sample.json", &teams)
                       .take_value();
    auto rs = cl::core::load_ruleset_from_file(data_dir + "/sample/prototype1_ruleset.json").take_value();
    const auto& preset = rs.auction_presets.at("quick_test_preset");

    EXPECT(mgr.register_teams(teams).is_ok());
    EXPECT(mgr.register_players(players).is_ok());

    const std::vector<cl::core::PlayerId> squad_ids = {
        "PL_0001", "PL_0002", "PL_0003", "PL_0004", "PL_0005",
        "PL_0006", "PL_0009", "PL_0010", "PL_0011", "PL_0012",
        "PL_0013", "PL_0014", "PL_0017", "PL_0021", "PL_0016"
    };
    for (const auto& pid : squad_ids) {
        EXPECT(mgr.assign_player_to_team("TM_AURELIA", pid, preset).is_ok());
    }

    // Valid XI (4 overseas: PL_0002, PL_0006, PL_0010, PL_0013; WK: PL_0005; >=5 bowlers)
    const std::vector<cl::core::PlayerId> valid_xi = {
        "PL_0001", "PL_0002", "PL_0005", "PL_0006", "PL_0003",
        "PL_0017", "PL_0021", "PL_0013", "PL_0010", "PL_0009", "PL_0014"
    };
    auto valid_sel = build_valid_selection_from_first_11(
        "TM_AURELIA", valid_xi, "PL_0001", "PL_0005",
        {"PL_0004", "PL_0011"}, {"PL_0012", "PL_0016"}
    );
    valid_sel.xi.bowling_priority_ids = {"PL_0009", "PL_0010", "PL_0013", "PL_0014", "PL_0021", "PL_0017"};
    EXPECT(mgr.set_matchday_selection("TM_AURELIA", valid_sel, rs.xi_restrictions).is_ok());
    EXPECT(mgr.get_matchday_selection("TM_AURELIA")->xi.batting_order_ids.size() == 11);
    EXPECT(mgr.get_unselected_squad_ids("TM_AURELIA").empty());

    // Invalid: 5 overseas in XI (replace PL_0014 with PL_0016)
    auto five_os = valid_sel;
    five_os.xi.playing_xi_ids[10] = "PL_0016";
    five_os.xi.batting_order_ids.clear();
    five_os.xi.bowling_priority_ids.clear();
    five_os.reserve_ids = {"PL_0012", "PL_0014"};
    EXPECT(!mgr.validate_matchday_selection("TM_AURELIA", five_os, rs.xi_restrictions).valid());

    // Invalid: wrong XI size (10 players)
    auto ten_xi = valid_sel;
    ten_xi.xi.playing_xi_ids.pop_back();
    EXPECT(!mgr.validate_matchday_selection("TM_AURELIA", ten_xi, rs.xi_restrictions).valid());

    // Invalid: duplicate player in XI
    auto dup_xi = valid_sel;
    dup_xi.xi.playing_xi_ids[1] = dup_xi.xi.playing_xi_ids[0];
    EXPECT(!mgr.validate_matchday_selection("TM_AURELIA", dup_xi, rs.xi_restrictions).valid());

    // Invalid: non-keeper designated as wicketkeeper
    auto bad_wk = valid_sel;
    bad_wk.xi.wicketkeeper_id = "PL_0001";
    EXPECT(!mgr.validate_matchday_selection("TM_AURELIA", bad_wk, rs.xi_restrictions).valid());

    // Invalid: captain not in XI
    auto bad_cap = valid_sel;
    bad_cap.xi.captain_id = "PL_0004";
    EXPECT(!mgr.validate_matchday_selection("TM_AURELIA", bad_cap, rs.xi_restrictions).valid());

    // Invalid: non-bowler inside bowling priority
    auto bad_bowl = valid_sel;
    bad_bowl.xi.bowling_priority_ids.push_back("PL_0001");
    EXPECT(!mgr.validate_matchday_selection("TM_AURELIA", bad_bowl, rs.xi_restrictions).valid());

    // Invalid: substitute duplicates XI player
    auto dup_sub = valid_sel;
    dup_sub.substitute_ids = {"PL_0001"};
    EXPECT(!mgr.validate_matchday_selection("TM_AURELIA", dup_sub, rs.xi_restrictions).valid());

    // Invalid: substitutes disabled by ruleset policy
    cl::career::MatchdaySelectionLimits no_subs{0, 10, false, true};
    EXPECT(!mgr.validate_matchday_selection("TM_AURELIA", valid_sel, rs.xi_restrictions, no_subs).valid());

    // Invalid: too many reserves
    cl::career::MatchdaySelectionLimits one_res{4, 1, true, true};
    EXPECT(!mgr.validate_matchday_selection("TM_AURELIA", valid_sel, rs.xi_restrictions, one_res).valid());

    // Invalid: player outside squad in XI
    auto outsider = valid_sel;
    outsider.xi.playing_xi_ids[4] = "PL_0024";
    EXPECT(!mgr.validate_matchday_selection("TM_AURELIA", outsider, rs.xi_restrictions).valid());

    // Verify rejected selection did NOT overwrite previously stored valid selection
    EXPECT(mgr.get_matchday_selection("TM_AURELIA") != nullptr);
    EXPECT(mgr.get_matchday_selection("TM_AURELIA")->xi.captain_id == "PL_0001");

    // Unassigning a substitute keeps XI valid while removing sub cleanly
    EXPECT(mgr.unassign_player_from_team("TM_AURELIA", "PL_0004").is_ok());
    EXPECT(mgr.get_matchday_selection("TM_AURELIA") != nullptr);
    EXPECT(mgr.get_matchday_selection("TM_AURELIA")->substitute_ids.size() == 1);

    // Unassigning a Playing XI member invalidates stored XI cleanly
    EXPECT(mgr.unassign_player_from_team("TM_AURELIA", "PL_0001").is_ok());
    EXPECT(mgr.get_matchday_selection("TM_AURELIA") == nullptr);
}

void test_missing_keeper_and_bowlers_in_squad() {
    cl::career::TeamManager mgr;
    const std::string data_dir = CL_PROJECT_DATA_DIR;
    auto teams = cl::core::load_teams_from_file(data_dir + "/sample/fictional_teams.json").take_value();
    auto players = cl::core::load_players_from_file(
                       data_dir + "/sample/fictional_players_sample.json", &teams)
                       .take_value();
    auto rs = cl::core::load_ruleset_from_file(data_dir + "/sample/prototype1_ruleset.json").take_value();

    EXPECT(mgr.register_teams(teams).is_ok());
    EXPECT(mgr.register_players(players).is_ok());

    // Small squad with NO keeper and <5 bowlers
    cl::core::AuctionPreset mini = rs.auction_presets.at("quick_test_preset");
    mini.min_squad = 3;
    EXPECT(mgr.assign_player_to_team("TM_DUSTSTORM", "PL_0001", mini).is_ok());
    EXPECT(mgr.assign_player_to_team("TM_DUSTSTORM", "PL_0003", mini).is_ok());
    EXPECT(mgr.assign_player_to_team("TM_DUSTSTORM", "PL_0004", mini).is_ok());

    auto rep = mgr.validate_squad("TM_DUSTSTORM", mini, rs.xi_restrictions);
    EXPECT(!rep.valid());
    EXPECT(rep.issues.size() >= 2); // missing keeper & insufficient bowling options

    // Remove team releases all assigned players back to unassigned pool
    EXPECT(mgr.remove_team("TM_DUSTSTORM").is_ok());
    EXPECT(!mgr.find_player_team("PL_0001").has_value());
}

void test_categories_transfers_and_configurable_policies() {
    cl::career::TeamManager mgr;
    const std::string data_dir = CL_PROJECT_DATA_DIR;
    auto teams = cl::core::load_teams_from_file(data_dir + "/sample/fictional_teams.json").take_value();
    auto players = cl::core::load_players_from_file(
                       data_dir + "/sample/fictional_players_sample.json", &teams)
                       .take_value();
    auto rs = cl::core::load_ruleset_from_file(data_dir + "/sample/prototype1_ruleset.json").take_value();

    EXPECT(mgr.register_teams(teams, cl::career::TeamCategory::Franchise).is_ok());
    EXPECT(mgr.get_team_category("TM_AURELIA").value() == cl::career::TeamCategory::Franchise);

    // National & Custom team categories
    cl::core::Team nat = teams[0];
    nat.id = "TM_NAT_DEMO";
    nat.name = "Aurelia National XI";
    EXPECT(mgr.create_team(nat, cl::career::TeamCategory::National).is_ok());
    EXPECT(mgr.get_team_category("TM_NAT_DEMO").value() == cl::career::TeamCategory::National);
    EXPECT(mgr.set_team_category("TM_NAT_DEMO", cl::career::TeamCategory::Custom).is_ok());
    EXPECT(mgr.get_team_category("TM_NAT_DEMO").value() == cl::career::TeamCategory::Custom);
    EXPECT(!mgr.set_team_category("TM_GHOST", cl::career::TeamCategory::National).is_ok());
    EXPECT(!mgr.get_team_category("TM_GHOST").has_value());

    EXPECT(mgr.register_players(players).is_ok());

    const auto& quick = rs.auction_presets.at("quick_test_preset");
    EXPECT(mgr.assign_player_to_team("TM_AURELIA", "PL_0001", quick).is_ok());
    EXPECT(mgr.assign_player_to_team("TM_AURELIA", "PL_0002", quick).is_ok()); // OS, OffSpin acc=48
    EXPECT(mgr.assign_player_to_team("TM_AURELIA", "PL_0007", quick).is_ok()); // Dom WK, keeping=76

    // Valid atomic transfer
    EXPECT(mgr.transfer_player("TM_AURELIA", "TM_SOLARIS", "PL_0001", quick).is_ok());
    EXPECT(mgr.find_player_team("PL_0001").value() == "TM_SOLARIS");
    EXPECT(mgr.get_squad_ids("TM_AURELIA").size() == 2);
    EXPECT(mgr.get_squad_ids("TM_SOLARIS").size() == 1);

    // Reject self-transfer & wrong-owner transfer & unknown target (leaving ownership intact)
    EXPECT(!mgr.transfer_player("TM_SOLARIS", "TM_SOLARIS", "PL_0001", quick).is_ok());
    EXPECT(!mgr.transfer_player("TM_AURELIA", "TM_SOLARIS", "PL_0001", quick).is_ok());
    EXPECT(!mgr.transfer_player("TM_SOLARIS", "TM_GHOST", "PL_0001", quick).is_ok());
    EXPECT(mgr.find_player_team("PL_0001").value() == "TM_SOLARIS");

    // Atomic rollback on target full: player MUST remain on source team!
    cl::core::AuctionPreset full_target = quick;
    full_target.max_squad = 1;
    auto full_res = mgr.transfer_player("TM_AURELIA", "TM_SOLARIS", "PL_0007", full_target);
    EXPECT(!full_res.is_ok());
    EXPECT(full_res.error().key == cl::core::loc::kBidErrSquadFull);
    EXPECT(mgr.find_player_team("PL_0007").value() == "TM_AURELIA");

    // Atomic rollback on target overseas cap
    EXPECT(mgr.assign_player_to_team("TM_SOLARIS", "PL_0006", quick).is_ok()); // 1 OS on TM_SOLARIS
    cl::core::AuctionPreset os_one = quick;
    os_one.max_overseas_squad = 1;
    auto os_tx = mgr.transfer_player("TM_AURELIA", "TM_SOLARIS", "PL_0002", os_one);
    EXPECT(!os_tx.is_ok());
    EXPECT(os_tx.error().key == cl::core::loc::kBidErrOverseasCap);
    EXPECT(mgr.find_player_team("PL_0002").value() == "TM_AURELIA");

    // Configurable SquadRulesPolicy: stricter bowler accuracy & keeper rating
    cl::career::SquadRulesPolicy strict_policy;
    strict_policy.min_bowler_accuracy = 60;
    strict_policy.min_keeper_rating = 84;
    EXPECT(!cl::career::is_bowling_option(*mgr.find_player("PL_0002"), strict_policy)); // acc=48 excluded
    EXPECT(cl::career::is_bowling_option(*mgr.find_player("PL_0009"), strict_policy));  // acc=89 included
    EXPECT(!cl::career::is_wicketkeeper_option(*mgr.find_player("PL_0007"), strict_policy)); // keeping=76 < 84
    EXPECT(cl::career::is_wicketkeeper_option(*mgr.find_player("PL_0005"), strict_policy));  // keeping=87 >= 84

    // Gender-pool enforcement (extensible men's & women's competition support)
    cl::career::SquadRulesPolicy mens_only;
    mens_only.enforce_gender_pool = true;
    mens_only.required_gender_pool = cl::core::GenderPool::Men;
    auto g_fail = mgr.assign_player_to_team("TM_APEX", "PL_0024", quick, mens_only); // PL_0024 is women's
    EXPECT(!g_fail.is_ok());
    EXPECT(g_fail.error().key == "PLAYER_POOL_MISMATCH");

    cl::career::SquadRulesPolicy womens_only;
    womens_only.enforce_gender_pool = true;
    womens_only.required_gender_pool = cl::core::GenderPool::Women;
    EXPECT(mgr.assign_player_to_team("TM_APEX", "PL_0024", quick, womens_only).is_ok());

    // >11 players in Playing XI (12 players) rejected cleanly
    const std::vector<cl::core::PlayerId> bulk = {
        "PL_0003", "PL_0004", "PL_0005", "PL_0008", "PL_0009", "PL_0010",
        "PL_0011", "PL_0012", "PL_0013", "PL_0014", "PL_0015", "PL_0017"
    };
    for (const auto& pid : bulk) {
        EXPECT(mgr.assign_player_to_team("TM_IRONWOOD", pid, quick).is_ok());
    }
    auto twelve_sel = build_valid_selection_from_first_11(
        "TM_IRONWOOD", bulk, "PL_0003", "PL_0005"
    );
    EXPECT(!mgr.validate_matchday_selection("TM_IRONWOOD", twelve_sel, rs.xi_restrictions).valid());

    // Alternate configurable XI ruleset (e.g., 7-a-side, max 2 overseas, reserves disabled)
    cl::core::XIRestrictions seven_rules;
    seven_rules.xi_size = 7;
    seven_rules.max_overseas_xi = 2;
    seven_rules.min_wicketkeepers_xi = 1;
    seven_rules.min_bowling_options_xi = 3;
    cl::career::MatchdaySelectionLimits no_res{2, 0, true, false};
    auto seven_sel = build_valid_selection_from_first_11(
        "TM_IRONWOOD",
        {"PL_0003", "PL_0005", "PL_0009", "PL_0010", "PL_0013", "PL_0014", "PL_0017"},
        "PL_0003", "PL_0005",
        {"PL_0004"}, {}
    );
    EXPECT(mgr.validate_matchday_selection("TM_IRONWOOD", seven_sel, seven_rules, no_res).valid());
    // Adding a reserve fails when allow_reserves = false
    seven_sel.reserve_ids = {"PL_0008"};
    EXPECT(!mgr.validate_matchday_selection("TM_IRONWOOD", seven_sel, seven_rules, no_res).valid());
    // Invalid batting order length is NOT silently corrected
    seven_sel.reserve_ids.clear();
    seven_sel.xi.batting_order_ids = {"PL_0003", "PL_0005"};
    EXPECT(!mgr.set_matchday_selection("TM_IRONWOOD", seven_sel, seven_rules, no_res).is_ok());
    EXPECT(mgr.get_matchday_selection("TM_IRONWOOD") == nullptr);
}

} // namespace

int main() {
    test_team_creation_editing_and_removal();
    test_squad_assignment_caps_and_validation();
    test_playing_xi_substitutes_and_reserves();
    test_missing_keeper_and_bowlers_in_squad();
    test_categories_transfers_and_configurable_policies();

    std::cout << "m06_career_world_lite unit tests: " << (g_checks - g_failures)
              << "/" << g_checks << " checks passed";
    if (g_failures > 0) {
        std::cout << " (" << g_failures << " FAILED)\n";
        return 1;
    }
    std::cout << " [OK]\n";
    return 0;
}
