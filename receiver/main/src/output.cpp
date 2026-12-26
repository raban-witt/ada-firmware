#include "output.hpp"

#include <cstdint>
#include <variant>

#include <driver/gptimer.h>
#include <esp_check.h>
#include <esp_err.h>
#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/idf_additions.h>
#include <freertos/task.h>
#include <sdkconfig.h>

#include "animation/fade.hpp"
#include "board.hpp"
#include "light/engine.hpp"
#include "protocol/fade.hpp"
#include "protocol/set.hpp"
#include "queue.hpp"
#include "timing/time.hpp"

namespace output {
namespace {

constexpr char kTag[]{"Output"};

constexpr UBaseType_t kQueueDepth{8};
constexpr UBaseType_t kTaskPriority{7};

constexpr std::uint32_t kTimerResolution{1'000'000};
constexpr std::uint32_t kUpdateFrequency{500};

static_assert(kUpdateFrequency > 0 && kTimerResolution % kUpdateFrequency == 0);

constexpr auto kRetryInterval{pdMS_TO_TICKS(100)};

#if CONFIG_FREERTOS_UNICORE
constexpr BaseType_t kTaskCore{0};
#else
constexpr BaseType_t kTaskCore{1};
#endif

esp_raii::Queue<ReceivedCommand, kQueueDepth> output_queue;
TaskHandle_t output_task{nullptr};

class FrameTimer {
 public:
  FrameTimer() = default;
  FrameTimer(const FrameTimer&) = delete;
  FrameTimer& operator=(const FrameTimer&) = delete;

  [[nodiscard]] esp_err_t Init() noexcept {
    gptimer_config_t timer_config{};
    timer_config.clk_src = GPTIMER_CLK_SRC_DEFAULT;
    timer_config.direction = GPTIMER_COUNT_UP;
    timer_config.resolution_hz = kTimerResolution;

    ESP_RETURN_ON_ERROR(
      gptimer_new_timer(&timer_config, &handle_),
      kTag,
      "Timer creation failed"
    );

    gptimer_alarm_config_t alarm_config{};
    alarm_config.alarm_count = kTimerResolution / kUpdateFrequency;
    alarm_config.flags.auto_reload_on_alarm = true;

    ESP_RETURN_ON_ERROR(
      gptimer_set_alarm_action(handle_, &alarm_config),
      kTag,
      "Timer alarm configuration failed"
    );

    const gptimer_event_callbacks_t callbacks{
      .on_alarm = HandleAlarm,
    };

    ESP_RETURN_ON_ERROR(
      gptimer_register_event_callbacks(handle_, &callbacks, nullptr),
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

constinit FrameTimer frame_timer;

class Output {
 public:
  [[noreturn]] void Run() noexcept {
    TickType_t wait{portMAX_DELAY};

    while (true) {
      ulTaskNotifyTake(pdTRUE, wait);

      ProcessCommands();

      // Sample after draining: a command can arrive while we process the batch.
      const auto now{timing::Now().time_since_epoch().count()};
      wait = Update(now) ? portMAX_DELAY : kRetryInterval;
    }
  }

 private:
  light::Engine engine_{};

  void ProcessCommands() noexcept {
    ReceivedCommand received{};

    for (UBaseType_t i{}; i < kQueueDepth && output_queue.Receive(received, 0);
         ++i) {
      ESP_LOGD(
        kTag,
        "RX callback to output task: %lld us",
        static_cast<long long>((timing::Now() - received.received_at).count())
      );
      const auto start{received.received_at.time_since_epoch().count()};
      std::visit(
        [this, start](const auto& cmd) { Apply(cmd, start); }, received.command
      );
    }
  }

  void Apply(const protocol::LightSet& command, animation::Timestamp) noexcept {
    engine_.Set(command.mask, command.state);
  }

  void Apply(
    const protocol::LightFadeTo& command,
    animation::Timestamp now
  ) noexcept {
    engine_.To(command.mask, command.to, command.duration, command.easing, now);
  }

  void Apply(
    const protocol::LightFadeFromTo& command,
    animation::Timestamp now
  ) noexcept {
    engine_.FromTo(
      command.mask,
      command.from,
      command.to,
      command.duration,
      command.easing,
      now
    );
  }

  [[nodiscard]] bool Update(animation::Timestamp now) noexcept {
    const auto state{engine_.StateAt(now)};

    const auto output_result{board::LightDriver::Write(state)};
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
  return board::LightDriver::Init();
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

bool Submit(const ReceivedCommand& command) noexcept {
  if (!output_queue.Send(command, 0)) {
    return false;
  }

  xTaskNotifyGive(output_task);

  return true;
}

}  // namespace output
