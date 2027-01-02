#include "cl/auction/auction_engine.hpp"

#include <algorithm>

namespace cl::auction {

namespace {

bool validate_config_internal(const AuctionConfig& cfg) noexcept {
    if (cfg.preset.starting_purse <= 0) return false;
    if (cfg.preset.min_squad < 1 || cfg.preset.max_squad < cfg.preset.min_squad) return false;
    if (cfg.preset.max_overseas_squad < 0) return false;
    if (cfg.preset.lowest_base_price <= 0) return false;
    if (cfg.preset.max_retentions < 0) return false;
    if (static_cast<std::int32_t>(cfg.preset.retention_slabs.size()) < cfg.preset.max_retentions) {
        return false;
    }
    if (cfg.increment_tiers.empty()) return false;
    cl::core::Credits prev = 0;
    for (const auto& t : cfg.increment_tiers) {
        if (t.step <= 0) return false;
        if (t.below_amount.has_value()) {
            if (*t.below_amount <= prev) return false;
            prev = *t.below_amount;
        }
    }
    return true;
}

} // namespace

AuctionEngine::AuctionEngine(cl::career::TeamManager& team_manager) noexcept
    : team_manager_(team_manager) {}

std::uint64_t AuctionEngine::emit_event(AuctionEventType type,
                                        std::int32_t lot_index,
                                        const cl::core::TeamId& team_id,
                                        const cl::core::PlayerId& player_id,
                                        cl::core::Credits amount,
                                        std::string code_key,
                                        std::string detail) {
    const std::uint64_t seq = next_event_seq_++;
    events_.push_back(AuctionEvent{
        seq, type, lot_index, team_id, player_id, amount, std::move(code_key), std::move(detail)
    });
    return seq;
}

void AuctionEngine::refresh_team_derived_counts(cl::core::TeamAuctionState& state) const {
    const auto squad_ids = team_manager_.get_squad_ids(state.team_id);
    state.squad_player_ids = squad_ids;
    state.overseas_count = 0;
    state.role_fill_counts.clear();
    for (const auto& pid : squad_ids) {
        if (const auto* p = team_manager_.find_player(pid)) {
            if (p->is_overseas_in_default_league) ++state.overseas_count;
            ++state.role_fill_counts[p->primary_role];
        }
    }
}

cl::core::Result<bool> AuctionEngine::initialize(
    const AuctionConfig& config,
    const std::vector<cl::core::TeamId>& participating_team_ids) {
    if (!validate_config_internal(config)) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::InvalidValue,
            "Invalid auction configuration or increment tiers",
            "AUCTION_INVALID_CONFIG"
        );
    }
    if (participating_team_ids.size() < 2) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::InvalidValue,
            "Auction requires at least 2 participating teams",
            "AUCTION_TOO_FEW_TEAMS"
        );
    }
    std::set<cl::core::TeamId> unique_ids;
    for (const auto& tid : participating_team_ids) {
        if (!team_manager_.find_team(tid)) {
            return cl::core::Result<bool>::fail(
                cl::core::ErrorCode::InvalidReference,
                "Unknown participating team: " + tid,
                "TEAM_NOT_FOUND"
            );
        }
        if (!unique_ids.insert(tid).second) {
            return cl::core::Result<bool>::fail(
                cl::core::ErrorCode::DuplicateId,
                "Duplicate participating team: " + tid,
                "TEAM_DUPLICATE_ID"
            );
        }
    }

    config_ = config;
    participating_teams_ = participating_team_ids;
    team_states_.clear();
    retained_costs_.clear();
    lots_.clear();
    unsold_pool_.clear();
    events_.clear();
    current_lot_index_ = -1;
    is_accelerated_round_ = false;
    current_high_bidder_id_.clear();
    current_high_bid_ = 0;
    rtm_eligible_team_id_.reset();
    passed_teams_.clear();
    next_event_seq_ = 1;
    total_bids_accepted_ = 0;
    total_bids_rejected_ = 0;

    for (const auto& tid : participating_teams_) {
        cl::core::TeamAuctionState st;
        st.team_id = tid;
        st.starting_purse = config_.preset.starting_purse;
        st.remaining_purse = config_.preset.starting_purse;
        st.rtm_cards_remaining = config_.allow_rtm ? config_.preset.max_rtm_cards : 0;
        refresh_team_derived_counts(st);
        team_states_.insert_or_assign(tid, std::move(st));
    }

    phase_ = AuctionPhase::RetentionWindow;
    emit_event(AuctionEventType::AuctionCreated, -1, "", "", config_.preset.starting_purse,
               "AUCTION_CREATED", "Initialized with " + std::to_string(participating_teams_.size()) + " teams");
    return cl::core::Result<bool>::ok(true);
}

