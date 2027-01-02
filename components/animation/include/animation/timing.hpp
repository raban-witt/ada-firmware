#pragma once

#include <cstdint>

#include "animation/easing.hpp"
#include "animation/easing_cache.hpp"

namespace animation {

using Timestamp = std::int64_t;
using Duration = std::uint32_t;

namespace timing {
[[nodiscard]] constexpr std::uint64_t
Elapsed(Timestamp start, Timestamp now) noexcept {
  if (now <= start) {
    return 0;
  }

  return static_cast<std::uint64_t>(now) - static_cast<std::uint64_t>(start);
}

[[nodiscard]] constexpr bool
IsFinished(Timestamp start, Duration duration, Timestamp now) noexcept {
  return Elapsed(start, now) >= duration;
}

[[nodiscard]] constexpr Duration
Remaining(Timestamp start, Duration duration, Timestamp now) noexcept {
  const auto elapsed{Elapsed(start, now)};

  return elapsed >= duration ? 0 : duration - static_cast<Duration>(elapsed);
}

[[nodiscard]] constexpr float FactorAt(
  std::uint64_t elapsed,
  Duration duration,
  Easing easing,
  EasingCache& cache
) noexcept {
  if (elapsed >= duration) {
    return 1.0f;
  }

  if (elapsed == 0) {
    return 0.0f;
  }

  return cache.Evaluate(static_cast<Duration>(elapsed), duration, easing);
}
}  // namespace timing

}  // namespace animation
