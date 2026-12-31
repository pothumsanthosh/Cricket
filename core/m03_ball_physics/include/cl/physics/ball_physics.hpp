#pragma once

#include "cl/core/enums.hpp"
#include "cl/core/models.hpp"
#include "cl/core/seeded_rng.hpp"
#include "cl/core/types.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace cl::physics {

// Canonical physics cause keys emitted inside WhyItHappenedRecord (CL-03).
// Kept inside m03 so m01_core_types and en_keys.json remain unchanged until Sprint 1.8.
namespace loc {
inline constexpr const char* kWhyCleanMiddle     = "WHY_CLEAN_MIDDLE";
inline constexpr const char* kWhySolidDefense    = "WHY_SOLID_DEFENSE";
inline constexpr const char* kWhyRotatedGap      = "WHY_ROTATED_GAP";
inline constexpr const char* kWhyBeatenSwing     = "WHY_BEATEN_SWING";
inline constexpr const char* kWhyBeatenSeam      = "WHY_BEATEN_SEAM";
inline constexpr const char* kWhyBeatenTurn      = "WHY_BEATEN_TURN";
inline constexpr const char* kWhyBeatenBounce    = "WHY_BEATEN_BOUNCE";
inline constexpr const char* kWhyMistimedAttack  = "WHY_MISTIMED_ATTACK";
inline constexpr const char* kWhyEdgedMovement   = "WHY_EDGED_MOVEMENT";
inline constexpr const char* kWhyExtraWideLine   = "WHY_EXTRA_WIDE_LINE";
inline constexpr const char* kWhyExtraNoBall     = "WHY_EXTRA_NO_BALL";
inline constexpr const char* kWhyRunOutRisk      = "WHY_RUN_OUT_RISK";
inline constexpr const char* kWhyStumpedReach    = "WHY_STUMPED_REACH";
inline constexpr const char* kWhyBoundaryClear   = "WHY_BOUNDARY_CLEAR";
inline constexpr const char* kWhySharpCatch      = "WHY_SHARP_CATCH";
inline constexpr const char* kWhySafeDot         = "WHY_SAFE_DOT";
} // namespace loc

enum class DeliveryVariation : std::uint8_t {
    Stock,
    InSwing,
    OutSwing,
    Seam,
    SlowerCutter,
    Yorker,
    Bouncer,
    OffBreak,
    TopSpin,
    GooglyArmBall
};

std::string_view to_string(DeliveryVariation v) noexcept;

// Progressive wear state for one of the four canonical PitchZone bands.
struct PitchZoneWear {
    float wear_01               = 0.0f; // [0..1] surface scuffing / footmarks
    float rough_01              = 0.0f; // [0..1] lateral grip / spin assistance
    float crack_01              = 0.0f; // [0..1] uneven bounce risk
    std::int32_t deliveries_pitched = 0;
};

struct PitchConditionState {
    cl::core::PitchProfile profile = cl::core::PitchProfile::Balanced;
    float hardness                 = 0.55f; // [0..1]
    float grass_cover              = 0.35f; // [0..1]
    float moisture                 = 0.25f; // [0..1]
    std::int32_t ball_age_balls    = 0;     // Deliveries bowled with current ball
    std::int32_t ball_size         = 1;     // MCC 2026: 1 (Men), 2 (Women), 3 (Junior)
    cl::core::BoundaryDimensions boundary_m{};
    std::array<PitchZoneWear, 4> zones{};   // Indexed by static_cast<std::size_t>(PitchZone)
};

// Coordinate convention (meters):
//   x_m: 0.0 (bowler release crease) -> 20.12 (batter popping crease)
//   y_m: 0.0 (middle stump), + off-side (RHB), - leg-side (RHB)
//   z_m: height above ground (>= 0.0)
struct TrajectorySample {
    double t_sec = 0.0;
    double x_m   = 0.0;
    double y_m   = 0.0;
    double z_m   = 0.0;
};

struct FieldContext {
    bool is_powerplay            = false;
    float boundary_protection_01 = 0.50f; // [0..1] higher = more boundary riders
};

