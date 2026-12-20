#pragma once

#include "animation/easing.hpp"
#include "animation/interpolation.hpp"

#include <cstdint>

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

    const float progress{static_cast<float>(elapsed) /
                         static_cast<float>(duration)};

    return Interpolate(from, to, easing(progress));
  }

private:
  [[nodiscard]] constexpr std::uint64_t Elapsed(Timestamp now) const noexcept {
    return static_cast<std::uint64_t>(now) - static_cast<std::uint64_t>(start);
  }
};

} // namespace animation
