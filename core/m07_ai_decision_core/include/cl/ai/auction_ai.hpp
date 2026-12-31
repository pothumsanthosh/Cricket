#pragma once

#include "cl/auction/auction_engine.hpp"
#include "cl/core/enums.hpp"
#include "cl/core/models.hpp"
#include "cl/core/seeded_rng.hpp"
#include "cl/core/types.hpp"

#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace cl::ai {

// Five explicit, configurable AI auction bidder personalities (Sprint 1.4).
enum class BidderArchetype : std::uint8_t {
    Conservative,
    Aggressive,
    Analytical,
    Balanced,
    Opportunistic
};

std::string_view to_string(BidderArchetype archetype) noexcept;
BidderArchetype default_archetype_from_core(cl::core::AIPersonality core_personality) noexcept;

// Explicit, testable personality parameter vector (zero hidden arbitrary randomness).
struct BidderPersonalityProfile {
    BidderArchetype archetype = BidderArchetype::Balanced;
    double base_value_multiplier         = 1.00; // Overall willingness-to-pay scaler
    double need_urgency_weight           = 1.00; // Extra boost for missing/scarce squad roles
    double star_premium_weight           = 1.00; // Marquee / elite-skill competition boost
    double youth_potential_weight        = 0.50; // Weight on age/potential upside
    double form_weight                   = 0.50; // Weight on recent dynamic form (when present)
    double purse_preservation_ratio      = 0.12; // Min strategic reserve fraction when gaps remain
    double bargain_discount_threshold    = 0.85; // Jump-in threshold (price / intrinsic_value)
    double max_single_player_purse_share = 0.32; // Hard anti-irrationality cap vs. starting purse
    double noise_fraction                = 0.03; // Bounded deterministic variance (+/- fraction)
};

BidderPersonalityProfile make_personality_profile(BidderArchetype archetype) noexcept;

// Optional public historical performance stats for valuation enrichment (if available).
struct PlayerPerformanceStats {
    std::int32_t matches_played = 0;
    double batting_average      = 0.0;
    double strike_rate          = 0.0;
    std::int32_t wickets        = 0;
    double bowling_economy      = 0.0;
};

// Strictly public context available to ANY legitimate bidder — zero private human shortlists/caps.
struct AuctionAIContext {
    const cl::auction::AuctionPublicSnapshot* snapshot = nullptr;
    const cl::auction::AuctionConfig* config           = nullptr;
    const std::map<cl::core::PlayerId, cl::core::Player>* public_players = nullptr;
    const std::map<cl::core::PlayerId, cl::core::PlayerDynamicState>* dynamic_states = nullptr; // optional
    const std::map<cl::core::PlayerId, PlayerPerformanceStats>* stats = nullptr; // optional
    std::map<cl::core::PrimaryRole, std::int32_t> target_role_counts{}; // optional override
};

enum class AuctionAIActionType : std::uint8_t {
    Pass,
    Bid,
    RtmAccept,
    RtmDecline
};

struct ValuationBreakdown {
    double skill_score          = 0.0; // [0..100]
    double role_need_multiplier = 1.0;
    double scarcity_multiplier  = 1.0;
    double age_potential_factor = 1.0;
    double form_factor          = 1.0;
    double stats_factor         = 1.0;
    cl::core::Credits intrinsic_value       = 0;
    cl::core::Credits personality_ceiling   = 0;
    cl::core::Credits budget_capped_ceiling = 0; // Respects max_safe_bid & single-player cap
};

struct AuctionAIDecision {
    cl::core::TeamId team_id;
    AuctionAIActionType action = AuctionAIActionType::Pass;
    cl::core::Credits bid_amount = 0;
    ValuationBreakdown valuation{};
    cl::core::AIExitReason exit_reason{}; // Always populated when passing / withdrawing / declining
    bool is_valid_context = false;
};

// Pure, stateless, read-only AI auction decision engine (M7).
// Cannot access mutable AuctionEngine state or private human bidder data.
class AuctionAIDecisionCore {
public:
    // Computes explicit valuation breakdown from strictly public information.
    ValuationBreakdown evaluate_player(const AuctionAIContext& ctx,
                                       const cl::core::TeamAuctionState& team_state,
                                       const cl::core::Player& player,
                                       const BidderPersonalityProfile& profile,
                                       cl::core::SeededRng* rng = nullptr) const;

    // Decides Bid / Pass / RtmAccept / RtmDecline for one AI team given a public snapshot.
    AuctionAIDecision decide_action(const AuctionAIContext& ctx,
                                    const cl::core::TeamId& ai_team_id,
                                    const BidderPersonalityProfile& profile,
                                    cl::core::SeededRng& rng) const;

private:
    std::map<cl::core::PrimaryRole, std::int32_t> effective_role_targets(
        const AuctionAIContext& ctx) const;
    double compute_skill_score(const cl::core::Player& player) const noexcept;
    double compute_stats_factor(const cl::core::Player& player,
                                const PlayerPerformanceStats* stats) const noexcept;
    double compute_role_need_multiplier(
        const cl::core::TeamAuctionState& team_state,
        const cl::core::Player& player,
        const std::map<cl::core::PrimaryRole, std::int32_t>& targets,
        const BidderPersonalityProfile& profile) const noexcept;
    double compute_scarcity_multiplier(const AuctionAIContext& ctx,
                                       const cl::core::Player& player) const noexcept;
};

// Convenience integration helper: always routes AI decisions through m05_auction_engine validation
// (AI can NEVER bypass purse, reserve, squad, or overseas checks).
cl::core::Result<std::int32_t> run_ai_controlled_lot(
    cl::auction::AuctionEngine& engine,
    const AuctionAIDecisionCore& ai_core,
    const std::map<cl::core::TeamId, BidderPersonalityProfile>& profiles,
    const std::map<cl::core::PlayerId, cl::core::Player>& public_players,
    cl::core::SeededRng& rng,
    const std::set<cl::core::TeamId>& human_team_ids = {},
    const std::map<cl::core::PlayerId, cl::core::PlayerDynamicState>* dynamic_states = nullptr,
    const std::map<cl::core::PlayerId, PlayerPerformanceStats>* stats = nullptr,
    std::int32_t max_bidding_rounds = 120);

} // namespace cl::ai
