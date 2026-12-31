#pragma once

#include "cl/core/types.hpp"

#include <array>
#include <cstdint>

namespace cl::core {

// Cross-platform deterministic PRNG (SplitMix64 seeding + xoshiro256** engine).
// Produces identical sequences on Windows x64, Android ARM64, and Linux servers
// (avoids std::mt19937/distribution implementation variance across standard libraries).
class SeededRng {
public:
    using State = std::array<std::uint64_t, 4>;

    explicit SeededRng(Seed seed = 0xC121C7E71E6E4D5ULL) noexcept;

    void reseed(Seed seed) noexcept;

    std::uint64_t next_u64() noexcept;

    // Uniform double in [0.0, 1.0) using top 53 bits for full IEEE-754 mantissa precision
    double next_double() noexcept;

    // Inclusive uniform integer in [min_val, max_val] (swaps if inverted? no, asserts/guards cleanly)
    std::int64_t uniform_int(std::int64_t min_val, std::int64_t max_val) noexcept;

    // Returns true with probability p clamped to [0.0, 1.0]
    bool chance(double probability) noexcept;

    Seed initial_seed() const noexcept { return initial_seed_; }
    State state() const noexcept { return state_; }
    void set_state(const State& s) noexcept { state_ = s; }

private:
    Seed initial_seed_ = 0;
    State state_{};
};

} // namespace cl::core
