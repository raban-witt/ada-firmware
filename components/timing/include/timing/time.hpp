#pragma once

#include <chrono>
#include <cstdint>
#include <ratio>

namespace timing {

using Clock = std::chrono::steady_clock;
using Duration = std::chrono::duration<std::int64_t, std::micro>;
using LocalTime = std::chrono::time_point<Clock, Duration>;

// Compare timestamps only within the same device and boot.
// Do not assume a shared epoch with esp_timer_get_time().
[[nodiscard]] inline LocalTime Now() noexcept {
  return std::chrono::time_point_cast<Duration>(Clock::now());
}

}  // namespace timing