cl::core::Result<bool> AuctionEngine::retain_player(
    const cl::core::TeamId& team_id,
    const cl::core::PlayerId& player_id,
    std::optional<cl::core::Credits> custom_cost) {
    if (phase_ != AuctionPhase::RetentionWindow) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::InvalidValue,
            "Retentions are only allowed during RetentionWindow phase",
            "AUCTION_WRONG_PHASE"
        );
    }
    auto st_it = team_states_.find(team_id);
    if (st_it == team_states_.end()) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::InvalidReference,
            "Unknown participating team: " + team_id,
            "TEAM_NOT_FOUND"
        );
    }
    const auto* player = team_manager_.find_player(player_id);
    if (!player) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::InvalidReference,
            "Unknown player: " + player_id,
            "PLAYER_NOT_FOUND"
        );
    }

    auto& st = st_it->second;
    if (static_cast<std::int32_t>(st.retained_player_ids.size()) >= config_.preset.max_retentions) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::OutOfRange,
            "Maximum retention limit reached",
            "RETENTION_LIMIT_REACHED"
        );
    }
    if (config_.require_previous_team_for_retention &&
        (!player->previous_team_id.has_value() || *player->previous_team_id != team_id)) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::InvalidValue,
            "Player is not eligible for retention by team " + team_id,
            "RETENTION_NOT_ELIGIBLE"
        );
    }
    if (player->is_overseas_in_default_league) {
        std::int32_t retained_os = 0;
        for (const auto& pid : st.retained_player_ids) {
            if (const auto* rp = team_manager_.find_player(pid); rp && rp->is_overseas_in_default_league) {
                ++retained_os;
            }
        }
        if (retained_os >= config_.max_retained_overseas) {
            return cl::core::Result<bool>::fail(
                cl::core::ErrorCode::OutOfRange,
                "Maximum retained overseas limit reached",
                cl::core::loc::kBidErrOverseasCap
            );
        }
    }

    const std::size_t slot_index = st.retained_player_ids.size();
    const cl::core::Credits slab_cost = config_.preset.retention_slabs[slot_index];
    const cl::core::Credits final_cost = custom_cost.has_value() ? *custom_cost : slab_cost;
    if (final_cost < slab_cost) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::InvalidValue,
            "Retention cost cannot be below minimum slab cost",
            "RETENTION_BELOW_SLAB"
        );
    }
    if (final_cost > st.remaining_purse || final_cost > calculate_max_safe_bid(team_id)) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::OutOfRange,
            "Insufficient purse/reserve to retain player",
            cl::core::loc::kBidErrInsufficientRes
        );
    }

    // Assign through TeamManager first (atomic rollback guarantee)
    auto assign_res = team_manager_.assign_player_to_team(
        team_id, player_id, config_.preset, config_.squad_policy);
    if (!assign_res) {
        return assign_res;
    }

    st.remaining_purse -= final_cost;
    st.retained_player_ids.push_back(player_id);
    retained_costs_.insert_or_assign(player_id, final_cost);
    refresh_team_derived_counts(st);

    emit_event(AuctionEventType::PlayerRetained, -1, team_id, player_id, final_cost,
               "PLAYER_RETAINED", "Slot " + std::to_string(slot_index + 1));
    return cl::core::Result<bool>::ok(true);
}

cl::core::Result<bool> AuctionEngine::release_player(const cl::core::TeamId& team_id,
                                                     const cl::core::PlayerId& player_id) {
    if (phase_ != AuctionPhase::RetentionWindow) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::InvalidValue,
            "Releases are only allowed during RetentionWindow phase",
            "AUCTION_WRONG_PHASE"
        );
    }
    auto st_it = team_states_.find(team_id);
    if (st_it == team_states_.end()) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::InvalidReference,
            "Unknown participating team: " + team_id,
            "TEAM_NOT_FOUND"
        );
    }
    auto& st = st_it->second;
    auto rit = std::find(st.retained_player_ids.begin(), st.retained_player_ids.end(), player_id);
    if (rit == st.retained_player_ids.end()) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::InvalidReference,
            "Player is not currently retained by team " + team_id,
            "PLAYER_NOT_RETAINED"
        );
    }

    auto unassign_res = team_manager_.unassign_player_from_team(team_id, player_id);
    if (!unassign_res) {
        return unassign_res;
    }

    cl::core::Credits refund = 0;
    if (auto cit = retained_costs_.find(player_id); cit != retained_costs_.end()) {
        refund = cit->second;
        retained_costs_.erase(cit);
    }
    st.remaining_purse += refund;
    st.retained_player_ids.erase(rit);
    refresh_team_derived_counts(st);

    emit_event(AuctionEventType::PlayerReleased, -1, team_id, player_id, refund,
               "PLAYER_RELEASED", "Refunded to team purse");
    return cl::core::Result<bool>::ok(true);
}

std::string AuctionEngine::set_name_for_player(const cl::core::Player& player) const {
    if (player.cap_status == cl::core::CapStatus::Marquee) return "Marquee";
    switch (player.primary_role) {
        case cl::core::PrimaryRole::Batter:            return "Batters";
        case cl::core::PrimaryRole::Wicketkeeper:      return "Wicketkeepers";
        case cl::core::PrimaryRole::BattingAllRounder: return "Batting All-Rounders";
        case cl::core::PrimaryRole::BowlingAllRounder: return "Bowling All-Rounders";
        case cl::core::PrimaryRole::PaceBowler:        return "Pace Bowlers";
        case cl::core::PrimaryRole::SpinBowler:        return "Spin Bowlers";
    }
    return "General";
}

std::int32_t AuctionEngine::set_sort_rank(const cl::core::Player& player) const noexcept {
    if (player.cap_status == cl::core::CapStatus::Marquee) return 0;
    switch (player.primary_role) {
        case cl::core::PrimaryRole::Batter:            return 1;
        case cl::core::PrimaryRole::Wicketkeeper:      return 2;
        case cl::core::PrimaryRole::BattingAllRounder: return 3;
        case cl::core::PrimaryRole::BowlingAllRounder: return 4;
        case cl::core::PrimaryRole::PaceBowler:        return 5;
        case cl::core::PrimaryRole::SpinBowler:        return 6;
    }
    return 7;
}

