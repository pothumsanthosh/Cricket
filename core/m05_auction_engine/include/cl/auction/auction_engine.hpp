#pragma once

#include "cl/career/team_manager.hpp"
#include "cl/core/enums.hpp"
#include "cl/core/models.hpp"
#include "cl/core/types.hpp"

#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace cl::auction {

enum class AuctionPhase : std::uint8_t {
    Uninitialized,
    RetentionWindow,
    ReadyToStart,
    LiveLot,
    AwaitingRtm,
    AcceleratedNomination,
    Complete
};

enum class AuctionEventType : std::uint8_t {
    AuctionCreated,
    PlayerRetained,
    PlayerReleased,
    PoolBuilt,
    LotPresented,
    BidAccepted,
    BidRejected,
    TeamPassed,
    RtmOffered,
    RtmAccepted,
    RtmDeclined,
    LotSold,
    LotUnsold,
    AcceleratedRoundStarted,
    AiExitRecorded,
    AuctionCompleted
};

struct AuctionEvent {
    std::uint64_t seq      = 0;
    AuctionEventType type  = AuctionEventType::AuctionCreated;
    std::int32_t lot_index = -1;
    cl::core::TeamId team_id;
    cl::core::PlayerId player_id;
    cl::core::Credits amount = 0;
    std::string code_key;
    std::string detail;
};

struct AuctionConfig {
    cl::core::AuctionPreset preset{};
    std::vector<cl::core::IncrementTier> increment_tiers;
    cl::core::XIRestrictions xi_rules{};
    cl::career::SquadRulesPolicy squad_policy{};
    bool allow_rtm                  = true;
    bool allow_accelerated_round    = true;
    bool require_previous_team_for_retention = true;
    std::int32_t max_retained_overseas       = 2; // configurable cap; set == max_retentions to disable
    std::int32_t lot_timer_sec               = 15; // metadata hook for future live MP auctions
    std::int32_t anti_snipe_extension_sec    = 5;  // metadata hook for future live MP auctions
};

struct AuctionTransactionResult {
    cl::core::BidResultCode code = cl::core::BidResultCode::Accepted;
    std::string localization_key;
    std::string message;
    std::uint64_t event_seq        = 0;
    cl::core::Credits next_min_bid = 0;

    bool accepted() const noexcept { return code == cl::core::BidResultCode::Accepted; }
};

// Strictly read-only public snapshot safe for M7 AI bidders, UI shells & future online clients.
// Contains ZERO private human shortlists or max-bid notes.
struct AuctionPublicSnapshot {
    AuctionPhase phase = AuctionPhase::Uninitialized;
    std::int32_t current_lot_index = -1;
    std::int32_t total_lots        = 0;
    bool is_accelerated_round      = false;
    std::optional<cl::core::AuctionLotRecord> current_lot;
    cl::core::Credits required_next_bid = 0;
    cl::core::TeamId current_high_bidder_id;
    cl::core::Credits current_high_bid = 0;
    std::optional<cl::core::TeamId> rtm_eligible_team_id;
    std::size_t remaining_lots_count = 0;
    std::vector<cl::core::PlayerId> remaining_pool_ids;
    std::vector<cl::core::PlayerId> unsold_player_ids;
    std::vector<cl::core::TeamAuctionState> team_states;
    std::map<cl::core::TeamId, cl::core::Credits> team_max_safe_bids;
    std::vector<cl::core::TeamId> passed_team_ids;
};

struct AuctionHistoryReport {
    std::vector<cl::core::AuctionLotRecord> lots;
    std::vector<AuctionEvent> events;
    std::vector<cl::core::PlayerId> unsold_player_ids;
    std::map<cl::core::TeamId, cl::core::Credits> total_spend_by_team;
    std::map<cl::core::PrimaryRole, cl::core::Credits> spend_by_role;
    std::optional<cl::core::AuctionLotRecord> highest_sale;
    std::size_t total_bids_accepted = 0;
    std::size_t total_bids_rejected = 0;
};

// Complete checkpoint of AuctionEngine state for deterministic save/load/resume (M8).
struct AuctionCheckpointState {
    AuctionConfig config{};
    AuctionPhase phase = AuctionPhase::Uninitialized;
    std::vector<cl::core::TeamId> participating_teams;
    std::map<cl::core::TeamId, cl::core::TeamAuctionState> team_states;
    std::map<cl::core::PlayerId, cl::core::Credits> retained_costs;
    std::vector<cl::core::AuctionLotRecord> lots;
    std::vector<cl::core::PlayerId> unsold_pool;
    std::vector<AuctionEvent> events;
    std::int32_t current_lot_index = -1;
    bool is_accelerated_round      = false;
    cl::core::TeamId current_high_bidder_id;
    cl::core::Credits current_high_bid = 0;
    std::optional<cl::core::TeamId> rtm_eligible_team_id;
    std::set<cl::core::TeamId> passed_teams;
    std::uint64_t next_event_seq    = 1;
    std::size_t total_bids_accepted = 0;
    std::size_t total_bids_rejected = 0;
};

