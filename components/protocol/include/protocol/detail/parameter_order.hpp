#pragma once

#include <array>
#include <bit>
#include <utility>

#include "control/bitmask.hpp"
#include "light/parameter.hpp"

namespace protocol::detail {

// Wire order is independent of the engine's internal storage.
inline constexpr std::array kParameterOrder{
  light::Parameter::Red,
  light::Parameter::Green,
  light::Parameter::Blue,
  light::Parameter::White,
  light::Parameter::Temperature,
  light::Parameter::Brightness,
};

static_assert([]() consteval {
  light::Parameter mask{light::Parameter::None};

  for (const auto parameter : kParameterOrder) {
    if (!control::IsValidMask(parameter) ||
        !std::has_single_bit(std::to_underlying(parameter)) ||
        control::Contains(mask, parameter)) {
      return false;
    }

    mask = mask | parameter;
  }

  return mask == light::Parameter::All;
}());

}  // namespace protocol::detail
