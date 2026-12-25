#pragma once

#include <array>
#include <cstdint>

#include "light_pwm/duty.hpp"

namespace light_pwm {

// Scale the combined white level before splitting it. Rescaling two
// rounded white channels can make one decrease during a rising fade.
template <std::uint32_t MaxRgb, std::uint32_t MaxWhite>
[[nodiscard]] constexpr std::array<std::uint32_t, 5>
ScaledRgbCctDuties(const light::State& state) noexcept {
  static_assert(MaxWhite <= MaxRgb && MaxRgb <= light::kMaxIntensity);
  const auto scale{[&state](light::Intensity value, std::uint32_t limit) {
    constexpr std::uint32_t kMax{light::kMaxIntensity};
    const auto product{std::uint32_t{value} * state.brightness};
    const auto level{(product + kMax / 2) / kMax};
    return (level * limit + kMax / 2) / kMax;
  }};
  const auto [warm, cold]{
    detail::SplitWhiteDuty(scale(state.white, MaxWhite), state.temperature)
  };
  return {
    scale(state.red, MaxRgb),
    scale(state.green, MaxRgb),
    scale(state.blue, MaxRgb),
    warm,
    cold,
  };
}

}  // namespace light_pwm
