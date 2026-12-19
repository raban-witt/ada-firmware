#pragma once

#include <cstdint>
#include <utility>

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

[[nodiscard]] constexpr Parameter operator|(Parameter a, Parameter b) noexcept {
  return static_cast<Parameter>(std::to_underlying(a) | std::to_underlying(b));
}

[[nodiscard]] constexpr Parameter operator&(Parameter a, Parameter b) noexcept {
  return static_cast<Parameter>(std::to_underlying(a) & std::to_underlying(b));
}

[[nodiscard]] constexpr bool Contains(Parameter mask,
                                      Parameter parameters) noexcept {
  return (mask & parameters) == parameters;
}

[[nodiscard]] constexpr bool IsValidMask(Parameter mask) noexcept {
  return mask != Parameter::None && Contains(Parameter::All, mask);
}

static_assert((Parameter::Rgb | Parameter::White) == Parameter::Rgbw);
static_assert(Contains(Parameter::All, Parameter::Rgbw));
static_assert(!Contains(Parameter::Rgb, Parameter::Rgbw));

} // namespace light