// Deterministic, ruleset-driven franchise auction engine (M5).
// Pure C++20, zero Unreal / OS dependencies, ready for offline AI (M7) & authoritative servers (M12).
class AuctionEngine {
public:
    explicit AuctionEngine(cl::career::TeamManager& team_manager) noexcept;

    // Lifecycle & setup
    cl::core::Result<bool> initialize(const AuctionConfig& config,
                                      const std::vector<cl::core::TeamId>& participating_team_ids);

    // Retention & release window (before pool lock)
    cl::core::Result<bool> retain_player(const cl::core::TeamId& team_id,
                                         const cl::core::PlayerId& player_id,
                                         std::optional<cl::core::Credits> custom_cost = std::nullopt);
    cl::core::Result<bool> release_player(const cl::core::TeamId& team_id,
                                          const cl::core::PlayerId& player_id);

    // Auction pool & set ordering
    cl::core::Result<std::int32_t> build_auction_pool(
        const std::vector<cl::core::PlayerId>& candidate_player_ids = {});

    // Lot progression & discrete command interface (future online server compatible)
    cl::core::Result<std::int32_t> start_next_lot();
    AuctionTransactionResult submit_bid(const cl::core::TeamId& team_id,
                                        cl::core::Credits bid_amount);
    cl::core::Result<bool> pass_lot(const cl::core::TeamId& team_id);
    cl::core::Result<bool> record_ai_exit_reason(const cl::core::AIExitReason& reason);
    cl::core::Result<cl::core::AuctionLotStatus> close_current_lot();
    cl::core::Result<bool> exercise_rtm(const cl::core::TeamId& team_id, bool accept);

    // Subsequent accelerated round for unsold players
    cl::core::Result<std::int32_t> start_accelerated_round(
        const std::vector<cl::core::PlayerId>& nominated_unsold_ids);
    cl::core::ValidationReport finish_auction();

    // Pure calculation helpers
    cl::core::Credits calculate_bid_increment(cl::core::Credits current_bid) const noexcept;
    cl::core::Credits calculate_required_next_bid() const noexcept;
    cl::core::Credits calculate_max_safe_bid(const cl::core::TeamId& team_id) const noexcept;
    bool can_team_afford_bid(const cl::core::TeamId& team_id,
                             const cl::core::Player& player,
                             cl::core::Credits bid_amount) const noexcept;

    // Read-only views & complete history
    AuctionPhase phase() const noexcept { return phase_; }
    const AuctionConfig& config() const noexcept { return config_; }
    const cl::core::TeamAuctionState* get_team_state(const cl::core::TeamId& team_id) const noexcept;
    const std::vector<AuctionEvent>& events() const noexcept { return events_; }
    const std::vector<cl::core::AuctionLotRecord>& lots() const noexcept { return lots_; }
    AuctionPublicSnapshot get_public_snapshot() const;
    AuctionHistoryReport get_history_report() const;

    // Persistence checkpoint export/import (atomic validation before replace)
    AuctionCheckpointState export_checkpoint() const;
    cl::core::Result<bool> import_checkpoint(const AuctionCheckpointState& checkpoint);

private:
    std::uint64_t emit_event(AuctionEventType type,
                             std::int32_t lot_index,
                             const cl::core::TeamId& team_id,
                             const cl::core::PlayerId& player_id,
                             cl::core::Credits amount,
                             std::string code_key,
                             std::string detail = {});

    cl::core::Result<bool> finalize_award(cl::core::AuctionLotRecord& lot,
                                          const cl::core::TeamId& winner_id,
                                          cl::core::Credits final_price,
                                          bool via_rtm);
    void advance_after_lot_closed();
    void refresh_team_derived_counts(cl::core::TeamAuctionState& state) const;
    std::optional<cl::core::TeamId> find_rtm_eligible_team(
        const cl::core::Player& player,
        const cl::core::TeamId& current_winner_id,
        cl::core::Credits bid_amount) const;
    std::string set_name_for_player(const cl::core::Player& player) const;
    std::int32_t set_sort_rank(const cl::core::Player& player) const noexcept;

    cl::career::TeamManager& team_manager_;
    AuctionConfig config_{};
    AuctionPhase phase_ = AuctionPhase::Uninitialized;
    std::vector<cl::core::TeamId> participating_teams_;
    std::map<cl::core::TeamId, cl::core::TeamAuctionState> team_states_;
    std::map<cl::core::PlayerId, cl::core::Credits> retained_costs_;
    std::vector<cl::core::AuctionLotRecord> lots_;
    std::vector<cl::core::PlayerId> unsold_pool_;
    std::vector<AuctionEvent> events_;
    std::int32_t current_lot_index_ = -1;
    bool is_accelerated_round_      = false;
    cl::core::TeamId current_high_bidder_id_;
    cl::core::Credits current_high_bid_ = 0;
    std::optional<cl::core::TeamId> rtm_eligible_team_id_;
    std::set<cl::core::TeamId> passed_teams_;
    std::uint64_t next_event_seq_   = 1;
    std::size_t total_bids_accepted_ = 0;
    std::size_t total_bids_rejected_ = 0;
};

} // namespace cl::auction
