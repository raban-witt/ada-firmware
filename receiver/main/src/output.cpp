#include "output.hpp"

#include <cstdlib>

#include <esp_err.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/idf_additions.h>
#include <freertos/task.h>
#include <sdkconfig.h>

#include "light/engine.hpp"
#include "light_pwm.hpp"
#include "queue.hpp"

namespace output {
namespace {

constexpr char kTag[]{"Output"};

constexpr UBaseType_t kQueueDepth{8};
constexpr UBaseType_t kTaskPriority{7};

#if CONFIG_FREERTOS_UNICORE
constexpr BaseType_t kTaskCore{0};
#else
constexpr BaseType_t kTaskCore{1};
#endif

using LightDriver = light_pwm::Driver<light_pwm::RgbwPins{
  .red = GPIO_NUM_4,
  .green = GPIO_NUM_5,
  .blue = GPIO_NUM_6,
  .white = GPIO_NUM_7,
}>;

esp_raii::Queue<protocol::LightSet, kQueueDepth> output_queue;

void OutputTask(void*) {
  light::Engine engine{};
  protocol::LightSet command{};

  while (true) {
    if (!output_queue.Receive(command)) {
      continue;
    }

    engine.Set(command.mask, command.state);

    for (UBaseType_t i{1}; i < kQueueDepth && output_queue.Receive(command, 0);
         ++i) {
      engine.Set(command.mask, command.state);
    }

    const auto state{engine.StateAt(esp_timer_get_time())};

    if (const auto result{LightDriver::Write(state)}; result != ESP_OK) {
      ESP_LOGE(kTag, "PWM update failed: %s", esp_err_to_name(result));
      continue;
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
  }
}

}  // namespace

esp_err_t Init() noexcept {
  return LightDriver::Init();
}

void Start() {
  output_queue.Init();

  if (xTaskCreatePinnedToCore(
        OutputTask,
        "OutputTask",
        4096,
        nullptr,
        kTaskPriority,
        nullptr,
        kTaskCore
      ) != pdPASS) {
    std::abort();
  }
}

bool Submit(const protocol::LightSet& command) noexcept {
  return output_queue.Send(command, 0);
}

}  // namespace output