cl::core::Result<std::int32_t> AuctionEngine::build_auction_pool(
    const std::vector<cl::core::PlayerId>& candidate_player_ids) {
    if (phase_ != AuctionPhase::RetentionWindow && phase_ != AuctionPhase::ReadyToStart) {
        return cl::core::Result<std::int32_t>::fail(
            cl::core::ErrorCode::InvalidValue,
            "Auction pool cannot be rebuilt after auction starts",
            "AUCTION_WRONG_PHASE"
        );
    }

    std::vector<cl::core::PlayerId> pool_ids = candidate_player_ids.empty()
                                                   ? team_manager_.get_unassigned_player_ids()
                                                   : candidate_player_ids;

    std::set<cl::core::PlayerId> seen;
    std::vector<const cl::core::Player*> entries;
    for (const auto& pid : pool_ids) {
        const auto* p = team_manager_.find_player(pid);
        if (!p) {
            return cl::core::Result<std::int32_t>::fail(
                cl::core::ErrorCode::InvalidReference,
                "Unknown candidate player: " + pid,
                "PLAYER_NOT_FOUND"
            );
        }
        if (team_manager_.find_player_team(pid).has_value()) {
            continue; // skip already retained/assigned players cleanly
        }
        if (config_.squad_policy.enforce_gender_pool &&
            p->gender_pool != config_.squad_policy.required_gender_pool) {
            continue; // skip mismatched gender pool cleanly
        }
        if (!seen.insert(pid).second) {
            continue; // avoid duplicate lots
        }
        entries.push_back(p);
    }

    // Deterministic ordering: Set rank -> Cap status (Marquee/Capped/Uncapped) -> Base price desc -> PlayerId asc
    std::sort(entries.begin(), entries.end(), [this](const cl::core::Player* a, const cl::core::Player* b) {
        const int ra = set_sort_rank(*a);
        const int rb = set_sort_rank(*b);
        if (ra != rb) return ra < rb;
        if (a->base_price != b->base_price) return a->base_price > b->base_price;
        return a->id < b->id;
    });

    lots_.clear();
    unsold_pool_.clear();
    lots_.reserve(entries.size());
    for (std::size_t i = 0; i < entries.size(); ++i) {
        cl::core::AuctionLotRecord lot;
        lot.lot_index = static_cast<std::int32_t>(i);
        lot.set_name = set_name_for_player(*entries[i]);
        lot.player_id = entries[i]->id;
        lot.base_price = entries[i]->base_price;
        lot.status = cl::core::AuctionLotStatus::Pending;
        lots_.push_back(std::move(lot));
    }

    current_lot_index_ = -1;
    phase_ = AuctionPhase::ReadyToStart;
    emit_event(AuctionEventType::PoolBuilt, -1, "", "", static_cast<cl::core::Credits>(lots_.size()),
               "POOL_BUILT", "Built " + std::to_string(lots_.size()) + " lots");
    return cl::core::Result<std::int32_t>::ok(static_cast<std::int32_t>(lots_.size()));
}

cl::core::Result<std::int32_t> AuctionEngine::start_next_lot() {
    if (phase_ != AuctionPhase::ReadyToStart) {
        return cl::core::Result<std::int32_t>::fail(
            cl::core::ErrorCode::InvalidValue,
            "Cannot start next lot in current auction phase",
            "AUCTION_WRONG_PHASE"
        );
    }

    const std::int32_t next_idx = current_lot_index_ + 1;
    if (next_idx >= static_cast<std::int32_t>(lots_.size())) {
        if (config_.allow_accelerated_round && !is_accelerated_round_ && !unsold_pool_.empty()) {
            phase_ = AuctionPhase::AcceleratedNomination;
        } else {
            phase_ = AuctionPhase::Complete;
            emit_event(AuctionEventType::AuctionCompleted, -1, "", "", 0, "AUCTION_COMPLETED");
        }
        return cl::core::Result<std::int32_t>::ok(-1);
    }

    current_lot_index_ = next_idx;
    auto& lot = lots_[static_cast<std::size_t>(current_lot_index_)];
    lot.status = cl::core::AuctionLotStatus::Active;
    current_high_bidder_id_.clear();
    current_high_bid_ = 0;
    rtm_eligible_team_id_.reset();
    passed_teams_.clear();
    phase_ = AuctionPhase::LiveLot;

    emit_event(AuctionEventType::LotPresented, lot.lot_index, "", lot.player_id, lot.base_price,
               "LOT_PRESENTED", lot.set_name);
    return cl::core::Result<std::int32_t>::ok(lot.lot_index);
}

cl::core::Credits AuctionEngine::calculate_bid_increment(cl::core::Credits current_bid) const noexcept {
    for (const auto& tier : config_.increment_tiers) {
        if (!tier.below_amount.has_value() || current_bid < *tier.below_amount) {
            return tier.step;
        }
    }
    return 50000;
}

cl::core::Credits AuctionEngine::calculate_required_next_bid() const noexcept {
    if (phase_ != AuctionPhase::LiveLot || current_lot_index_ < 0 ||
        current_lot_index_ >= static_cast<std::int32_t>(lots_.size())) {
        return 0;
    }
    const auto& lot = lots_[static_cast<std::size_t>(current_lot_index_)];
    if (current_high_bidder_id_.empty()) {
        return lot.base_price;
    }
    return current_high_bid_ + calculate_bid_increment(current_high_bid_);
}

