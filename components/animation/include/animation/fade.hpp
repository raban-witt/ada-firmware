#pragma once

#include <cstdint>

#include "animation/easing_cache.hpp"
#include "animation/interpolation.hpp"
#include "animation/timing.hpp"

namespace animation {

struct Fade {
  Timing timing{};
  std::uint16_t from{};
  std::uint16_t to{};

  [[nodiscard]] constexpr std::uint16_t ValueAt(Timestamp now) const noexcept {
    EasingCache cache{};

    return ValueAt(now, cache);
  }

  [[nodiscard]] constexpr std::uint16_t
  ValueAt(Timestamp now, EasingCache& cache) const noexcept {
    if (timing.IsFinished(now)) {
      return to;
    }
    return Interpolate(from, to, timing.FactorAt(now, cache));
  }
};

}  // namespace animation
