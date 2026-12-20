#pragma once

#include <algorithm>
#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>

#include <driver/ledc.h>
#include <esp_err.h>
#include <hal/gpio_types.h>

#include "light/state.hpp"

namespace light_pwm {

namespace detail {
inline constexpr auto kTimerConfig{[] {
  ledc_timer_config_t config{};

  config.speed_mode = LEDC_LOW_SPEED_MODE;
  config.duty_resolution = LEDC_TIMER_14_BIT;
  config.timer_num = LEDC_TIMER_0;
  config.freq_hz = 4000;
  config.clk_cfg = LEDC_AUTO_CLK;

  return config;
}()};

inline constexpr std::uint32_t kMaxDuty{
  (1u << kTimerConfig.duty_resolution) - 1u
};

inline constexpr std::array kChannels{
  LEDC_CHANNEL_0,
  LEDC_CHANNEL_1,
  LEDC_CHANNEL_2,
  LEDC_CHANNEL_3,
  LEDC_CHANNEL_4,
};

[[nodiscard]] constexpr std::uint32_t
Duty(light::Intensity value, light::Intensity brightness) noexcept {
  constexpr std::uint32_t max{light::kMaxIntensity};

  const auto scaled{(std::uint32_t{value} * brightness + max / 2) / max};

  return (scaled * kMaxDuty + max / 2) / max;
}

[[nodiscard]] constexpr std::uint32_t
ColdDuty(std::uint32_t white, light::Kelvin temperature) noexcept {
  constexpr std::uint32_t warm{3000};
  constexpr std::uint32_t cold{6500};
  constexpr auto range{cold - warm};

  const auto kelvin{std::clamp<std::uint32_t>(temperature, warm, cold)};

  return (white * (kelvin - warm) + range / 2) / range;
}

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
class Driver {
 public:
  Driver() = delete;

  [[nodiscard]] static esp_err_t Init() noexcept {
    if (const auto result{ledc_timer_config(&detail::kTimerConfig)};
        result != ESP_OK) {
      return result;
    }

    ledc_channel_config_t channel{};
    channel.speed_mode = detail::kTimerConfig.speed_mode;
    channel.timer_sel = detail::kTimerConfig.timer_num;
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
    std::array<std::uint32_t, kOutputs.size()> duties{
      detail::Duty(state.red, state.brightness),
      detail::Duty(state.green, state.brightness),
      detail::Duty(state.blue, state.brightness),
      detail::Duty(state.white, state.brightness),
    };

    if constexpr (requires { pins.cold_white; }) {
      duties[4] = detail::ColdDuty(duties[3], state.temperature);
      duties[3] -= duties[4];
    }

    constexpr auto mode{detail::kTimerConfig.speed_mode};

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
  static constexpr auto kOutputs{[] {
    if constexpr (requires { pins.cold_white; }) {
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
  static constexpr std::uint32_t kInvalidDuty{detail::kMaxDuty + 1u};
  inline static std::array<std::uint32_t, kOutputs.size()> previous_duties_{};
};

}  // namespace light_pwm
