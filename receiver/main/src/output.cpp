#include "output.hpp"

#include <esp_err.h>
#include <esp_log.h>
#include <esp_timer.h>

#include "light/engine.hpp"
#include "light_pwm.hpp"

namespace output {
namespace {

constexpr char kTag[]{"Output"};

using LightDriver = light_pwm::Driver<light_pwm::RgbwPins{
  .red = GPIO_NUM_4,
  .green = GPIO_NUM_5,
  .blue = GPIO_NUM_6,
  .white = GPIO_NUM_7,
}>;

light::Engine engine{};

}  // namespace

esp_err_t Init() noexcept {
  return LightDriver::Init();
}

esp_err_t Set(const protocol::LightSet& command) noexcept {
  engine.Set(command.mask, command.state);

  const auto state{engine.StateAt(esp_timer_get_time())};

  if (const auto result{LightDriver::Write(state)}; result != ESP_OK) {
    return result;
  }

  ESP_LOGI(
    kTag,
    "R=%u G=%u B=%u W=%u T=%u K BRI=%u",
    static_cast<unsigned>(state.red),
    static_cast<unsigned>(state.green),
    static_cast<unsigned>(state.blue),
    static_cast<unsigned>(state.white),
    static_cast<unsigned>(state.temperature),
    static_cast<unsigned>(state.brightness)
  );

  return ESP_OK;
}

}  // namespace output
