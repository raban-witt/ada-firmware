#pragma once

#include <cstdint>
#include <limits>

namespace light {

using Intensity = std::uint16_t;
using Kelvin = std::uint16_t;

inline constexpr Intensity kMaxIntensity{std::numeric_limits<Intensity>::max()};

struct State {
  Intensity red{};
  Intensity green{};
  Intensity blue{};
  Intensity white{};
  Kelvin temperature{3000};
  Intensity brightness{kMaxIntensity};

  constexpr bool operator==(const State &) const = default;
};

} // namespace light