cl::core::Credits AuctionEngine::calculate_max_safe_bid(const cl::core::TeamId& team_id) const noexcept {
    auto it = team_states_.find(team_id);
    if (it == team_states_.end()) return 0;
    const auto& st = it->second;
    const auto squad_sz = static_cast<std::int32_t>(st.squad_player_ids.size());
    const std::int32_t slots_after_this = std::max(0, config_.preset.min_squad - squad_sz - 1);
    const cl::core::Credits reserve =
        static_cast<cl::core::Credits>(slots_after_this) * config_.preset.lowest_base_price;
    return std::max<cl::core::Credits>(0, st.remaining_purse - reserve);
}

bool AuctionEngine::can_team_afford_bid(const cl::core::TeamId& team_id,
                                        const cl::core::Player& player,
                                        cl::core::Credits bid_amount) const noexcept {
    auto it = team_states_.find(team_id);
    if (it == team_states_.end()) return false;
    const auto& st = it->second;
    if (static_cast<std::int32_t>(st.squad_player_ids.size()) >= config_.preset.max_squad) {
        return false;
    }
    if (player.is_overseas_in_default_league &&
        st.overseas_count >= config_.preset.max_overseas_squad) {
        return false;
    }
    if (bid_amount > st.remaining_purse) return false;
    if (bid_amount > calculate_max_safe_bid(team_id)) return false;
    return true;
}

AuctionTransactionResult AuctionEngine::submit_bid(const cl::core::TeamId& team_id,
                                                   cl::core::Credits bid_amount) {
    auto reject = [&](cl::core::BidResultCode code, const char* key, const std::string& msg) {
        ++total_bids_rejected_;
        const std::uint64_t seq = emit_event(
            AuctionEventType::BidRejected,
            current_lot_index_,
            team_id,
            (current_lot_index_ >= 0 && current_lot_index_ < static_cast<std::int32_t>(lots_.size()))
                ? lots_[static_cast<std::size_t>(current_lot_index_)].player_id
                : cl::core::PlayerId{},
            bid_amount,
            key,
            msg
        );
        return AuctionTransactionResult{code, key, msg, seq, calculate_required_next_bid()};
    };

    if (phase_ != AuctionPhase::LiveLot || current_lot_index_ < 0 ||
        current_lot_index_ >= static_cast<std::int32_t>(lots_.size())) {
        return reject(cl::core::BidResultCode::LotNotActive, "BID_ERR_LOT_NOT_ACTIVE",
                      "No active auction lot to bid on");
    }

    auto st_it = team_states_.find(team_id);
    if (st_it == team_states_.end()) {
        return reject(cl::core::BidResultCode::UnknownTeam, "TEAM_NOT_FOUND",
                      "Unknown participating team: " + team_id);
    }

    auto& lot = lots_[static_cast<std::size_t>(current_lot_index_)];
    const auto* player = team_manager_.find_player(lot.player_id);
    if (!player) {
        return reject(cl::core::BidResultCode::UnknownPlayer, "PLAYER_NOT_FOUND",
                      "Lot player missing from database");
    }
    if (passed_teams_.contains(team_id)) {
        return reject(cl::core::BidResultCode::LotNotActive, "BID_ERR_ALREADY_PASSED",
                      "Team already passed on this lot");
    }
    if (current_high_bidder_id_ == team_id) {
        return reject(cl::core::BidResultCode::AlreadyHighestBidder, "BID_ERR_ALREADY_HIGHEST",
                      "Team is already the highest bidder");
    }

    const cl::core::Credits min_next = calculate_required_next_bid();
    if (bid_amount < min_next) {
        return reject(cl::core::BidResultCode::BelowMinimumIncrement, "BID_ERR_LOW_INCREMENT",
                      "Bid must be at least " + std::to_string(min_next));
    }

    const auto& st = st_it->second;
    if (static_cast<std::int32_t>(st.squad_player_ids.size()) >= config_.preset.max_squad) {
        return reject(cl::core::BidResultCode::SquadFull, cl::core::loc::kBidErrSquadFull,
                      "Maximum squad size reached");
    }
    if (player->is_overseas_in_default_league &&
        st.overseas_count >= config_.preset.max_overseas_squad) {
        return reject(cl::core::BidResultCode::OverseasCapReached, cl::core::loc::kBidErrOverseasCap,
                      "Maximum overseas squad limit reached");
    }
    if (bid_amount > st.remaining_purse) {
        return reject(cl::core::BidResultCode::ExceedsRemainingPurse, "BID_ERR_OVER_PURSE",
                      "Bid exceeds remaining team purse");
    }
    if (bid_amount > calculate_max_safe_bid(team_id)) {
        return reject(cl::core::BidResultCode::InsufficientSquadReserve,
                      cl::core::loc::kBidErrInsufficientRes,
                      "Bid would leave insufficient purse for minimum squad");
    }

    // Accepted — commit cleanly (single source of truth)
    current_high_bidder_id_ = team_id;
    current_high_bid_ = bid_amount;
    ++total_bids_accepted_;

    const std::uint64_t seq = emit_event(
        AuctionEventType::BidAccepted, lot.lot_index, team_id, lot.player_id, bid_amount,
        cl::core::loc::kUiAuctionBid
    );
    lot.bid_history.push_back(cl::core::BidEntry{team_id, bid_amount, seq, false});

    return AuctionTransactionResult{
        cl::core::BidResultCode::Accepted,
        cl::core::loc::kUiAuctionBid,
        "Bid accepted",
        seq,
        calculate_required_next_bid()
    };
}

