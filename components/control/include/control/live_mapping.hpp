#pragma once

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <limits>

#include "animation/easing.hpp"
#include "animation/easing_cache.hpp"
#include "animation/interpolation.hpp"

namespace control {

using SignalId = std::uint8_t;
using SignalValue = std::uint16_t;

inline constexpr SignalValue kMaxSignalValue{
  std::numeric_limits<SignalValue>::max()
};

struct LiveMapping {
  SignalId signal_id{};
  SignalValue input_min{};
  SignalValue input_max{kMaxSignalValue};
  std::uint16_t from{};
  std::uint16_t to{};
  animation::Easing easing{animation::Easing::Linear};

  constexpr bool operator==(const LiveMapping&) const = default;

  [[nodiscard]] constexpr bool IsValid() const noexcept {
    return input_min < input_max && animation::IsValidEasing(easing);
  }

  [[nodiscard]] constexpr std::uint16_t ValueAt(
    SignalValue input
  ) const noexcept {
    animation::EasingCache cache{};
    return ValueAt(input, cache);
  }

  [[nodiscard]] constexpr std::uint16_t
  ValueAt(SignalValue input, animation::EasingCache& cache) const noexcept {
    assert(IsValid());
    const SignalValue value{std::clamp(input, input_min, input_max)};
    const auto factor{cache.Evaluate(
      value - input_min,
      input_max - input_min,
      animation::ResolveEasing(easing)
    )};
    return animation::Interpolate(from, to, factor);
  }
};

}  // namespace control
