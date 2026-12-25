#pragma once

#include <esp_timer.h>
#include <sdkconfig.h>

#include "athom/output.hpp"
#include "athom/pins.hpp"
#include "athom/sequence.hpp"
#include "light_pwm.hpp"

#if !CONFIG_IDF_TARGET_ESP32C3
#error "The Athom LB10-12W receiver requires ESP32-C3"
#endif

namespace board {

using ReceiverProfile = athom::ReferenceProfile;
inline constexpr auto kLightPins{athom::kLightPins};

class LightDriver {
  using Driver = light_pwm::Driver<kLightPins, ReceiverProfile>;

 public:
  LightDriver() = delete;

  [[nodiscard]] static esp_err_t Init() noexcept {
    sequence_ = {};
    return Driver::Init();
  }

  [[nodiscard]] static esp_err_t Write(const light::State& state) noexcept {
    return Driver::WriteOrdered(state, sequence_, WaitForPwm);
  }

 private:
  static void WaitForPwm() noexcept {
    // Only the output task waits. FreeRTOS ticks are too coarse here.
    const auto deadline{esp_timer_get_time() + athom::kSettleUs};
    while (esp_timer_get_time() < deadline) {
    }
  }

  inline static athom::Sequence sequence_{};
};

}  // namespace board