cl::core::Result<bool> AuctionEngine::pass_lot(const cl::core::TeamId& team_id) {
    if (phase_ != AuctionPhase::LiveLot || current_lot_index_ < 0) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::InvalidValue,
            "No active lot",
            "BID_ERR_LOT_NOT_ACTIVE"
        );
    }
    if (!team_states_.contains(team_id)) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::InvalidReference,
            "Unknown team: " + team_id,
            "TEAM_NOT_FOUND"
        );
    }
    if (current_high_bidder_id_ == team_id) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::InvalidValue,
            "Highest bidder cannot pass their own active bid",
            "BID_ERR_ALREADY_HIGHEST"
        );
    }
    if (passed_teams_.insert(team_id).second) {
        emit_event(AuctionEventType::TeamPassed, current_lot_index_, team_id,
                   lots_[static_cast<std::size_t>(current_lot_index_)].player_id, 0,
                   cl::core::loc::kUiAuctionPass);
    }
    return cl::core::Result<bool>::ok(true);
}

cl::core::Result<bool> AuctionEngine::record_ai_exit_reason(const cl::core::AIExitReason& reason) {
    if (current_lot_index_ < 0 || current_lot_index_ >= static_cast<std::int32_t>(lots_.size())) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::InvalidValue,
            "No active/recent lot to attach AI exit reason",
            "AUCTION_WRONG_PHASE"
        );
    }
    if (!team_states_.contains(reason.team_id)) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::InvalidReference,
            "Unknown team: " + reason.team_id,
            "TEAM_NOT_FOUND"
        );
    }
    auto& lot = lots_[static_cast<std::size_t>(current_lot_index_)];
    lot.ai_exit_reasons.push_back(reason);
    emit_event(AuctionEventType::AiExitRecorded, lot.lot_index, reason.team_id, lot.player_id,
               reason.max_valuation, std::string(cl::core::to_string(reason.reason_code)));
    return cl::core::Result<bool>::ok(true);
}

std::optional<cl::core::TeamId> AuctionEngine::find_rtm_eligible_team(
    const cl::core::Player& player,
    const cl::core::TeamId& current_winner_id,
    cl::core::Credits bid_amount) const {
    if (!config_.allow_rtm || !player.previous_team_id.has_value()) {
        return std::nullopt;
    }
    const auto& prev_id = *player.previous_team_id;
    if (prev_id == current_winner_id) return std::nullopt;
    auto it = team_states_.find(prev_id);
    if (it == team_states_.end() || it->second.rtm_cards_remaining <= 0) {
        return std::nullopt;
    }
    if (!can_team_afford_bid(prev_id, player, bid_amount)) {
        return std::nullopt;
    }
    return prev_id;
}

cl::core::Result<bool> AuctionEngine::finalize_award(cl::core::AuctionLotRecord& lot,
                                                     const cl::core::TeamId& winner_id,
                                                     cl::core::Credits final_price,
                                                     bool via_rtm) {
    auto st_it = team_states_.find(winner_id);
    if (st_it == team_states_.end()) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::InvalidReference,
            "Unknown winning team: " + winner_id,
            "TEAM_NOT_FOUND"
        );
    }
    const auto* player = team_manager_.find_player(lot.player_id);
    if (!player || !can_team_afford_bid(winner_id, *player, final_price)) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::InvalidValue,
            "Winning team cannot legally complete purchase",
            cl::core::loc::kBidErrInsufficientRes
        );
    }

    // Mutate TeamManager first; only deduct purse & finalize lot if assignment succeeds
    auto assign_res = team_manager_.assign_player_to_team(
        winner_id, lot.player_id, config_.preset, config_.squad_policy);
    if (!assign_res) {
        return assign_res;
    }

    auto& st = st_it->second;
    st.remaining_purse -= final_price;
    if (via_rtm && st.rtm_cards_remaining > 0) {
        --st.rtm_cards_remaining;
    }
    refresh_team_derived_counts(st);

    lot.status = via_rtm ? cl::core::AuctionLotStatus::RtmMatched
                         : cl::core::AuctionLotStatus::Sold;
    lot.winning_team_id = winner_id;
    lot.final_price = final_price;

    // Remove from unsold pool if sold in accelerated round
    unsold_pool_.erase(std::remove(unsold_pool_.begin(), unsold_pool_.end(), lot.player_id),
                       unsold_pool_.end());

    emit_event(AuctionEventType::LotSold, lot.lot_index, winner_id, lot.player_id, final_price,
               cl::core::loc::kUiAuctionSold, via_rtm ? "RTM" : "HAMMER");
    advance_after_lot_closed();
    return cl::core::Result<bool>::ok(true);
}

void AuctionEngine::advance_after_lot_closed() {
    current_high_bidder_id_.clear();
    current_high_bid_ = 0;
    rtm_eligible_team_id_.reset();
    passed_teams_.clear();

    if (current_lot_index_ + 1 < static_cast<std::int32_t>(lots_.size())) {
        phase_ = AuctionPhase::ReadyToStart;
    } else if (config_.allow_accelerated_round && !is_accelerated_round_ && !unsold_pool_.empty()) {
        phase_ = AuctionPhase::AcceleratedNomination;
    } else {
        phase_ = AuctionPhase::Complete;
        emit_event(AuctionEventType::AuctionCompleted, -1, "", "", 0, "AUCTION_COMPLETED");
    }
}

