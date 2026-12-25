#pragma once

#include <algorithm>
#include <array>
#include <cstdint>

#include "light/state.hpp"

namespace light_pwm {

inline constexpr std::uint32_t kDutyResolution{14};
inline constexpr std::uint32_t kMaxDuty{(1u << kDutyResolution) - 1u};

namespace detail {

struct WhiteDuties {
  std::uint32_t warm;
  std::uint32_t cold;
};

[[nodiscard]] constexpr std::uint32_t
Duty(light::Intensity value, light::Intensity brightness) noexcept {
  constexpr std::uint32_t kMax{light::kMaxIntensity};

  const auto scaled{(std::uint32_t{value} * brightness + kMax / 2) / kMax};

  return (scaled * kMaxDuty + kMax / 2) / kMax;
}

[[nodiscard]] constexpr WhiteDuties
SplitWhiteDuty(std::uint32_t white_duty, light::Kelvin temperature) noexcept {
  constexpr std::uint32_t kWarmWhite{3000};
  constexpr std::uint32_t kColdWhite{6500};
  constexpr auto kRange{kColdWhite - kWarmWhite};

  const auto kelvin{
    std::clamp<std::uint32_t>(temperature, kWarmWhite, kColdWhite)
  };

  const auto cold{(white_duty * (kelvin - kWarmWhite) + kRange / 2) / kRange};

  return {
    .warm = white_duty - cold,
    .cold = cold,
  };
}

}  // namespace detail

[[nodiscard]] constexpr std::array<std::uint32_t, 4> RgbwDuties(
  const light::State& state
) noexcept {
  return {
    detail::Duty(state.red, state.brightness),
    detail::Duty(state.green, state.brightness),
    detail::Duty(state.blue, state.brightness),
    detail::Duty(state.white, state.brightness),
  };
}

[[nodiscard]] constexpr std::array<std::uint32_t, 5> RgbCctDuties(
  const light::State& state
) noexcept {
  const auto rgbw{RgbwDuties(state)};
  const auto [warm, cold]{detail::SplitWhiteDuty(rgbw[3], state.temperature)};

  return {rgbw[0], rgbw[1], rgbw[2], warm, cold};
}

}  // namespace light_pwm
