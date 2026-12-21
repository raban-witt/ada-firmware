#include "output.hpp"

#include <cstdint>

#include <driver/gptimer.h>
#include <esp_check.h>
#include <esp_err.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/idf_additions.h>
#include <freertos/task.h>
#include <sdkconfig.h>

#include "animation/fade.hpp"
#include "light/engine.hpp"
#include "light_pwm.hpp"
#include "queue.hpp"

namespace output {
namespace {

constexpr char kTag[]{"Output"};

constexpr UBaseType_t kQueueDepth{8};
constexpr UBaseType_t kTaskPriority{7};

constexpr std::uint32_t kUpdateFrequency{250};

constexpr auto kRetryInterval{pdMS_TO_TICKS(100)};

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
TaskHandle_t output_task{nullptr};

class FrameTimer {
 public:
  [[nodiscard]] esp_err_t Init() noexcept {
    constexpr gptimer_event_callbacks_t kCallbacks{
      .on_alarm = HandleAlarm,
    };

    ESP_RETURN_ON_ERROR(
      gptimer_new_timer(&kTimerConfig, &handle_),
      kTag,
      "Timer creation failed"
    );

    ESP_RETURN_ON_ERROR(
      gptimer_set_alarm_action(handle_, &kAlarmConfig),
      kTag,
      "Timer alarm configuration failed"
    );

    ESP_RETURN_ON_ERROR(
      gptimer_register_event_callbacks(handle_, &kCallbacks, nullptr),
      kTag,
      "Timer callback registration failed"
    );

    return gptimer_enable(handle_);
  }

  [[nodiscard]] esp_err_t SetRunning(bool should_run) noexcept {
    if (running_ == should_run) {
      return ESP_OK;
    }

    if (should_run) {
      ESP_RETURN_ON_ERROR(
        gptimer_set_raw_count(handle_, 0),
        kTag,
        "Timer reset failed"
      );
    }

    ESP_RETURN_ON_ERROR(
      should_run ? gptimer_start(handle_) : gptimer_stop(handle_),
      kTag,
      "Timer state change failed"
    );

    running_ = should_run;

    return ESP_OK;
  }

 private:
  static constexpr std::uint32_t kTimerResolution{1'000'000};

  static constexpr auto kTimerConfig{[] {
    gptimer_config_t config{};

    config.clk_src = GPTIMER_CLK_SRC_DEFAULT;
    config.direction = GPTIMER_COUNT_UP;
    config.resolution_hz = kTimerResolution;

    return config;
  }()};

  static constexpr auto kAlarmConfig{[] {
    gptimer_alarm_config_t config{};

    config.alarm_count = kTimerResolution / kUpdateFrequency;
    config.flags.auto_reload_on_alarm = true;

    return config;
  }()};

  static bool HandleAlarm(
    gptimer_handle_t,
    const gptimer_alarm_event_data_t*,
    void*
  ) noexcept {
    BaseType_t higher_priority_task_woken{pdFALSE};

    vTaskNotifyGiveFromISR(output_task, &higher_priority_task_woken);

    return higher_priority_task_woken == pdTRUE;
  }

  gptimer_handle_t handle_{nullptr};
  bool running_{false};
};

FrameTimer frame_timer;

class Output {
 public:
  [[noreturn]] void Run() noexcept {
    TickType_t wait{portMAX_DELAY};

    while (true) {
      ulTaskNotifyTake(pdTRUE, wait);

      const auto now{esp_timer_get_time()};

      ProcessCommands();

      wait = Update(now) ? portMAX_DELAY : kRetryInterval;
    }
  }

 private:
  light::Engine engine_{};

  void ProcessCommands() noexcept {
    protocol::LightSet command{};

    for (UBaseType_t i{}; i < kQueueDepth && output_queue.Receive(command, 0);
         ++i) {
      engine_.Set(command.mask, command.state);
    }
  }

  [[nodiscard]] bool Update(animation::Timestamp now) noexcept {
    const auto state{engine_.StateAt(now)};

    const auto output_result{LightDriver::Write(state)};
    const auto timer_result{frame_timer.SetRunning(engine_.IsAnimating(now))};

    if (output_result != ESP_OK) {
      ESP_LOGE(kTag, "PWM update failed: %s", esp_err_to_name(output_result));
    }

    return output_result == ESP_OK && timer_result == ESP_OK;
  }
};

void OutputTask(void*) {
  Output output{};
  output.Run();
}

}  // namespace

esp_err_t Init() noexcept {
  return LightDriver::Init();
}

esp_err_t Start() {
  ESP_RETURN_ON_ERROR(frame_timer.Init(), kTag, "Timer initialization failed");

  output_queue.Init();

  if (xTaskCreatePinnedToCore(
        OutputTask,
        "OutputTask",
        4096,
        nullptr,
        kTaskPriority,
        &output_task,
        kTaskCore
      ) != pdPASS) {
    return ESP_ERR_NO_MEM;
  }

  return ESP_OK;
}

bool Submit(const protocol::LightSet& command) noexcept {
  if (!output_queue.Send(command, 0)) {
    return false;
  }

  xTaskNotifyGive(output_task);

  return true;
}

}  // namespace output