struct DeliveryInput {
    cl::core::PlayerRatings bowler_ratings{};
    cl::core::BowlingStyle bowling_style = cl::core::BowlingStyle::Fast;
    cl::core::PlayerDynamicState bowler_state{};
    cl::core::PitchZone target_pitch_zone = cl::core::PitchZone::GoodLength;
    cl::core::LineZone target_line_zone   = cl::core::LineZone::OffStump;
    DeliveryVariation variation           = DeliveryVariation::Stock;
    double effort_level                   = 0.85; // [0.4..1.0]
};

struct BatterActionInput {
    cl::core::PlayerRatings batter_ratings{};
    cl::core::BattingHand batting_hand = cl::core::BattingHand::RHB;
    cl::core::PlayerDynamicState batter_state{};
    cl::core::BatIntent intent            = cl::core::BatIntent::Rotate;
    std::int32_t balls_faced_this_innings = 0; // Settling-in curve hook (CL-06)
    double preferred_shot_angle_deg       = -1.0; // <0 = automatic shot selection
};

enum class ContactEdgeType : std::uint8_t {
    None,
    Thick,
    Thin,
    Inside,
    TopEdge
};

struct DeliveryPhysicsResult {
    bool is_valid_input = false;
    std::string error_key;
    std::string error_message;

    // Flight & movement telemetry
    cl::core::PitchZone actual_pitch_zone = cl::core::PitchZone::GoodLength;
    cl::core::LineZone actual_line_zone   = cl::core::LineZone::OffStump;
    double release_speed_kph = 0.0;
    double impact_speed_kph  = 0.0;
    double swing_deg         = 0.0;
    double seam_deg          = 0.0;
    double spin_turn_deg     = 0.0;
    double bounce_height_m   = 0.0;
    double dt_used_sec       = 1.0 / 120.0;
    std::int32_t sim_steps   = 0;

    // Contact & shot telemetry
    double contact_quality     = 0.0; // [0..100]
    double timing_delta_ms     = 0.0; // Negative = early, Positive = late
    double shot_angle_deg      = 0.0; // [0..360)
    double distance_m          = 0.0;
    double boundary_at_angle_m = 68.0;
    bool crossed_boundary      = false;
    bool is_in_air             = false;
    ContactEdgeType edge_type  = ContactEdgeType::None;

    // Raw candidate outcomes ("physics proposes; rules dispose")
    cl::core::ExtraType candidate_extra         = cl::core::ExtraType::None;
    std::int32_t candidate_runs_off_bat         = 0;
    std::int32_t candidate_extra_runs           = 0;
    std::int32_t candidate_overthrow_runs       = 0;
    bool candidate_is_misfield                  = false;
    bool candidate_is_boundary_4                = false;
    bool candidate_is_boundary_6                = false;
    cl::core::DismissalType candidate_dismissal = cl::core::DismissalType::None;
    bool candidate_batters_crossed              = false;

    // Compact trajectory points for 2D radar / future 3D interpolation (<= 24 samples)
    std::vector<TrajectorySample> trajectory_samples;

    // Physically derived explanation record (CL-03) — never fabricated post-hoc
    cl::core::WhyItHappenedRecord why_card{};
};

// Pure, stateless, fixed-timestep-ready 2D Lite ball/pitch/contact physics kernel (Layer A — M3).
// Independent of m02_rules_engine; links only cl::m01_core_types.
class BallPhysicsKernel {
public:
    static constexpr double kDefaultFixedDtSec = 1.0 / 120.0;
    static constexpr double kPitchLengthM      = 20.12;
    static constexpr std::size_t kMaxSamples   = 24;

    static PitchConditionState make_initial_pitch_state(
        cl::core::PitchProfile profile,
        cl::core::BoundaryDimensions boundary_m = {},
        std::int32_t ball_size = 1);

    // Advances wear ONLY for the targeted PitchZone and increments ball_age_balls.
    static void update_pitch_wear(PitchConditionState& state,
                                  cl::core::PitchZone zone,
                                  DeliveryVariation variation) noexcept;

    // Computes directional boundary distance interpolated from straight_m and square_m.
    static double boundary_distance_for_angle(const cl::core::BoundaryDimensions& b,
                                              double shot_angle_deg) noexcept;

    static DeliveryPhysicsResult step_delivery_fixed(
        const DeliveryInput& delivery,
        const BatterActionInput& batter,
        const PitchConditionState& pitch_state,
        const FieldContext& field,
        cl::core::SeededRng& rng,
        double dt_sec = kDefaultFixedDtSec);
};

} // namespace cl::physics
