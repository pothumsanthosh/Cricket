#include "cl/core/data_loader.hpp"
#include "cl/save/save_serializer.hpp"
#include "match_test_fixtures.hpp"

#include <bit>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <string>

#ifndef CL_PROJECT_DATA_DIR
#error "CL_PROJECT_DATA_DIR must be defined by CMake"
#endif

namespace {

namespace fs = std::filesystem;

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

void write_raw_file(const fs::path& p, const std::string& content) {
    std::ofstream ofs(p, std::ios::binary | std::ios::trunc);
    ofs.write(content.data(), static_cast<std::streamsize>(content.size()));
}

void test_hex_and_bit_exact_helpers() {
    // High-bit uint64_t values (> INT64_MAX) MUST round-trip identically!
    const std::uint64_t big1 = 0xFEDCBA9876543210ULL;
    const std::uint64_t big2 = 0x8000000000000001ULL;
    const std::string h1 = cl::save::SaveSerializer::u64_to_hex16(big1);
    EXPECT(h1.size() == 16);
    EXPECT(cl::save::SaveSerializer::hex16_to_u64(h1).value() == big1);
    EXPECT(cl::save::SaveSerializer::hex16_to_u64(
               cl::save::SaveSerializer::u64_to_hex16(big2)).value() == big2);
    EXPECT(!cl::save::SaveSerializer::hex16_to_u64("1234").is_ok());
    EXPECT(!cl::save::SaveSerializer::hex16_to_u64("zzzzzzzzzzzzzzzz").is_ok());

    // Exact IEEE-754 float/double bit preservation
    const float f = 37.123455f;
    const std::string fh = cl::save::SaveSerializer::float_to_hex8(f);
    EXPECT(std::bit_cast<std::uint32_t>(
               cl::save::SaveSerializer::hex8_to_finite_float(fh).value()) ==
           std::bit_cast<std::uint32_t>(f));

    const double d = 1.0 / 120.0;
    const std::string dh = cl::save::SaveSerializer::double_to_hex16(d);
    EXPECT(std::bit_cast<std::uint64_t>(
               cl::save::SaveSerializer::hex16_to_finite_double(dh).value()) ==
           std::bit_cast<std::uint64_t>(d));

    // Reject NaN & Infinity bit patterns
    EXPECT(!cl::save::SaveSerializer::hex16_to_finite_double("7ff8000000000000").is_ok());
    EXPECT(!cl::save::SaveSerializer::hex16_to_finite_double("7ff0000000000000").is_ok());
    EXPECT(!cl::save::SaveSerializer::hex8_to_finite_float("7fc00000").is_ok());
    EXPECT(!cl::save::SaveSerializer::hex8_to_finite_float("7f800000").is_ok());
}

void test_path_safety_and_untrusted_inputs() {
    EXPECT(cl::save::SaveSerializer::is_valid_slot_name("slot_01-main"));
    EXPECT(!cl::save::SaveSerializer::is_valid_slot_name(""));
    EXPECT(!cl::save::SaveSerializer::is_valid_slot_name("../evil"));
    EXPECT(!cl::save::SaveSerializer::is_valid_slot_name("dir/file"));
    EXPECT(!cl::save::SaveSerializer::is_valid_slot_name("dir\\file"));
    EXPECT(!cl::save::SaveSerializer::is_valid_slot_name("CON"));
    EXPECT(!cl::save::SaveSerializer::is_valid_slot_name("nul"));
    EXPECT(!cl::save::SaveSerializer::is_valid_slot_name("COM1"));
    EXPECT(!cl::save::SaveSerializer::is_valid_slot_name(std::string(49, 'a')));

    cl::save::SaveSerializer ser;
    EXPECT(!ser.deserialize_match("").is_ok());
    EXPECT(!ser.deserialize_match("{broken json").is_ok());
    EXPECT(!ser.deserialize_match("[]").is_ok());

    // Build a valid match save then tamper with checksum, future version, zero RNG, and unknown field.
    cl::career::TeamManager mgr;
    cl::test_fx::register_fictional_xi_team(mgr, "TM_A", "TMA", 0, 0);
    cl::test_fx::register_fictional_xi_team(mgr, "TM_B", "TMB", 0, 0);
    cl::match::MatchConfig cfg;
    cfg.preset = {2, 6, 1, 1, 10};
    cl::match::MatchSimEngine eng;
    EXPECT(eng.initialize_match(cfg, mgr, "TM_A", "TM_B", 0xABCDEF0123456789ULL).is_ok());
    EXPECT(eng.perform_toss().is_ok());
    EXPECT(eng.step_ball().is_ok());

    cl::save::SaveOptions compact_opt;
    compact_opt.include_trajectory_samples = false;
    cl::save::SaveOptions diag_opt;
    diag_opt.include_trajectory_samples = true;

    const std::string json_compact = ser.serialize_match(eng.export_checkpoint(), {}, compact_opt).take_value();
    const std::string json_diag = ser.serialize_match(eng.export_checkpoint(), {}, diag_opt).take_value();
    EXPECT(json_diag.size() > json_compact.size()); // trajectory samples opt-in works!

    // Oversized guard
    cl::save::SaveOptions tiny_opt;
    tiny_opt.max_file_bytes = 64;
    EXPECT(!ser.deserialize_match(json_compact, tiny_opt).is_ok());

    // Tampered checksum
    auto env_tamper = cl::core::parse_json(json_compact).take_value();
    env_tamper.as_object()["payload_checksum"] = std::string("0000000000000000");
    EXPECT(!ser.deserialize_match(cl::core::dump_json(env_tamper)).is_ok());

    // Unsupported future version
    auto env_future = cl::core::parse_json(json_compact).take_value();
    env_future.as_object()["schema_version"] = 99;
    EXPECT(ser.deserialize_match(cl::core::dump_json(env_future)).error().key ==
           "SAVE_ERR_UNSUPPORTED_FUTURE_VERSION");

    // Unknown top-level envelope field tolerated with warning (checksum still matches payload).
    auto env_extra = cl::core::parse_json(json_compact).take_value();
    env_extra.as_object()["future_note"] = std::string("harmless");
    const auto extra_res = ser.deserialize_match(cl::core::dump_json(env_extra));
    EXPECT(extra_res.is_ok());
    EXPECT(!extra_res.value().warning_keys.empty());

    // Degenerate {0,0,0,0} RNG state rejected even with valid recomputed checksum!
    auto env_zero = cl::core::parse_json(json_compact).take_value();
    cl::core::JsonValue::Array zarr(4, cl::core::JsonValue(std::string("0000000000000000")));
    env_zero.as_object()["payload"].as_object()["rng_state_hex"] = std::move(zarr);
    env_zero.as_object()["payload_checksum"] = cl::save::SaveSerializer::compute_fnv1a64_hex(
        cl::core::dump_json(env_zero.as_object()["payload"], false));
    EXPECT(!ser.deserialize_match(cl::core::dump_json(env_zero)).is_ok());

    // Impossible scorecard (wickets=12) rejected even with valid checksum!
    auto env_badsc = cl::core::parse_json(json_compact).take_value();
    env_badsc.as_object()["payload"].as_object()["active"].as_object()["rules_state"].as_object()["wickets_lost"] = 12;
    env_badsc.as_object()["payload_checksum"] = cl::save::SaveSerializer::compute_fnv1a64_hex(
        cl::core::dump_json(env_badsc.as_object()["payload"], false));
    EXPECT(!ser.deserialize_match(cl::core::dump_json(env_badsc)).is_ok());
}

void test_career_and_auction_round_trip_and_invalid_fk() {
    cl::career::TeamManager mgr;
    cl::test_fx::register_fictional_xi_team(mgr, "TM_A", "TMA", 0, 0);
    cl::test_fx::register_fictional_xi_team(mgr, "TM_B", "TMB", 0, 0);
    mgr.set_team_category("TM_A", cl::career::TeamCategory::National);

    cl::save::SaveSerializer ser;
    cl::save::SaveMetadata meta;
    meta.summary_label = "CareerTest";
    const std::string cjson = ser.serialize_career(mgr.export_snapshot(), meta).take_value();
    auto cload = ser.deserialize_career(cjson);
    EXPECT(cload.is_ok());
    EXPECT(cload.value().metadata.summary_label == "CareerTest");

    cl::career::TeamManager restored;
    EXPECT(restored.import_snapshot(cload.value().data).is_ok());
    EXPECT(restored.team_count() == 2 && restored.player_count() == 22);
    EXPECT(restored.get_team_category("TM_A") == cl::career::TeamCategory::National);

    // Invalid FK rejected cleanly
    auto bad_snap = cload.value().data;
    bad_snap.squads["TM_A"].push_back("PL_9999");
    EXPECT(!restored.import_snapshot(bad_snap).is_ok());

    // Auction round-trip mid-live-lot
    const std::string data_dir = CL_PROJECT_DATA_DIR;
    auto teams = cl::core::load_teams_from_file(data_dir + "/sample/fictional_teams.json").take_value();
    auto players = cl::core::load_players_from_file(
                       data_dir + "/sample/fictional_players_sample.json", &teams).take_value();
    auto rs = cl::core::load_ruleset_from_file(data_dir + "/sample/prototype1_ruleset.json").take_value();

    cl::career::TeamManager amgr;
    amgr.register_teams(teams);
    amgr.register_players(players);
    cl::auction::AuctionConfig acfg;
    acfg.preset = rs.auction_presets.at("quick_test_preset");
    acfg.increment_tiers = rs.increment_tiers;
    acfg.xi_rules = rs.xi_restrictions;

    cl::auction::AuctionEngine aeng(amgr);
    std::vector<cl::core::TeamId> tids;
    for (const auto& t : teams) tids.push_back(t.id);
    EXPECT(aeng.initialize(acfg, tids).is_ok());
    EXPECT(aeng.build_auction_pool().is_ok());
    EXPECT(aeng.start_next_lot().is_ok());
    const auto req = aeng.calculate_required_next_bid();
    EXPECT(aeng.submit_bid(tids[0], req).accepted());

    const std::string ajson = ser.serialize_auction(aeng.export_checkpoint()).take_value();
    auto aload = ser.deserialize_auction(ajson);
    EXPECT(aload.is_ok());
    EXPECT(aload.value().data.current_high_bid == req);
    EXPECT(aload.value().data.current_high_bidder_id == tids[0]);

    // Reject negative purse even with valid checksum!
    auto aenv = cl::core::parse_json(ajson).take_value();
    aenv.as_object()["payload"].as_object()["team_states"].as_object()[tids[0]].as_object()["remaining_purse"] = -5;
    aenv.as_object()["payload_checksum"] = cl::save::SaveSerializer::compute_fnv1a64_hex(
        cl::core::dump_json(aenv.as_object()["payload"], false));
    EXPECT(!ser.deserialize_auction(cl::core::dump_json(aenv)).is_ok());

    // Reject non-numeric role_fill_counts key cleanly (zero exception crash!)
    auto aenv_rk = cl::core::parse_json(ajson).take_value();
    aenv_rk.as_object()["payload"].as_object()["team_states"].as_object()[tids[0]].as_object()["role_fill_counts"].as_object()["bad"] = 1;
    aenv_rk.as_object()["payload_checksum"] = cl::save::SaveSerializer::compute_fnv1a64_hex(
        cl::core::dump_json(aenv_rk.as_object()["payload"], false));
    EXPECT(!ser.deserialize_auction(cl::core::dump_json(aenv_rk)).is_ok());
}

void test_migration_framework() {
    cl::save::SaveSerializer ser;
    cl::career::TeamManager mgr;
    cl::test_fx::register_fictional_xi_team(mgr, "TM_A", "TMA", 0, 0);
    cl::test_fx::register_fictional_xi_team(mgr, "TM_B", "TMB", 0, 0);
    const std::string v1 = ser.serialize_career(mgr.export_snapshot()).take_value();

    // Create a fake v0 save (missing step fails cleanly).
    auto env0 = cl::core::parse_json(v1).take_value();
    env0.as_object()["schema_version"] = 0;
    EXPECT(!ser.deserialize_career(cl::core::dump_json(env0)).is_ok());

    // Register v0 -> v1 migration hook; load must succeed and report migrated_from_version == 0!
    EXPECT(ser.register_migration(0, 1, [](const cl::core::JsonValue& p) {
        return cl::core::Result<cl::core::JsonValue>::ok(p);
    }).is_ok());
    const auto mig = ser.deserialize_career(cl::core::dump_json(env0));
    EXPECT(mig.is_ok() && mig.value().migrated_from_version == 0);
    EXPECT(mig.value().metadata.schema_version == cl::save::kCurrentSaveSchemaVersion);

    // Reject invalid non-monotonic migration registration
    EXPECT(!ser.register_migration(0, 3, [](const cl::core::JsonValue& p) {
        return cl::core::Result<cl::core::JsonValue>::ok(p);
    }).is_ok());
}

void test_windows_atomic_save_and_backup_recovery() {
    const fs::path dir = fs::temp_directory_path() / "cl_s17_atomic_test";
    std::error_code ec;
    fs::remove_all(dir, ec);

    cl::save::SaveSerializer ser;
    cl::career::TeamManager mgr;
    cl::test_fx::register_fictional_xi_team(mgr, "TM_A", "TMA", 0, 0);
    cl::test_fx::register_fictional_xi_team(mgr, "TM_B", "TMB", 0, 0);

    auto make_career_json = [&](const std::string& label) {
        cl::save::SaveMetadata m;
        m.summary_label = label;
        return ser.serialize_career(mgr.export_snapshot(), m).take_value();
    };
    const std::string s1 = make_career_json("SAVE_V1");
    const std::string s2 = make_career_json("SAVE_V2");
    const std::string s3 = make_career_json("SAVE_V3");
    const std::string s4 = make_career_json("SAVE_V4");

    // First save, overwrite existing primary, then rotate through full 3-slot ring.
    EXPECT(cl::save::SaveSerializer::save_atomic_file(dir.generic_string(), "slot1", s1).is_ok());
    EXPECT(cl::save::SaveSerializer::save_atomic_file(dir.generic_string(), "slot1", s2).is_ok());
    EXPECT(cl::save::SaveSerializer::save_atomic_file(dir.generic_string(), "slot1", s3).is_ok());

    auto decode_career = [&](const std::string& txt, const cl::save::SaveOptions& opt) {
        return ser.deserialize_career(txt, opt);
    };

    // Inspect metadata & list slots
    const auto m_res = ser.inspect_slot_metadata(dir.generic_string(), "slot1");
    EXPECT(m_res.is_ok() && m_res.value().summary_label == "SAVE_V3");
    const auto lst = ser.list_save_slots(dir.generic_string());
    EXPECT(lst.is_ok() && lst.value().size() == 1);

    // Fault injection: temp-write failure leaves primary & backups untouched!
    cl::save::StorageFaultInjection f_tmp;
    f_tmp.fail_temp_write = true;
    EXPECT(!cl::save::SaveSerializer::save_atomic_file(dir.generic_string(), "slot1", s4, {}, f_tmp).is_ok());
    const auto after_tmp = cl::save::SaveSerializer::load_validated_file<cl::career::CareerWorldSnapshot>(
        dir.generic_string(), "slot1", decode_career);
    EXPECT(after_tmp.is_ok() && after_tmp.value().used_backup_index == 0 &&
           after_tmp.value().metadata.summary_label == "SAVE_V3");

    // Fault injection: final-replace failure rolls back primary AND keeps .bak1/.bak2 intact!
    cl::save::StorageFaultInjection f_rep;
    f_rep.fail_final_replace = true;
    EXPECT(!cl::save::SaveSerializer::save_atomic_file(dir.generic_string(), "slot1", s4, {}, f_rep).is_ok());
    const auto after_rep = cl::save::SaveSerializer::load_validated_file<cl::career::CareerWorldSnapshot>(
        dir.generic_string(), "slot1", decode_career);
    EXPECT(after_rep.is_ok() && after_rep.value().used_backup_index == 0 &&
           after_rep.value().metadata.summary_label == "SAVE_V3");

    // Durability flush hook failure rejects save safely without harming primary
    cl::save::SaveOptions flush_fail_opt;
    bool flush_called = false;
    flush_fail_opt.durability_flush = [&](const std::string&) {
        flush_called = true;
        return false;
    };
    EXPECT(!cl::save::SaveSerializer::save_atomic_file(
                dir.generic_string(), "slot1", s4, flush_fail_opt).is_ok());
    EXPECT(flush_called);
    const auto after_flush = cl::save::SaveSerializer::load_validated_file<cl::career::CareerWorldSnapshot>(
        dir.generic_string(), "slot1", decode_career);
    EXPECT(after_flush.is_ok() && after_flush.value().metadata.summary_label == "SAVE_V3");

    // Corrupt primary -> recovers .bak1 (SAVE_V2)
    write_raw_file(dir / "slot1.json", "{corrupt primary");
    const auto rec1 = cl::save::SaveSerializer::load_validated_file<cl::career::CareerWorldSnapshot>(
        dir.generic_string(), "slot1", decode_career);
    EXPECT(rec1.is_ok() && rec1.value().used_backup_index == 1 &&
           rec1.value().metadata.summary_label == "SAVE_V2");

    // Corrupt .bak1 too -> recovers .bak2 (SAVE_V1)
    write_raw_file(dir / "slot1.json.bak1", "{corrupt bak1");
    const auto rec2 = cl::save::SaveSerializer::load_validated_file<cl::career::CareerWorldSnapshot>(
        dir.generic_string(), "slot1", decode_career);
    EXPECT(rec2.is_ok() && rec2.value().used_backup_index == 2 &&
           rec2.value().metadata.summary_label == "SAVE_V1");

    // Corrupt .bak2 -> clean failure (does not fabricate state)
    write_raw_file(dir / "slot1.json.bak2", "{corrupt bak2");
    const auto rec_fail = cl::save::SaveSerializer::load_validated_file<cl::career::CareerWorldSnapshot>(
        dir.generic_string(), "slot1", decode_career);
    EXPECT(!rec_fail.is_ok());

    fs::remove_all(dir, ec);
}

} // namespace

int main() {
    test_hex_and_bit_exact_helpers();
    test_path_safety_and_untrusted_inputs();
    test_career_and_auction_round_trip_and_invalid_fk();
    test_migration_framework();
    test_windows_atomic_save_and_backup_recovery();

    std::cout << "m08_save_serializer unit tests: " << (g_checks - g_failures)
              << "/" << g_checks << " checks passed";
    if (g_failures > 0) {
        std::cout << " (" << g_failures << " FAILED)\n";
        return 1;
    }
    std::cout << " [OK]\n";
    return 0;
}
