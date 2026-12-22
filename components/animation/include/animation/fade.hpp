#pragma once

#include <cstdint>

#include "animation/easing.hpp"
#include "animation/interpolation.hpp"

namespace animation {

using Timestamp = std::int64_t;
using Duration = std::uint32_t;

struct EasingCache {
  std::uint64_t elapsed{};
  Duration duration{};
  EasingFunction easing{};
  float factor{};
};

struct Fade {
  Timestamp start{};
  Duration duration{};

  std::uint16_t from{};
  std::uint16_t to{};

  EasingFunction easing{ResolveEasing(Easing::Linear)};

  [[nodiscard]] constexpr bool IsFinished(Timestamp now) const noexcept {
    return duration == 0 || (now >= start && Elapsed(now) >= duration);
  }

  [[nodiscard]] constexpr std::uint16_t ValueAt(Timestamp now) const noexcept {
    EasingCache cache{};

    return ValueAt(now, cache);
  }

  [[nodiscard]] constexpr std::uint16_t
  ValueAt(Timestamp now, EasingCache& cache) const noexcept {
    if (duration == 0) {
      return to;
    }

    if (now <= start) {
      return from;
    }

    const auto elapsed{Elapsed(now)};

    if (elapsed >= duration) {
      return to;
    }

    if (cache.elapsed != elapsed || cache.duration != duration ||
        cache.easing != easing) {
      const float progress{
        static_cast<float>(elapsed) / static_cast<float>(duration)
      };

      cache = EasingCache{
        .elapsed = elapsed,
        .duration = duration,
        .easing = easing,
        .factor = easing(progress),
      };
    }

    return Interpolate(from, to, cache.factor);
  }

 private:
  [[nodiscard]] constexpr std::uint64_t Elapsed(Timestamp now) const noexcept {
    return static_cast<std::uint64_t>(now) - static_cast<std::uint64_t>(start);
  }
};

}  // namespace animation
