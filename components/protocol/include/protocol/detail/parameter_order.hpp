#pragma once

#include <array>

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

}  // namespace protocol::detail