cl::core::Result<cl::core::AuctionLotStatus> AuctionEngine::close_current_lot() {
    if (phase_ != AuctionPhase::LiveLot || current_lot_index_ < 0 ||
        current_lot_index_ >= static_cast<std::int32_t>(lots_.size())) {
        return cl::core::Result<cl::core::AuctionLotStatus>::fail(
            cl::core::ErrorCode::InvalidValue,
            "No active lot to close",
            "BID_ERR_LOT_NOT_ACTIVE"
        );
    }

    auto& lot = lots_[static_cast<std::size_t>(current_lot_index_)];
    if (current_high_bidder_id_.empty()) {
        lot.status = cl::core::AuctionLotStatus::Unsold;
        if (std::find(unsold_pool_.begin(), unsold_pool_.end(), lot.player_id) ==
            unsold_pool_.end()) {
            unsold_pool_.push_back(lot.player_id);
        }
        emit_event(AuctionEventType::LotUnsold, lot.lot_index, "", lot.player_id, 0,
                   cl::core::loc::kUiAuctionUnsold);
        advance_after_lot_closed();
        return cl::core::Result<cl::core::AuctionLotStatus>::ok(cl::core::AuctionLotStatus::Unsold);
    }

    const auto* player = team_manager_.find_player(lot.player_id);
    if (player) {
        if (auto rtm_team = find_rtm_eligible_team(*player, current_high_bidder_id_, current_high_bid_)) {
            rtm_eligible_team_id_ = *rtm_team;
            phase_ = AuctionPhase::AwaitingRtm;
            emit_event(AuctionEventType::RtmOffered, lot.lot_index, *rtm_team, lot.player_id,
                       current_high_bid_, cl::core::loc::kUiAuctionRtm);
            return cl::core::Result<cl::core::AuctionLotStatus>::ok(cl::core::AuctionLotStatus::Active);
        }
    }

    auto award = finalize_award(lot, current_high_bidder_id_, current_high_bid_, false);
    if (!award) {
        return cl::core::Result<cl::core::AuctionLotStatus>::fail(
            award.error().code, award.error().message, award.error().key);
    }
    return cl::core::Result<cl::core::AuctionLotStatus>::ok(lot.status);
}

cl::core::Result<bool> AuctionEngine::exercise_rtm(const cl::core::TeamId& team_id, bool accept) {
    if (phase_ != AuctionPhase::AwaitingRtm || !rtm_eligible_team_id_.has_value()) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::InvalidValue,
            "No lot is currently awaiting an RTM decision",
            "RTM_NOT_ACTIVE"
        );
    }
    if (*rtm_eligible_team_id_ != team_id) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::InvalidValue,
            "Team is not eligible to exercise RTM on this lot",
            "RTM_WRONG_TEAM"
        );
    }

    auto& lot = lots_[static_cast<std::size_t>(current_lot_index_)];
    if (accept) {
        const std::uint64_t seq = emit_event(
            AuctionEventType::RtmAccepted, lot.lot_index, team_id, lot.player_id,
            current_high_bid_, cl::core::loc::kUiAuctionRtm
        );
        lot.bid_history.push_back(cl::core::BidEntry{team_id, current_high_bid_, seq, true});
        return finalize_award(lot, team_id, current_high_bid_, true);
    }

    emit_event(AuctionEventType::RtmDeclined, lot.lot_index, team_id, lot.player_id,
               current_high_bid_, "RTM_DECLINED");
    return finalize_award(lot, current_high_bidder_id_, current_high_bid_, false);
}

cl::core::Result<std::int32_t> AuctionEngine::start_accelerated_round(
    const std::vector<cl::core::PlayerId>& nominated_unsold_ids) {
    if (phase_ != AuctionPhase::AcceleratedNomination) {
        return cl::core::Result<std::int32_t>::fail(
            cl::core::ErrorCode::InvalidValue,
            "Accelerated round can only start after primary sets finish with unsold players",
            "AUCTION_WRONG_PHASE"
        );
    }
    if (nominated_unsold_ids.empty()) {
        phase_ = AuctionPhase::Complete;
        emit_event(AuctionEventType::AuctionCompleted, -1, "", "", 0, "AUCTION_COMPLETED");
        return cl::core::Result<std::int32_t>::ok(0);
    }

    std::set<cl::core::PlayerId> unsold_set(unsold_pool_.begin(), unsold_pool_.end());
    std::set<cl::core::PlayerId> seen;
    std::int32_t added = 0;

    for (const auto& pid : nominated_unsold_ids) {
        if (!unsold_set.contains(pid)) {
            return cl::core::Result<std::int32_t>::fail(
                cl::core::ErrorCode::InvalidValue,
                "Nominated player is not in the unsold pool: " + pid,
                "ACCEL_INVALID_PLAYER"
            );
        }
        if (!seen.insert(pid).second) continue;
        const auto* p = team_manager_.find_player(pid);
        if (!p) continue;
        cl::core::AuctionLotRecord lot;
        lot.lot_index = static_cast<std::int32_t>(lots_.size());
        lot.set_name = "Accelerated";
        lot.player_id = pid;
        lot.base_price = p->base_price;
        lot.status = cl::core::AuctionLotStatus::Pending;
        lots_.push_back(std::move(lot));
        ++added;
    }

    is_accelerated_round_ = true;
    phase_ = (added > 0) ? AuctionPhase::ReadyToStart : AuctionPhase::Complete;
    emit_event(AuctionEventType::AcceleratedRoundStarted, -1, "", "", added,
               "ACCELERATED_ROUND_STARTED");
    return cl::core::Result<std::int32_t>::ok(added);
}

cl::core::ValidationReport AuctionEngine::finish_auction() {
    cl::core::ValidationReport report;
    for (const auto& tid : participating_teams_) {
        auto team_rep = team_manager_.validate_squad(tid, config_.preset, config_.xi_rules,
                                                     config_.squad_policy);
        for (auto& issue : team_rep.issues) {
            issue.path = tid + "." + issue.path;
            report.issues.push_back(std::move(issue));
        }
    }
    if (phase_ != AuctionPhase::Complete) {
        phase_ = AuctionPhase::Complete;
        emit_event(AuctionEventType::AuctionCompleted, -1, "", "", 0, "AUCTION_COMPLETED");
    }
    return report;
}

