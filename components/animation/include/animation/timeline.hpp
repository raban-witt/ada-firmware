#pragma once

#include <cstdint>

#include "animation/easing.hpp"
#include "animation/easing_cache.hpp"

namespace animation {

using Timestamp = std::int64_t;
using Duration = std::uint32_t;

struct Timeline {
  Timestamp start{};
  Duration duration{};

  EasingFunction easing{ResolveEasing(Easing::Linear)};

  [[nodiscard]] constexpr bool IsFinished(Timestamp now) const noexcept {
    return Elapsed(now) >= duration;
  }

  [[nodiscard]] constexpr Duration Remaining(Timestamp now) const noexcept {
    const auto elapsed{Elapsed(now)};
    return elapsed >= duration ? 0 : duration - static_cast<Duration>(elapsed);
  }

  [[nodiscard]] constexpr float
  FactorAt(Timestamp now, EasingCache& cache) const noexcept {
    const auto elapsed{Elapsed(now)};

    if (elapsed >= duration) {
      return 1.0f;
    }

    if (elapsed == 0) {
      return 0.0f;
    }

    return cache.Evaluate(static_cast<Duration>(elapsed), duration, easing);
  }

 private:
  [[nodiscard]] constexpr std::uint64_t Elapsed(Timestamp now) const noexcept {
    if (now <= start) {
      return 0;
    }
    return static_cast<std::uint64_t>(now) - static_cast<std::uint64_t>(start);
  }
};

}  // namespace animation
