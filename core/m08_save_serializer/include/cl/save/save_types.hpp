#pragma once

#include "cl/core/json.hpp"
#include "cl/core/types.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace cl::save {

inline constexpr std::uint32_t kCurrentSaveSchemaVersion = 1;
inline constexpr const char* kSaveSchemaId             = "CL_SAVE_V1";
inline constexpr const char* kSaveChecksumAlgo         = "fnv1a64";
inline constexpr const char* kSaveAppVersion           = "0.1.0";
inline constexpr std::size_t kDefaultMaxSaveBytes      = 16U * 1024U * 1024U; // 16 MiB

enum class SaveKind : std::uint8_t {
    Career,
    Auction,
    Match
};

// Optional platform-supplied durability hook (e.g., POSIX fsync / Win32 FlushFileBuffers
// inside future M10/M11 adapters so core/ stays free of OS headers).
using DurabilityFlushFn = std::function<bool(const std::string& utf8_file_path)>;

struct SaveOptions {
    std::size_t max_file_bytes       = kDefaultMaxSaveBytes;
    std::uint32_t backup_count       = 2; // Keeps primary + .bak1 + .bak2 (3-slot ring)
    bool pretty_print                = false;
    bool include_trajectory_samples  = false; // Compact saves by default; opt-in for diagnostics
    DurabilityFlushFn durability_flush{};
};

struct SaveMetadata {
    std::string schema_id = kSaveSchemaId;
    std::uint32_t schema_version = kCurrentSaveSchemaVersion;
    SaveKind save_kind = SaveKind::Match;
    std::string app_version = kSaveAppVersion;
    std::string mcc_edition = "2026";
    std::string ruleset_id = "CL_PROTO1_DEFAULT";
    std::uint64_t saved_seq = 0;
    std::string summary_label;
    std::string checksum_algo = kSaveChecksumAlgo;
    std::string payload_checksum; // 16 lowercase hex chars
};

struct SaveWriteResult {
    std::string primary_path;
    std::size_t bytes_written = 0;
    std::uint32_t backups_rotated = 0;
    std::string payload_checksum;
};

template <typename T>
struct LoadResult {
    T data{};
    SaveMetadata metadata{};
    std::int32_t used_backup_index = 0; // 0 = primary, 1 = .bak1, 2 = .bak2
    std::uint32_t migrated_from_version = kCurrentSaveSchemaVersion;
    std::vector<std::string> warning_keys;
};

// Migration transform: converts payload JSON object from `from_version` to `from_version + 1`.
using MigrationFn = std::function<cl::core::Result<cl::core::JsonValue>(const cl::core::JsonValue& payload)>;

// Test-only failure injection flags (default false — never set in production).
struct StorageFaultInjection {
    bool fail_temp_write    = false;
    bool fail_final_replace = false;
};

} // namespace cl::save
