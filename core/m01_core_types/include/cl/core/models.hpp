#pragma once

#include "cl/core/enums.hpp"
#include "cl/core/types.hpp"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace cl::core {

// ---------------- Player ----------------
struct PlayerRatings {
    std::int32_t bat_pace        = 50;
    std::int32_t bat_spin        = 50;
    std::int32_t bat_power       = 50;
    std::int32_t bat_timing      = 50;
    std::int32_t bat_rotation    = 50;
    std::int32_t bat_temperament = 50;
    double       bowl_speed_kph  = 0.0;
    std::int32_t bowl_accuracy   = 0;
    std::int32_t bowl_swing      = 0;
    std::int32_t bowl_seam       = 0;
    std::int32_t bowl_spin_turn  = 0;
    std::int32_t bowl_death      = 0;
    std::int32_t field_reflex    = 50;
    std::int32_t field_throw     = 50;
    std::int32_t keeping         = 5;
};

struct Player {
    PlayerId id;
    std::string full_name;
    std::string display_name;
    GenderPool gender_pool = GenderPool::Men;
    std::string nationality_code;
    bool is_overseas_in_default_league = false;
    std::int32_t age = 24;
    std::int32_t peak_age = 29;
    PrimaryRole primary_role = PrimaryRole::Batter;
    std::vector<std::string> archetype_tags;
    BattingHand batting_hand = BattingHand::RHB;
    BowlingStyle bowling_style = BowlingStyle::None;
    CapStatus cap_status = CapStatus::Uncapped;
    Credits base_price = 200000;
    std::int32_t potential_ceiling = 75;
    std::optional<TeamId> previous_team_id;
    std::optional<Credits> retained_salary;
    std::int32_t clutch_rating = 60;
    PlayerRatings ratings{};
};

// Dynamic runtime state kept separate from immutable database templates
struct PlayerDynamicState {
    PlayerId player_id;
    float current_form     = 0.0f;  // [-15, +15]
    float fatigue          = 0.0f;  // [0, 100]
    float comfort_vs_pace  = 50.0f; // [0, 100]
    float comfort_vs_spin  = 50.0f; // [0, 100]
    std::string career_memory_ref;
};

// ---------------- Team / Franchise ----------------
struct BoundaryDimensions {
    std::int32_t straight_m = 72;
    std::int32_t square_m   = 66;
};

struct Team {
    TeamId id;
    std::string name;
    std::string short_code;
    std::string city;
    std::string primary_color_hex   = "#0D1B2A";
    std::string secondary_color_hex = "#D4A037";
    PitchProfile home_pitch_profile = PitchProfile::Balanced;
    BoundaryDimensions home_boundary_m{};
    bool is_human_controlled = false;
    AIPersonality ai_personality = AIPersonality::Planner;
};

struct TeamAuctionState {
    TeamId team_id;
    Credits starting_purse  = 0;
    Credits remaining_purse = 0;
    std::vector<PlayerId> retained_player_ids;
    std::vector<PlayerId> squad_player_ids;
    std::int32_t rtm_cards_remaining = 0;
    std::int32_t overseas_count      = 0;
    std::map<PrimaryRole, std::int32_t> role_fill_counts;
};

struct TeamPlayingXIState {
    TeamId team_id;
    std::vector<PlayerId> playing_xi_ids;
    PlayerId captain_id;
    PlayerId wicketkeeper_id;
    std::vector<PlayerId> batting_order_ids;
    std::vector<PlayerId> bowling_priority_ids;
};

// ---------------- Ruleset ----------------
struct MatchPreset {
    std::int32_t overs_per_innings    = 20;
    std::int32_t balls_per_over       = 6;
    std::int32_t powerplay_overs      = 6;
    std::int32_t max_overs_per_bowler = 4;
    std::int32_t max_wickets          = 10;
};

