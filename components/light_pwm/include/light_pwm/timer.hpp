#pragma once

#include <cstdint>

namespace light_pwm {

inline constexpr std::uint32_t kPwmClockHz{80'000'000};

template <std::uint32_t Bits>
struct Timer {
  static_assert(Bits >= 1 && Bits <= 14);

  static constexpr auto kDutyResolution{Bits};
  static constexpr auto kPeriodTicks{1u << Bits};
  static constexpr auto kMaxDuty{kPeriodTicks - 1u};
  static constexpr auto kFrequencyHz{kPwmClockHz / kPeriodTicks};
};

}  // namespace light_pwm
