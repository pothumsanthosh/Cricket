#include "cl/core/seeded_rng.hpp"

#include <algorithm>
#include <bit>
#include <limits>

namespace cl::core {

namespace {

constexpr std::uint64_t splitmix64_step(std::uint64_t& x) noexcept {
    x += 0x9E3779B97F4A7C15ULL;
    std::uint64_t z = x;
    z = (z ^ (z >> 30U)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27U)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31U);
}

} // namespace

SeededRng::SeededRng(Seed seed) noexcept {
    reseed(seed);
}

void SeededRng::reseed(Seed seed) noexcept {
    initial_seed_ = seed;
    std::uint64_t sm = seed;
    state_[0] = splitmix64_step(sm);
    state_[1] = splitmix64_step(sm);
    state_[2] = splitmix64_step(sm);
    state_[3] = splitmix64_step(sm);
    if (state_[0] == 0 && state_[1] == 0 && state_[2] == 0 && state_[3] == 0) {
        state_[0] = 0x9E3779B97F4A7C15ULL;
    }
}

std::uint64_t SeededRng::next_u64() noexcept {
    // xoshiro256** (Blackman & Vigna, public domain algorithm)
    const std::uint64_t result = std::rotl(state_[1] * 5ULL, 7) * 9ULL;
    const std::uint64_t t = state_[1] << 17U;

    state_[2] ^= state_[0];
    state_[3] ^= state_[1];
    state_[1] ^= state_[2];
    state_[0] ^= state_[3];

    state_[2] ^= t;
    state_[3] = std::rotl(state_[3], 45);

    return result;
}

double SeededRng::next_double() noexcept {
    // 53 bits of uniform precision scaled by 2^-53
    constexpr double kInvTwoPow53 = 1.0 / 9007199254740992.0;
    return static_cast<double>(next_u64() >> 11U) * kInvTwoPow53;
}

std::int64_t SeededRng::uniform_int(std::int64_t min_val, std::int64_t max_val) noexcept {
    if (min_val >= max_val) {
        return min_val;
    }
    const std::uint64_t span =
        static_cast<std::uint64_t>(max_val - min_val) + 1ULL;
    if (span == 0ULL) {
        // Full 64-bit range
        return static_cast<std::int64_t>(next_u64());
    }
    // Rejection sampling (Lemire-style unbiased bound) to eliminate modulo bias
    const std::uint64_t limit =
        std::numeric_limits<std::uint64_t>::max() -
        (std::numeric_limits<std::uint64_t>::max() % span);
    std::uint64_t r = 0;
    do {
        r = next_u64();
    } while (r >= limit);
    return min_val + static_cast<std::int64_t>(r % span);
}

bool SeededRng::chance(double probability) noexcept {
    const double clamped = std::clamp(probability, 0.0, 1.0);
    if (clamped <= 0.0) return false;
    if (clamped >= 1.0) return true;
    return next_double() < clamped;
}

} // namespace cl::core
