#pragma once

#include <cstdint>

#include "control/bitmask.hpp"  // IWYU pragma: export

namespace light {

enum class Parameter : std::uint8_t {
  None = 0,
  Red = 1u << 0,
  Green = 1u << 1,
  Blue = 1u << 2,
  White = 1u << 3,
  Temperature = 1u << 4,
  Brightness = 1u << 5,
  Rgb = Red | Green | Blue,
  Rgbw = Rgb | White,
  All = Rgbw | Temperature | Brightness,
};

using control::Contains;
using control::IndexOf;
using control::IsValidMask;

}  // namespace light