struct SuperOverRules {
    std::int32_t overs_per_innings              = 1;
    std::int32_t balls_per_over                 = 6;
    std::int32_t max_wickets                    = 2;
    bool repeat_on_tie                          = true;
    bool lock_previous_bowler_on_repeat         = true;
    bool lock_dismissed_batters_on_repeat       = true;
};

struct XIRestrictions {
    std::int32_t xi_size              = 11;
    std::int32_t max_overseas_xi      = 4;
    std::int32_t min_wicketkeepers_xi = 1;
    std::int32_t min_bowling_options_xi = 5;
};

struct AuctionPreset {
    Credits starting_purse         = 100000000;
    std::int32_t min_squad         = 18;
    std::int32_t max_squad         = 25;
    std::int32_t max_overseas_squad = 8;
    std::int32_t max_retentions    = 4;
    std::vector<Credits> retention_slabs;
    std::int32_t max_rtm_cards     = 2;
    Credits lowest_base_price      = 200000;
};

struct IncrementTier {
    std::optional<Credits> below_amount; // nullopt = open-ended top tier
    Credits step = 50000;
};

struct Ruleset {
    RulesetId ruleset_id;
    std::string ruleset_version = "1.0.0";
    std::string mcc_edition     = "2026";
    std::int32_t ball_size      = 1; // MCC 2026: Size 1 / 2 / 3
    std::map<std::string, MatchPreset> match_presets;
    SuperOverRules super_over{};
    XIRestrictions xi_restrictions{};
    std::map<std::string, AuctionPreset> auction_presets;
    std::vector<IncrementTier> increment_tiers;
    std::map<std::string, Credits> base_price_bands;
};

// ---------------- Shared Event & History DTOs (used by later sprints) ----------------
struct WhyItHappenedRecord {
    std::string primary_cause_key;
    std::string timing_label;
    PitchZone pitch_zone = PitchZone::GoodLength;
    float ball_movement_deg = 0.0f;
    float batter_comfort_pct = 50.0f;
    float shot_risk_factor = 0.0f;
    float fielder_reflex_margin_ms = 0.0f;
    std::map<std::string, std::string> summary_tokens;
};

struct BallOutcomeEvent {
    std::int32_t innings_index = 0;
    std::int32_t over_number   = 0;
    std::int32_t ball_in_over  = 0;
    bool is_legal_delivery     = true;
    PlayerId striker_id;
    PlayerId non_striker_id;
    PlayerId bowler_id;
    PitchZone pitch_zone       = PitchZone::GoodLength;
    LineZone line_zone         = LineZone::OffStump;
    std::string delivery_type;
    BatIntent bat_intent       = BatIntent::Rotate;
    float contact_quality      = 0.0f;
    float timing_delta_ms      = 0.0f;
    std::int32_t runs_off_bat  = 0;
    ExtraType extra_type       = ExtraType::None;
    std::int32_t extra_runs    = 0;
    bool is_boundary_4         = false;
    bool is_boundary_6         = false;
    bool is_wicket             = false;
    DismissalType dismissal_type = DismissalType::None;
    PlayerId fielder_id;
    float shot_angle_deg       = 0.0f;
    float distance_m           = 0.0f;
    WhyItHappenedRecord why_card{};
    std::string localization_key;
};

struct BidEntry {
    TeamId team_id;
    Credits amount = 0;
    std::uint64_t timestamp_seq = 0;
    bool is_rtm = false;
};

struct AIExitReason {
    TeamId team_id;
    Credits max_valuation = 0;
    AIExitReasonCode reason_code = AIExitReasonCode::None;
    std::map<std::string, std::string> explanation_tokens;
};

struct AuctionLotRecord {
    std::int32_t lot_index = 0;
    std::string set_name;
    PlayerId player_id;
    Credits base_price = 0;
    AuctionLotStatus status = AuctionLotStatus::Pending;
    TeamId winning_team_id;
    Credits final_price = 0;
    std::vector<BidEntry> bid_history;
    std::vector<AIExitReason> ai_exit_reasons;
};

} // namespace cl::core
