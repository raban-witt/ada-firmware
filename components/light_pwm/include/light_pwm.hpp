#pragma once

#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>

#include <driver/ledc.h>
#include <esp_err.h>
#include <hal/gpio_types.h>

#include "light/state.hpp"
#include "light_pwm/duty.hpp"
#include "light_pwm/timer.hpp"

namespace light_pwm {

namespace detail {
inline constexpr std::array kChannels{
  LEDC_CHANNEL_0,
  LEDC_CHANNEL_1,
  LEDC_CHANNEL_2,
  LEDC_CHANNEL_3,
  LEDC_CHANNEL_4,
};

}  // namespace detail

struct RgbwPins {
  gpio_num_t red;
  gpio_num_t green;
  gpio_num_t blue;
  gpio_num_t white;
};

struct RgbCctPins {
  gpio_num_t red;
  gpio_num_t green;
  gpio_num_t blue;
  gpio_num_t warm_white;
  gpio_num_t cold_white;
};

template <typename T>
concept Pins = std::same_as<T, RgbwPins> || std::same_as<T, RgbCctPins>;

template <Pins auto pins>
struct DefaultProfile {
  using PwmTimer = Timer<kDutyResolution>;

  [[nodiscard]] static constexpr auto Apply(const light::State& state) noexcept {
    if constexpr (std::same_as<decltype(pins), RgbCctPins>) {
      return RgbCctDuties(state);
    } else {
      return RgbwDuties(state);
    }
  }
};

template <Pins auto pins, typename Profile = DefaultProfile<pins>>
class Driver {
  using TimerConfig = typename Profile::PwmTimer;

  static constexpr auto kTimerConfig{[] {
    ledc_timer_config_t config{};

    config.speed_mode = LEDC_LOW_SPEED_MODE;
    config.duty_resolution =
      static_cast<ledc_timer_bit_t>(TimerConfig::kDutyResolution);
    config.timer_num = LEDC_TIMER_0;
    config.freq_hz = TimerConfig::kFrequencyHz;
    config.clk_cfg = LEDC_AUTO_CLK;

    return config;
  }()};

 public:
  Driver() = delete;

  [[nodiscard]] static esp_err_t Init() noexcept {
    if (const auto result{ledc_timer_config(&kTimerConfig)};
        result != ESP_OK) {
      return result;
    }

    ledc_channel_config_t channel{};
    channel.speed_mode = kTimerConfig.speed_mode;
    channel.timer_sel = kTimerConfig.timer_num;
    channel.duty = 0;

    for (std::size_t i{}; i < kOutputs.size(); ++i) {
      channel.gpio_num = kOutputs[i];
      channel.channel = detail::kChannels[i];

      if (const auto result{ledc_channel_config(&channel)}; result != ESP_OK) {
        return result;
      }
    }

    previous_duties_.fill(0);

    return ESP_OK;
  }

  [[nodiscard]] static esp_err_t Write(const light::State& state) noexcept {
    return WriteDuties(Profile::Apply(state));
  }

  template <typename Sequence, typename Wait>
  [[nodiscard]] static esp_err_t WriteOrdered(
    const light::State& state, Sequence& sequence, Wait wait
  ) noexcept {
    return sequence.Write(Profile::Apply(state), WriteDuties, wait);
  }

 private:
  using Duties = decltype(Profile::Apply(light::State{}));

  [[nodiscard]] static esp_err_t WriteDuties(const Duties& duties) noexcept {
    static_assert(Duties{}.size() == kOutputs.size());

    constexpr auto mode{kTimerConfig.speed_mode};

    // Prepare changed channels
    for (std::size_t i{}; i < duties.size(); ++i) {
      if (duties[i] == previous_duties_[i]) {
        continue;
      }

      // Ensure failed or incomplete updates are retried.
      previous_duties_[i] = kInvalidDuty;

      if (const auto result{
            ledc_set_duty(mode, detail::kChannels[i], duties[i])
          };
          result != ESP_OK) {
        return result;
      }
    }

    // Activate changed channels
    for (std::size_t i{}; i < duties.size(); ++i) {
      if (previous_duties_[i] != kInvalidDuty) {
        continue;
      }

      if (const auto result{ledc_update_duty(mode, detail::kChannels[i])};
          result != ESP_OK) {
        return result;
      }

      previous_duties_[i] = duties[i];
    }

    return ESP_OK;
  }

 private:
  static constexpr bool kIsRgbCct{std::same_as<decltype(pins), RgbCctPins>};

  static constexpr auto kOutputs{[] {
    if constexpr (kIsRgbCct) {
      return std::array{
        pins.red,
        pins.green,
        pins.blue,
        pins.warm_white,
        pins.cold_white,
      };
    } else {
      return std::array{
        pins.red,
        pins.green,
        pins.blue,
        pins.white,
      };
    }
  }()};
  static constexpr std::uint32_t kInvalidDuty{TimerConfig::kPeriodTicks};
  inline static std::array<std::uint32_t, kOutputs.size()> previous_duties_{};
};

}  // namespace light_pwm
