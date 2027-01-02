#pragma once

#include "cl/core/seeded_rng.hpp"
#include "cl/match/match_types.hpp"

#include <set>
#include <vector>

namespace cl::match {

// Read-only tactical decision contract (zero peeking into mutable engine state).
// Future m07_ai_decision_core match AI can implement this interface downward without cycles.
class ITacticalController {
public:
    virtual ~ITacticalController() = default;

    virtual TossDecision choose_toss_decision(const MatchPublicSnapshot& snapshot,
                                              cl::core::SeededRng& rng) const = 0;

    virtual cl::core::PlayerId choose_next_bowler(const MatchPublicSnapshot& snapshot,
                                                  cl::core::SeededRng& rng) const = 0;

    virtual CaptainDeliveryCommand choose_delivery_command(const MatchPublicSnapshot& snapshot,
                                                           cl::core::SeededRng& rng) const = 0;

    virtual cl::rules::SuperOverNomination nominate_super_over(
        const std::vector<cl::core::Player>& xi_players,
        const cl::core::SuperOverRules& rules,
        const std::set<cl::core::PlayerId>& prior_bowler_ids,
        const std::set<cl::core::PlayerId>& dismissed_batter_ids,
        cl::core::SeededRng& rng) const = 0;
};

// Built-in deterministic, explainable, role- and situation-aware baseline controller.
class DefaultTacticalController final : public ITacticalController {
public:
    TossDecision choose_toss_decision(const MatchPublicSnapshot& snapshot,
                                      cl::core::SeededRng& rng) const override;

    cl::core::PlayerId choose_next_bowler(const MatchPublicSnapshot& snapshot,
                                          cl::core::SeededRng& rng) const override;

    CaptainDeliveryCommand choose_delivery_command(const MatchPublicSnapshot& snapshot,
                                                   cl::core::SeededRng& rng) const override;

    cl::rules::SuperOverNomination nominate_super_over(
        const std::vector<cl::core::Player>& xi_players,
        const cl::core::SuperOverRules& rules,
        const std::set<cl::core::PlayerId>& prior_bowler_ids,
        const std::set<cl::core::PlayerId>& dismissed_batter_ids,
        cl::core::SeededRng& rng) const override;
};

} // namespace cl::match
