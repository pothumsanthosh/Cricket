#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

namespace cl::core {

enum class GenderPool : std::uint8_t {
    Men,
    Women
};

enum class PrimaryRole : std::uint8_t {
    Batter,
    Wicketkeeper,
    PaceBowler,
    SpinBowler,
    BattingAllRounder,
    BowlingAllRounder
};

enum class BattingHand : std::uint8_t {
    RHB,
    LHB
};

enum class BowlingStyle : std::uint8_t {
    None,
    Fast,
    FastMed,
    Med,
    OffSpin,
    LeftArmOrth,
    WristSpin,
    LeftArmWrist
};

enum class CapStatus : std::uint8_t {
    Uncapped,
    Capped,
    Marquee
};

enum class PitchProfile : std::uint8_t {
    GreenSeam,
    FlatRoad,
    SpinTurner,
    Balanced
};

enum class AIPersonality : std::uint8_t {
    None,
    Planner,
    StarHunter,
    ValueAnalyst,
    YouthBuilder,
    Rival
};

enum class MatchFormat : std::uint8_t {
    Quick2,
    Quick5,
    FullT20,
    SuperOver
};

enum class PitchZone : std::uint8_t {
    FullYorker,
    GoodLength,
    BackOfLength,
    Short
};

enum class LineZone : std::uint8_t {
    WideOff,
    OffStump,
    Middle,
    LegStump,
    WideLeg
};

enum class BatIntent : std::uint8_t {
    Defend,
    Rotate,
    Attack
};

enum class ExtraType : std::uint8_t {
    None,
    Wide,
    NoBall,
    Bye,
    LegBye
};

enum class DismissalType : std::uint8_t {
    None,
    Bowled,
    Caught,
    Lbw,
    RunOut,
    Stumped,
    HitWicket
};

enum class AuctionLotStatus : std::uint8_t {
    Pending,
    Active,
    Sold,
    Unsold,
    RtmMatched
};

enum class BidResultCode : std::uint8_t {
    Accepted,
    LotNotActive,
    AlreadyHighestBidder,
    BelowMinimumIncrement,
    ExceedsRemainingPurse,
    InsufficientSquadReserve,
    OverseasCapReached,
    SquadFull,
    UnknownTeam,
    UnknownPlayer
};

enum class AIExitReasonCode : std::uint8_t {
    None,
    ValuationExceeded,
    RoleFilled,
    SavingPurse,
    OverseasLimit,
    SquadFull,
    BackupAvailable,
    InsufficientReserve
};

// --- Enum <-> canonical JSON string helpers (implemented inline for zero overhead) ---

inline constexpr std::string_view to_string(GenderPool v) noexcept {
    return (v == GenderPool::Women) ? "women" : "men";
}
inline std::optional<GenderPool> parse_gender_pool(std::string_view s) noexcept {
    if (s == "men") return GenderPool::Men;
    if (s == "women") return GenderPool::Women;
    return std::nullopt;
}

inline constexpr std::string_view to_string(PrimaryRole v) noexcept {
    switch (v) {
        case PrimaryRole::Batter:            return "Batter";
        case PrimaryRole::Wicketkeeper:      return "Wicketkeeper";
        case PrimaryRole::PaceBowler:        return "PaceBowler";
        case PrimaryRole::SpinBowler:        return "SpinBowler";
        case PrimaryRole::BattingAllRounder: return "BattingAllRounder";
        case PrimaryRole::BowlingAllRounder: return "BowlingAllRounder";
    }
    return "Batter";
}
inline std::optional<PrimaryRole> parse_primary_role(std::string_view s) noexcept {
    if (s == "Batter") return PrimaryRole::Batter;
    if (s == "Wicketkeeper") return PrimaryRole::Wicketkeeper;
    if (s == "PaceBowler") return PrimaryRole::PaceBowler;
    if (s == "SpinBowler") return PrimaryRole::SpinBowler;
    if (s == "BattingAllRounder") return PrimaryRole::BattingAllRounder;
    if (s == "BowlingAllRounder") return PrimaryRole::BowlingAllRounder;
    return std::nullopt;
}

inline constexpr std::string_view to_string(BattingHand v) noexcept {
    return (v == BattingHand::LHB) ? "LHB" : "RHB";
}
inline std::optional<BattingHand> parse_batting_hand(std::string_view s) noexcept {
    if (s == "RHB") return BattingHand::RHB;
    if (s == "LHB") return BattingHand::LHB;
    return std::nullopt;
}

inline constexpr std::string_view to_string(BowlingStyle v) noexcept {
    switch (v) {
        case BowlingStyle::None:         return "None";
        case BowlingStyle::Fast:         return "Fast";
        case BowlingStyle::FastMed:      return "FastMed";
        case BowlingStyle::Med:          return "Med";
        case BowlingStyle::OffSpin:      return "OffSpin";
        case BowlingStyle::LeftArmOrth:  return "LeftArmOrth";
        case BowlingStyle::WristSpin:    return "WristSpin";
        case BowlingStyle::LeftArmWrist: return "LeftArmWrist";
    }
    return "None";
}
inline std::optional<BowlingStyle> parse_bowling_style(std::string_view s) noexcept {
    if (s == "None") return BowlingStyle::None;
    if (s == "Fast") return BowlingStyle::Fast;
    if (s == "FastMed") return BowlingStyle::FastMed;
    if (s == "Med") return BowlingStyle::Med;
    if (s == "OffSpin") return BowlingStyle::OffSpin;
    if (s == "LeftArmOrth") return BowlingStyle::LeftArmOrth;
    if (s == "WristSpin") return BowlingStyle::WristSpin;
    if (s == "LeftArmWrist") return BowlingStyle::LeftArmWrist;
    return std::nullopt;
}

inline constexpr std::string_view to_string(CapStatus v) noexcept {
    switch (v) {
        case CapStatus::Uncapped: return "uncapped";
        case CapStatus::Capped:   return "capped";
        case CapStatus::Marquee:  return "marquee";
    }
    return "uncapped";
}
inline std::optional<CapStatus> parse_cap_status(std::string_view s) noexcept {
    if (s == "uncapped") return CapStatus::Uncapped;
    if (s == "capped") return CapStatus::Capped;
    if (s == "marquee") return CapStatus::Marquee;
    return std::nullopt;
}

inline constexpr std::string_view to_string(PitchProfile v) noexcept {
    switch (v) {
        case PitchProfile::GreenSeam:  return "green_seam";
        case PitchProfile::FlatRoad:   return "flat_road";
        case PitchProfile::SpinTurner: return "spin_turner";
        case PitchProfile::Balanced:   return "balanced";
    }
    return "balanced";
}
inline std::optional<PitchProfile> parse_pitch_profile(std::string_view s) noexcept {
    if (s == "green_seam") return PitchProfile::GreenSeam;
    if (s == "flat_road") return PitchProfile::FlatRoad;
    if (s == "spin_turner") return PitchProfile::SpinTurner;
    if (s == "balanced") return PitchProfile::Balanced;
    return std::nullopt;
}

inline constexpr std::string_view to_string(AIPersonality v) noexcept {
    switch (v) {
        case AIPersonality::None:         return "none";
        case AIPersonality::Planner:      return "planner";
        case AIPersonality::StarHunter:   return "star_hunter";
        case AIPersonality::ValueAnalyst: return "value_analyst";
        case AIPersonality::YouthBuilder: return "youth_builder";
        case AIPersonality::Rival:        return "rival";
    }
    return "none";
}
inline std::optional<AIPersonality> parse_ai_personality(std::string_view s) noexcept {
    if (s == "none") return AIPersonality::None;
    if (s == "planner") return AIPersonality::Planner;
    if (s == "star_hunter") return AIPersonality::StarHunter;
    if (s == "value_analyst") return AIPersonality::ValueAnalyst;
    if (s == "youth_builder") return AIPersonality::YouthBuilder;
    if (s == "rival") return AIPersonality::Rival;
    return std::nullopt;
}

inline constexpr std::string_view to_string(MatchFormat v) noexcept {
    switch (v) {
        case MatchFormat::Quick2:    return "quick_2";
        case MatchFormat::Quick5:    return "quick_5";
        case MatchFormat::FullT20:   return "full_t20";
        case MatchFormat::SuperOver: return "super_over";
    }
    return "full_t20";
}

inline constexpr std::string_view to_string(DismissalType v) noexcept {
    switch (v) {
        case DismissalType::None:      return "none";
        case DismissalType::Bowled:    return "bowled";
        case DismissalType::Caught:    return "caught";
        case DismissalType::Lbw:       return "lbw";
        case DismissalType::RunOut:    return "run_out";
        case DismissalType::Stumped:   return "stumped";
        case DismissalType::HitWicket: return "hit_wicket";
    }
    return "none";
}

inline constexpr std::string_view to_string(AIExitReasonCode v) noexcept {
    switch (v) {
        case AIExitReasonCode::None:                return "NONE";
        case AIExitReasonCode::ValuationExceeded:   return "AI_STOP_VALUATION_EXCEEDED";
        case AIExitReasonCode::RoleFilled:          return "AI_STOP_ROLE_FILLED";
        case AIExitReasonCode::SavingPurse:         return "AI_STOP_SAVING_PURSE";
        case AIExitReasonCode::OverseasLimit:       return "AI_STOP_OVERSEAS_LIMIT";
        case AIExitReasonCode::SquadFull:           return "BID_ERR_SQUAD_FULL";
        case AIExitReasonCode::BackupAvailable:     return "AI_STOP_BACKUP_AVAILABLE";
        case AIExitReasonCode::InsufficientReserve: return "BID_ERR_INSUFFICIENT_RESERVE";
    }
    return "NONE";
}

} // namespace cl::core
