#pragma once

#include <cstdint>

#include "animation/easing.hpp"
#include "animation/easing_cache.hpp"
#include "animation/interpolation.hpp"

namespace animation {

using Timestamp = std::int64_t;
using Duration = std::uint32_t;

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

    const auto factor{
      cache.Evaluate(static_cast<std::uint32_t>(elapsed), duration, easing)
    };

    return Interpolate(from, to, factor);
  }

 private:
  [[nodiscard]] constexpr std::uint64_t Elapsed(Timestamp now) const noexcept {
    return static_cast<std::uint64_t>(now) - static_cast<std::uint64_t>(start);
  }
};

}  // namespace animation