const cl::core::TeamAuctionState* AuctionEngine::get_team_state(
    const cl::core::TeamId& team_id) const noexcept {
    auto it = team_states_.find(team_id);
    return (it == team_states_.end()) ? nullptr : &it->second;
}

AuctionPublicSnapshot AuctionEngine::get_public_snapshot() const {
    AuctionPublicSnapshot snap;
    snap.phase = phase_;
    snap.current_lot_index = current_lot_index_;
    snap.total_lots = static_cast<std::int32_t>(lots_.size());
    snap.is_accelerated_round = is_accelerated_round_;
    if (current_lot_index_ >= 0 && current_lot_index_ < static_cast<std::int32_t>(lots_.size())) {
        snap.current_lot = lots_[static_cast<std::size_t>(current_lot_index_)];
    }
    snap.required_next_bid = calculate_required_next_bid();
    snap.current_high_bidder_id = current_high_bidder_id_;
    snap.current_high_bid = current_high_bid_;
    snap.rtm_eligible_team_id = rtm_eligible_team_id_;
    snap.unsold_player_ids = unsold_pool_;

    for (std::size_t i = static_cast<std::size_t>(std::max(0, current_lot_index_ + 1));
         i < lots_.size(); ++i) {
        if (lots_[i].status == cl::core::AuctionLotStatus::Pending) {
            snap.remaining_pool_ids.push_back(lots_[i].player_id);
        }
    }
    snap.remaining_lots_count = snap.remaining_pool_ids.size();

    for (const auto& tid : participating_teams_) {
        if (auto it = team_states_.find(tid); it != team_states_.end()) {
            snap.team_states.push_back(it->second);
            snap.team_max_safe_bids.insert_or_assign(tid, calculate_max_safe_bid(tid));
        }
    }
    for (const auto& pt : passed_teams_) {
        snap.passed_team_ids.push_back(pt);
    }
    return snap;
}

AuctionHistoryReport AuctionEngine::get_history_report() const {
    AuctionHistoryReport rep;
    rep.lots = lots_;
    rep.events = events_;
    rep.unsold_player_ids = unsold_pool_;
    rep.total_bids_accepted = total_bids_accepted_;
    rep.total_bids_rejected = total_bids_rejected_;

    for (const auto& tid : participating_teams_) {
        rep.total_spend_by_team.insert_or_assign(tid, 0);
    }
    for (const auto& [pid, cost] : retained_costs_) {
        if (auto owner = team_manager_.find_player_team(pid)) {
            rep.total_spend_by_team[*owner] += cost;
        }
        if (const auto* p = team_manager_.find_player(pid)) {
            rep.spend_by_role[p->primary_role] += cost;
        }
    }
    for (const auto& lot : lots_) {
        if (lot.status == cl::core::AuctionLotStatus::Sold ||
            lot.status == cl::core::AuctionLotStatus::RtmMatched) {
            rep.total_spend_by_team[lot.winning_team_id] += lot.final_price;
            if (const auto* p = team_manager_.find_player(lot.player_id)) {
                rep.spend_by_role[p->primary_role] += lot.final_price;
            }
            if (!rep.highest_sale.has_value() || lot.final_price > rep.highest_sale->final_price) {
                rep.highest_sale = lot;
            }
        }
    }
    return rep;
}

AuctionCheckpointState AuctionEngine::export_checkpoint() const {
    return AuctionCheckpointState{
        config_,
        phase_,
        participating_teams_,
        team_states_,
        retained_costs_,
        lots_,
        unsold_pool_,
        events_,
        current_lot_index_,
        is_accelerated_round_,
        current_high_bidder_id_,
        current_high_bid_,
        rtm_eligible_team_id_,
        passed_teams_,
        next_event_seq_,
        total_bids_accepted_,
        total_bids_rejected_
    };
}

