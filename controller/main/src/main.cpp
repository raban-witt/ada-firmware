#include <array>
#include <cstdint>
#include <string_view>

#include <esp_err.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <nvs_flash.h>
#include <unistd.h>

#include "controller/manual.hpp"
#include "controller/radio.hpp"

namespace {

namespace manual = controller::manual;
namespace radio = controller::radio;
constexpr char kTag[]{"Controller"};

void Run(std::string_view input) {
  static std::int64_t available{};
  if (input == "ping") {
    radio::Discover();
    return;
  }

  const auto steps{manual::Steps(input)};
  if (steps.empty()) {
    ESP_LOGW(kTag, "Unknown command");
    return;
  }
  const auto now{esp_timer_get_time()};
  if (!radio::HasTarget() || now < available) {
    ESP_LOGW(kTag, "PING required or cooldown active");
    return;
  }
  available = now + manual::kCooldownUs;

  for (const auto& step : steps) {
    if (step.delay_ms != 0) {
      vTaskDelay(pdMS_TO_TICKS(step.delay_ms));
    }
    if (!radio::Send(step.command)) {
      return;
    }
  }
  ESP_LOGI(kTag, "Sequence sent");
}

}  // namespace

extern "C" void app_main() {
  ESP_ERROR_CHECK(nvs_flash_init());
  radio::Init();

  ESP_LOGI(kTag, "Ready. Type ping, fade, cut or to, then Enter.");
  std::array<char, 12> line{};
  std::size_t size{};
  while (true) {
    char c{};
    if (read(STDIN_FILENO, &c, 1) != 1) {
      vTaskDelay(pdMS_TO_TICKS(20) + 1);
      continue;
    }
    if (c == '\r' || c == '\n') {
      if (size != 0) {
        Run({line.data(), size});
      }
      size = 0;
    } else if (size < line.size()) {
      line[size++] = c;
    }
  }
}
