#pragma once

#include "light/parameter.hpp"

#include <cassert>
#include <cstdint>

namespace light {

using Intensity = std::uint16_t;
using Kelvin = std::uint16_t;

inline constexpr Intensity kMaxIntensity{65535};

struct State {
  Intensity red{};
  Intensity green{};
  Intensity blue{};
  Intensity white{};
  Kelvin temperature{3000};
  Intensity brightness{kMaxIntensity};

  constexpr void Apply(Parameter mask, const State &target) noexcept {
    assert(IsValidMask(mask));

    if (Contains(mask, Parameter::Red)) {
      red = target.red;
    }

    if (Contains(mask, Parameter::Green)) {
      green = target.green;
    }

    if (Contains(mask, Parameter::Blue)) {
      blue = target.blue;
    }

    if (Contains(mask, Parameter::White)) {
      white = target.white;
    }

    if (Contains(mask, Parameter::Temperature)) {
      temperature = target.temperature;
    }

    if (Contains(mask, Parameter::Brightness)) {
      brightness = target.brightness;
    }
  }

  constexpr bool operator==(const State &) const = default;
};

} // namespace light
