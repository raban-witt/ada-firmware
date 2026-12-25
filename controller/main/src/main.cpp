#include <cstdio>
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
#include "controller/serial.hpp"

namespace {

namespace manual = controller::manual;
namespace radio = controller::radio;
constexpr char kTag[]{"Controller"};

const char* Run(std::string_view input) {
  static std::int64_t available{};
  const auto steps{manual::Steps(input)};
  if (steps.empty()) {
    return "ERR UNKNOWN";
  }
  if (!radio::HasTarget()) {
    return "ERR NO_TARGET";
  }
  const auto now{esp_timer_get_time()};
  if (now < available) {
    return "ERR COOLDOWN";
  }
  available = now + manual::kCooldownUs;

  for (const auto& step : steps) {
    if (step.delay_ms != 0) {
      vTaskDelay(pdMS_TO_TICKS(step.delay_ms));
    }
    if (!radio::Send(step.command)) {
      return "ERR SEND";
    }
  }
  return "OK SENT";
}

void Handle(controller::serial::Request request) {
  const auto tag{request.tag.empty() ? std::string_view{"ADA"} : request.tag};
  const auto length{static_cast<int>(tag.size())};
  if (request.command == "ping") {
    if (const auto suffix{radio::Discover()}) {
      std::printf(
        "%.*s OK PONG %06X\n", length, tag.data(),
        static_cast<unsigned>(*suffix)
      );
    } else {
      std::printf("%.*s ERR DISCOVERY\n", length, tag.data());
    }
  } else {
    std::printf("%.*s %s\n", length, tag.data(), Run(request.command));
  }
  std::fflush(stdout);
}

}  // namespace

extern "C" void app_main() {
  ESP_ERROR_CHECK(nvs_flash_init());
  radio::Init();

  ESP_LOGI(kTag, "Ready. Type ping, fade, cut or to, then Enter.");
  controller::serial::Reader reader;
  while (true) {
    char c{};
    if (read(STDIN_FILENO, &c, 1) != 1) {
      vTaskDelay(pdMS_TO_TICKS(20) + 1);
      continue;
    }
    if (const auto request{reader.Push(c)}) {
      Handle(*request);
    }
  }
}
