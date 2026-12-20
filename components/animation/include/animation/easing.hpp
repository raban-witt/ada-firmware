#pragma once

#include "animation/detail/easing_functions.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <utility>

namespace animation {

using EasingFunction = float (*)(float) noexcept;

enum class Easing : std::uint8_t {
  Linear = 0x00,

  QuadIn = 0x01,
  QuadOut = 0x02,
  QuadInOut = 0x03,

  CubicIn = 0x04,
  CubicOut = 0x05,
  CubicInOut = 0x06,

  QuartIn = 0x07,
  QuartOut = 0x08,
  QuartInOut = 0x09,

  QuintIn = 0x0A,
  QuintOut = 0x0B,
  QuintInOut = 0x0C,

  SineIn = 0x0D,
  SineOut = 0x0E,
  SineInOut = 0x0F,

  ExpoIn = 0x10,
  ExpoOut = 0x11,
  ExpoInOut = 0x12,

  CircIn = 0x13,
  CircOut = 0x14,
  CircInOut = 0x15,

  BounceIn = 0x16,
  BounceOut = 0x17,
  BounceInOut = 0x18,

  BackIn = 0x19,
  BackOut = 0x1A,
  BackInOut = 0x1B,

  ElasticIn = 0x1C,
  ElasticOut = 0x1D,
  ElasticInOut = 0x1E,

  Steps1 = 0x1F,
  Steps2 = 0x20,
  Steps4 = 0x21,
  Steps8 = 0x22,
  Steps16 = 0x23,

  Count,
};

namespace detail {

inline constexpr std::array kEasingFunctions{
    Linear,

    PowerIn<2>,  PowerOut<2>,  PowerInOut<2>,

    PowerIn<3>,  PowerOut<3>,  PowerInOut<3>,

    PowerIn<4>,  PowerOut<4>,  PowerInOut<4>,

    PowerIn<5>,  PowerOut<5>,  PowerInOut<5>,

    SineIn,      SineOut,      SineInOut,

    ExpoIn,      ExpoOut,      ExpoInOut,

    CircIn,      CircOut,      CircInOut,

    BounceIn,    BounceOut,    BounceInOut,

    BackIn<>,    BackOut<>,    BackInOut<>,

    ElasticIn<>, ElasticOut<>, ElasticInOut<>,

    Steps<1>,    Steps<2>,     Steps<4>,       Steps<8>, Steps<16>,
};

static_assert(kEasingFunctions.size() == std::to_underlying(Easing::Count));

} // namespace detail

[[nodiscard]] constexpr bool IsValidEasing(Easing easing) noexcept {
  return easing < Easing::Count;
}

[[nodiscard]] constexpr EasingFunction ResolveEasing(Easing easing) noexcept {
  assert(IsValidEasing(easing));

  return detail::kEasingFunctions[std::to_underlying(easing)];
}

} // namespace animation
