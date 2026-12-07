#pragma once

#include <cstdint>

namespace h3d {

/// Deterministic PCG32 pseudo-random number generator (no global state or clock reads).
class Prng {
  public:
    explicit constexpr Prng(std::uint64_t seed = 0x853c49e6748fea9bULL,
                            std::uint64_t seq = 0xda3e39cb94b95bdbULL)
        : state_(0ULL), inc_((seq << 1U) | 1ULL) {
        next_u32();
        state_ += seed;
        next_u32();
    }

    constexpr std::uint32_t next_u32() {
        const std::uint64_t oldstate = state_;
        state_ = oldstate * 6364136223846793005ULL + inc_;
        const auto xorshifted = static_cast<std::uint32_t>(((oldstate >> 18U) ^ oldstate) >> 27U);
        const auto rot = static_cast<std::uint32_t>(oldstate >> 59U);
        return (xorshifted >> rot) | (xorshifted << ((0U - rot) & 31U));
    }

    /// Returns a uniform float in [0.0f, 1.0f).
    constexpr float next_float() {
        return static_cast<float>(next_u32() >> 8U) * (1.0f / 16777216.0f);
    }

    /// Returns a uniform float in [min_val, max_val).
    constexpr float range_float(float min_val, float max_val) {
        return min_val + (max_val - min_val) * next_float();
    }

  private:
    std::uint64_t state_;
    std::uint64_t inc_;
};

} // namespace h3d
