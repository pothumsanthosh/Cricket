#pragma once

#include "cl/auction/auction_engine.hpp"
#include "cl/career/team_manager.hpp"
#include "cl/core/json.hpp"
#include "cl/core/types.hpp"
#include "cl/match/match_sim.hpp"
#include "cl/save/save_types.hpp"

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace cl::save {

// Pure C++20, engine-independent, versioned JSON persistence engine (Layer B — M8).
// Encodes all uint64_t values as exact 16-char hex strings and critical floats/doubles
// as exact IEEE-754 bit-pattern hex strings so m01_core_types/json.cpp stays untouched
// with zero 53-bit truncation or 1-ULP rounding drift.
class SaveSerializer {
public:
    // --- Hex / checksum helpers (exposed for unit tests & verification) ---
    static std::string u64_to_hex16(std::uint64_t v);
    static cl::core::Result<std::uint64_t> hex16_to_u64(const std::string& hex);
    static std::string float_to_hex8(float v);
    static cl::core::Result<float> hex8_to_finite_float(const std::string& hex);
    static std::string double_to_hex16(double v);
    static cl::core::Result<double> hex16_to_finite_double(const std::string& hex);
    static std::string compute_fnv1a64_hex(const std::string& data);

    // --- Safe path resolution (blocks traversal, illegal chars, reserved Windows device names) ---
    static bool is_valid_slot_name(const std::string& slot_name) noexcept;
    static cl::core::Result<std::string> resolve_slot_path(const std::string& save_dir,
                                                           const std::string& slot_name);

    // --- Pure in-memory serialization & deserialization ---
    cl::core::Result<std::string> serialize_career(
        const cl::career::CareerWorldSnapshot& snapshot,
        const SaveMetadata& metadata = {},
        const SaveOptions& options = {}) const;

    cl::core::Result<LoadResult<cl::career::CareerWorldSnapshot>> deserialize_career(
        const std::string& json_text,
        const SaveOptions& options = {}) const;

    cl::core::Result<std::string> serialize_auction(
        const cl::auction::AuctionCheckpointState& checkpoint,
        const SaveMetadata& metadata = {},
        const SaveOptions& options = {}) const;

    cl::core::Result<LoadResult<cl::auction::AuctionCheckpointState>> deserialize_auction(
        const std::string& json_text,
        const SaveOptions& options = {}) const;

    cl::core::Result<std::string> serialize_match(
        const cl::match::MatchCheckpointState& checkpoint,
        const SaveMetadata& metadata = {},
        const SaveOptions& options = {}) const;

    cl::core::Result<LoadResult<cl::match::MatchCheckpointState>> deserialize_match(
        const std::string& json_text,
        const SaveOptions& options = {}) const;

    cl::core::Result<SaveMetadata> inspect_metadata(
        const std::string& json_text,
        const SaveOptions& options = {}) const;

    // --- Migration registry ---
    cl::core::Result<bool> register_migration(std::uint32_t from_version,
                                              std::uint32_t to_version,
                                              MigrationFn fn);

    cl::core::Result<cl::core::JsonValue> apply_migrations(
        const cl::core::JsonValue& payload,
        std::uint32_t from_version,
        std::uint32_t target_version) const;

    // --- Atomic file write & 3-slot backup ring recovery ---
    static cl::core::Result<SaveWriteResult> save_atomic_file(
        const std::string& save_dir,
        const std::string& slot_name,
        const std::string& serialized_json,
        const SaveOptions& options = {},
        const StorageFaultInjection& faults = {});

    template <typename T, typename DecodeFn>
    static cl::core::Result<LoadResult<T>> load_validated_file(
        const std::string& save_dir,
        const std::string& slot_name,
        DecodeFn&& decode_fn,
        const SaveOptions& options = {}) {
        const auto primary_res = resolve_slot_path(save_dir, slot_name);
        if (!primary_res) {
            return cl::core::Result<LoadResult<T>>::fail(
                primary_res.error().code, primary_res.error().message, primary_res.error().key);
        }
        const std::string primary = primary_res.value();
        std::vector<std::string> candidates = {primary};
        const std::uint32_t backups = std::min<std::uint32_t>(options.backup_count, 5U);
        for (std::uint32_t b = 1; b <= backups; ++b) {
            candidates.push_back(primary + ".bak" + std::to_string(b));
        }

        std::vector<std::string> warnings;
        std::string last_err = "No save file found";
        std::string last_key = "SAVE_NOT_FOUND";
        cl::core::ErrorCode last_code = cl::core::ErrorCode::FileNotFound;

        for (std::size_t i = 0; i < candidates.size(); ++i) {
            const auto bytes = read_bounded_regular_file(candidates[i], options.max_file_bytes);
            if (!bytes) {
                if (bytes.error().code != cl::core::ErrorCode::FileNotFound) {
                    warnings.push_back("SKIP_SLOT_" + std::to_string(i) + ":" + bytes.error().key);
                    last_err = bytes.error().message;
                    last_key = bytes.error().key;
                    last_code = bytes.error().code;
                }
                continue;
            }
            auto decoded = decode_fn(bytes.value(), options);
            if (decoded.is_ok()) {
                auto out = decoded.take_value();
                out.used_backup_index = static_cast<std::int32_t>(i);
                out.warning_keys.insert(out.warning_keys.end(), warnings.begin(), warnings.end());
                return cl::core::Result<LoadResult<T>>::ok(std::move(out));
            }
            warnings.push_back("CORRUPT_SLOT_" + std::to_string(i) + ":" + decoded.error().key);
            last_err = decoded.error().message;
            last_key = decoded.error().key;
            last_code = decoded.error().code;
        }
        return cl::core::Result<LoadResult<T>>::fail(last_code, last_err, last_key);
    }

    cl::core::Result<SaveMetadata> inspect_slot_metadata(
        const std::string& save_dir,
        const std::string& slot_name,
        const SaveOptions& options = {}) const;

    cl::core::Result<std::vector<SaveMetadata>> list_save_slots(
        const std::string& save_dir,
        const SaveOptions& options = {}) const;

    static cl::core::Result<std::string> read_bounded_regular_file(
        const std::string& utf8_path,
        std::size_t max_bytes);

private:
    struct EnvelopeDecoded {
        SaveMetadata metadata{};
        cl::core::JsonValue payload{};
        std::uint32_t migrated_from_version = kCurrentSaveSchemaVersion;
        std::vector<std::string> warning_keys;
    };

    cl::core::Result<std::string> wrap_envelope(SaveKind kind,
                                                const SaveMetadata& base_meta,
                                                const cl::core::JsonValue& payload,
                                                const SaveOptions& options) const;

    cl::core::Result<EnvelopeDecoded> unwrap_envelope(const std::string& json_text,
                                                      std::optional<SaveKind> expected_kind,
                                                      const SaveOptions& options) const;

    std::map<std::uint32_t, MigrationFn> migrations_; // key = from_version (steps to from_version + 1)
};

} // namespace cl::save
