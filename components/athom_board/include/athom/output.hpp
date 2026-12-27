#pragma once

#include <array>
#include <cstdint>

#include "light/state.hpp"
#include "light_pwm/scaled_duty.hpp"
#include "light_pwm/timer.hpp"

namespace athom {

// Physical order matches light_pwm::RgbCctPins.
using Duties = std::array<std::uint32_t, 5>;
using PwmTimer = light_pwm::Timer<13>;

inline constexpr auto kMaxDuty{PwmTimer::kMaxDuty};
inline constexpr auto kMaxWhiteDuty{kMaxDuty * 95 / 100};

// The probe uses the same timer but permits only a single short pulse.
struct PulseProfile {
  using PwmTimer = athom::PwmTimer;
  static constexpr auto kDutyLimit{PwmTimer::kPeriodTicks / 256u};

  [[nodiscard]] static constexpr Duties Apply(
    const light::State& state
  ) noexcept {
    const auto duties{light_pwm::ScaledRgbCctDuties<kMaxDuty, kMaxDuty>(state)};
    bool active{};
    for (const auto duty : duties) {
      if (duty == 0) {
        continue;
      }
      if (active || duty > kDutyLimit) {
        return {};
      }
      active = true;
    }
    return duties;
  }
};

namespace detail {

// Keep this mapping independent of the RGB/white interlock. A measured
// policy will need to see all five requested duties before limiting them.
[[nodiscard]] constexpr Duties RequestedDuties(
  const light::State& state
) noexcept {
  return light_pwm::ScaledRgbCctDuties<kMaxDuty, kMaxWhiteDuty>(state);
}

}  // namespace detail

// Athom 12W ESPHome output limits. ADA has no explicit color mode, so
// ambiguous requests fail dark, even if a small component would round away.
struct ReferenceProfile {
  using PwmTimer = athom::PwmTimer;

  [[nodiscard]] static constexpr Duties Apply(
    const light::State& state
  ) noexcept {
    const bool rgb{state.red != 0 || state.green != 0 || state.blue != 0};
    if (rgb && state.white != 0) {
      return {};
    }
    return detail::RequestedDuties(state);
  }
};

}  // namespace athom
