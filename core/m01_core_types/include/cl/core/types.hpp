#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace cl::core {

// Portable fixed-width identifiers and currency types (safe on Win64, Android ARM64, Linux)
using PlayerId  = std::string;
using TeamId    = std::string;
using MatchId   = std::string;
using RulesetId = std::string;
using Credits   = std::int64_t;
using Seed      = std::uint64_t;

// Compact error categories emitted by core/ modules (no exceptions required across UE5 boundary)
enum class ErrorCode : std::uint16_t {
    None = 0,
    FileNotFound,
    FileReadError,
    JsonParseError,
    SchemaValidationError,
    DuplicateId,
    InvalidReference,
    InvalidValue,
    OutOfRange
};

struct Error {
    ErrorCode code = ErrorCode::None;
    std::string key;     // Localization-safe key or diagnostic tag
    std::string message; // Technical detail (for logs/tests, not hardcoded UI copy)
};

// Lightweight C++20 Result<T> (avoids std::expected C++23 dependency for maximum UE5/Android portability)
template <typename T>
class Result {
public:
    static Result ok(T value) {
        Result r;
        r.value_ = std::move(value);
        return r;
    }

    static Result fail(ErrorCode code, std::string message, std::string key = {}) {
        Result r;
        r.error_ = Error{code, std::move(key), std::move(message)};
        return r;
    }

    bool is_ok() const noexcept { return value_.has_value(); }
    explicit operator bool() const noexcept { return is_ok(); }

    const T& value() const { return *value_; }
    T& value() { return *value_; }
    T take_value() { return std::move(*value_); }

    const Error& error() const { return error_; }

private:
    std::optional<T> value_{};
    Error error_{};
};

// Validation report collecting every schema/integrity issue in a single pass
struct ValidationIssue {
    ErrorCode code = ErrorCode::SchemaValidationError;
    std::string path;
    std::string message;
};

struct ValidationReport {
    std::vector<ValidationIssue> issues;

    bool valid() const noexcept { return issues.empty(); }
    void add(ErrorCode code, std::string path, std::string message) {
        issues.push_back(ValidationIssue{code, std::move(path), std::move(message)});
    }
};

// Canonical localization key constants (matching data/localization/en_keys.json)
namespace loc {
inline constexpr const char* kUiHomeContinue          = "UI_HOME_CONTINUE";
inline constexpr const char* kUiAuctionMaxSafeBid     = "UI_AUCTION_MAX_SAFE_BID";
inline constexpr const char* kUiAuctionBid            = "UI_AUCTION_BID";
inline constexpr const char* kUiAuctionPass           = "UI_AUCTION_PASS";
inline constexpr const char* kUiAuctionRtm            = "UI_AUCTION_RTM";
inline constexpr const char* kUiAuctionSold           = "UI_AUCTION_SOLD";
inline constexpr const char* kUiAuctionUnsold         = "UI_AUCTION_UNSOLD";
inline constexpr const char* kUiAuctionWhyStopped     = "UI_AUCTION_WHY_STOPPED";
inline constexpr const char* kBidErrInsufficientRes   = "BID_ERR_INSUFFICIENT_RESERVE";
inline constexpr const char* kBidErrOverseasCap       = "BID_ERR_OVERSEAS_CAP";
inline constexpr const char* kBidErrSquadFull         = "BID_ERR_SQUAD_FULL";
inline constexpr const char* kAiStopValuationExceeded = "AI_STOP_VALUATION_EXCEEDED";
inline constexpr const char* kAiStopRoleFilled        = "AI_STOP_ROLE_FILLED";
inline constexpr const char* kAiStopSavingPurse       = "AI_STOP_SAVING_PURSE";
inline constexpr const char* kAiStopOverseasLimit     = "AI_STOP_OVERSEAS_LIMIT";
inline constexpr const char* kAiStopBackupAvailable   = "AI_STOP_BACKUP_AVAILABLE";
inline constexpr const char* kMatchIntentDefend       = "MATCH_INTENT_DEFEND";
inline constexpr const char* kMatchIntentRotate       = "MATCH_INTENT_ROTATE";
inline constexpr const char* kMatchIntentAttack       = "MATCH_INTENT_ATTACK";
inline constexpr const char* kMatchSuperOverTrigger   = "MATCH_SUPER_OVER_TRIGGER";
inline constexpr const char* kWhyCardTitle            = "WHY_CARD_TITLE";
inline constexpr const char* kEvtWicketBowled         = "EVT_WICKET_BOWLED";
inline constexpr const char* kEvtWicketCaught         = "EVT_WICKET_CAUGHT";
inline constexpr const char* kEvtWicketLbw            = "EVT_WICKET_LBW";
inline constexpr const char* kEvtWicketRunOut         = "EVT_WICKET_RUN_OUT";
inline constexpr const char* kEvtWicketStumped        = "EVT_WICKET_STUMPED";
} // namespace loc

} // namespace cl::core