cl::core::Result<bool> AuctionEngine::import_checkpoint(const AuctionCheckpointState& cp) {
    if (cp.phase == AuctionPhase::Uninitialized) {
        config_ = cp.config;
        phase_ = AuctionPhase::Uninitialized;
        participating_teams_.clear();
        team_states_.clear();
        retained_costs_.clear();
        lots_.clear();
        unsold_pool_.clear();
        events_.clear();
        current_lot_index_ = -1;
        is_accelerated_round_ = false;
        current_high_bidder_id_.clear();
        current_high_bid_ = 0;
        rtm_eligible_team_id_.reset();
        passed_teams_.clear();
        next_event_seq_ = 1;
        total_bids_accepted_ = 0;
        total_bids_rejected_ = 0;
        return cl::core::Result<bool>::ok(true);
    }

    if (!validate_config_internal(cp.config)) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::InvalidValue, "Invalid auction config in checkpoint", "AUCTION_CP_BAD_CONFIG");
    }
    if (cp.participating_teams.size() < 2) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::InvalidValue, "Checkpoint requires >= 2 participating teams", "AUCTION_CP_TEAMS");
    }
    std::set<cl::core::TeamId> team_set;
    for (const auto& tid : cp.participating_teams) {
        if (!team_manager_.find_team(tid)) {
            return cl::core::Result<bool>::fail(
                cl::core::ErrorCode::InvalidReference,
                "Checkpoint team missing in TeamManager: " + tid,
                "AUCTION_CP_TEAM_MISSING");
        }
        if (!team_set.insert(tid).second) {
            return cl::core::Result<bool>::fail(
                cl::core::ErrorCode::DuplicateId,
                "Duplicate participating team in checkpoint: " + tid,
                "AUCTION_CP_TEAM_DUP");
        }
    }
    if (cp.team_states.size() != team_set.size()) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::InvalidValue, "Team state map size mismatch", "AUCTION_CP_STATE_SIZE");
    }
    for (const auto& [tid, st] : cp.team_states) {
        if (!team_set.contains(tid) || st.team_id != tid) {
            return cl::core::Result<bool>::fail(
                cl::core::ErrorCode::InvalidValue, "Team state key mismatch: " + tid, "AUCTION_CP_STATE_KEY");
        }
        if (st.starting_purse <= 0 || st.remaining_purse < 0 ||
            st.remaining_purse > st.starting_purse || st.rtm_cards_remaining < 0 ||
            st.overseas_count < 0) {
            return cl::core::Result<bool>::fail(
                cl::core::ErrorCode::OutOfRange, "Invalid purse or counter in team state: " + tid,
                "AUCTION_CP_PURSE_INVALID");
        }
        for (const auto& pid : st.squad_player_ids) {
            if (!team_manager_.find_player(pid)) {
                return cl::core::Result<bool>::fail(
                    cl::core::ErrorCode::InvalidReference,
                    "Team squad references unknown player: " + pid, "AUCTION_CP_PLAYER_MISSING");
            }
        }
        for (const auto& pid : st.retained_player_ids) {
            if (!team_manager_.find_player(pid)) {
                return cl::core::Result<bool>::fail(
                    cl::core::ErrorCode::InvalidReference,
                    "Retained list references unknown player: " + pid, "AUCTION_CP_PLAYER_MISSING");
            }
        }
    }
    for (const auto& [pid, cost] : cp.retained_costs) {
        if (!team_manager_.find_player(pid) || cost < 0) {
            return cl::core::Result<bool>::fail(
                cl::core::ErrorCode::InvalidValue, "Invalid retained cost entry: " + pid, "AUCTION_CP_RETAINED");
        }
    }
    for (const auto& lot : cp.lots) {
        if (!team_manager_.find_player(lot.player_id) || lot.base_price < 0 || lot.final_price < 0) {
            return cl::core::Result<bool>::fail(
                cl::core::ErrorCode::InvalidValue, "Invalid lot record in checkpoint", "AUCTION_CP_LOT_INVALID");
        }
        if (!lot.winning_team_id.empty() && !team_set.contains(lot.winning_team_id)) {
            return cl::core::Result<bool>::fail(
                cl::core::ErrorCode::InvalidReference, "Lot references unknown winner team", "AUCTION_CP_WINNER");
        }
    }
    if (cp.current_lot_index < -1 ||
        cp.current_lot_index >= static_cast<std::int32_t>(cp.lots.size())) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::OutOfRange, "current_lot_index out of bounds", "AUCTION_CP_LOT_INDEX");
    }
    if ((cp.phase == AuctionPhase::LiveLot || cp.phase == AuctionPhase::AwaitingRtm) &&
        cp.current_lot_index < 0) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::InvalidValue, "Active lot phase requires valid current_lot_index",
            "AUCTION_CP_ACTIVE_LOT");
    }
    if (cp.current_high_bid < 0) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::OutOfRange, "Negative current_high_bid", "AUCTION_CP_HIGH_BID");
    }
    if (!cp.current_high_bidder_id.empty() && !team_set.contains(cp.current_high_bidder_id)) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::InvalidReference, "Unknown current_high_bidder_id", "AUCTION_CP_BIDDER");
    }
    if (cp.rtm_eligible_team_id.has_value() && !team_set.contains(*cp.rtm_eligible_team_id)) {
        return cl::core::Result<bool>::fail(
            cl::core::ErrorCode::InvalidReference, "Unknown rtm_eligible_team_id", "AUCTION_CP_RTM_TEAM");
    }
    for (const auto& tid : cp.passed_teams) {
        if (!team_set.contains(tid)) {
            return cl::core::Result<bool>::fail(
                cl::core::ErrorCode::InvalidReference, "Unknown passed team: " + tid, "AUCTION_CP_PASSED_TEAM");
        }
    }
    for (const auto& pid : cp.unsold_pool) {
        if (!team_manager_.find_player(pid)) {
            return cl::core::Result<bool>::fail(
                cl::core::ErrorCode::InvalidReference, "Unknown unsold player: " + pid, "AUCTION_CP_UNSOLD_PLAYER");
        }
    }

    // Atomic commit
    config_ = cp.config;
    phase_ = cp.phase;
    participating_teams_ = cp.participating_teams;
    team_states_ = cp.team_states;
    retained_costs_ = cp.retained_costs;
    lots_ = cp.lots;
    unsold_pool_ = cp.unsold_pool;
    events_ = cp.events;
    current_lot_index_ = cp.current_lot_index;
    is_accelerated_round_ = cp.is_accelerated_round;
    current_high_bidder_id_ = cp.current_high_bidder_id;
    current_high_bid_ = cp.current_high_bid;
    rtm_eligible_team_id_ = cp.rtm_eligible_team_id;
    passed_teams_ = cp.passed_teams;
    next_event_seq_ = cp.next_event_seq;
    total_bids_accepted_ = cp.total_bids_accepted;
    total_bids_rejected_ = cp.total_bids_rejected;
    return cl::core::Result<bool>::ok(true);
}

} // namespace cl::auction
