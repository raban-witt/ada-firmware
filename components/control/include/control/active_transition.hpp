#pragma once

#include <cstdint>
#include <optional>

#include "animation/easing_cache.hpp"
#include "animation/interpolation.hpp"
#include "animation/timeline.hpp"
#include "control/value_source.hpp"

namespace control {

struct ActiveTransition {
  animation::Timeline timeline{};
  ValueSource from{};
  ValueSource to{};

  [[nodiscard]] constexpr std::optional<std::uint16_t> ValueAt(
    animation::Timestamp now,
    const SignalLookup auto& lookup,
    animation::EasingCache& cache
  ) const noexcept {
    if (timeline.IsFinished(now)) {
      return to.ValueAt(lookup, cache);
    }

    if (now <= timeline.start) {
      return from.ValueAt(lookup, cache);
    }

    const auto from_value{from.ValueAt(lookup, cache)};
    if (!from_value) {
      return std::nullopt;
    }

    const auto to_value{to.ValueAt(lookup, cache)};
    if (!to_value) {
      return std::nullopt;
    }

    return animation::Interpolate(
      *from_value,
      *to_value,
      timeline.FactorAt(now, cache)
    );
  }
};

}  // namespace control
