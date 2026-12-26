#include <cstddef>
#include <cstdio>
#include <cstdint>
#include <string_view>

#include <driver/usb_serial_jtag.h>
#include <esp_err.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <nvs_flash.h>

#include "controller/manual.hpp"
#include "controller/radio.hpp"
#include "controller/serial.hpp"

namespace {

namespace manual = controller::manual;
namespace radio = controller::radio;
using radio::Target;
constexpr char kTag[]{"Controller"};

const char* Run(std::string_view input) {
  static std::int64_t available{};
  if (input == "echo") {
    return "OK ECHO";
  }
  const auto steps{manual::Steps(input)};
  if (steps.empty()) {
    return "ERR UNKNOWN";
  }
  const auto target{input == manual::kFadeAll ? Target::All : Target::Single};
  if (!radio::HasTarget(target)) {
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
    if (!radio::Send(target, step.command)) {
      return "ERR SEND";
    }
  }
  return target == Target::All ? "OK BROADCAST" : "OK SENT";
}

void Handle(controller::serial::Request request) {
  const auto tag{request.tag.empty() ? std::string_view{"ADA"} : request.tag};
  // Six hex digits plus a space for each responding MAC suffix.
  char pong[8 + 7 * radio::kReplyDepth]{};
  const char* result{};
  if (request.command == "ping" || request.command == "ping all") {
    const bool all{request.command == "ping all"};
    const auto peers{radio::Discover(all ? Target::All : Target::Single)};
    if (peers) {
      auto pos{
        std::snprintf(pong, sizeof(pong), "%s", all ? "OK ALL" : "OK PONG")
      };
      for (std::size_t i{}; i < peers->count; ++i) {
        pos += std::snprintf(
          pong + pos, sizeof(pong) - pos, " %06X",
          static_cast<unsigned>(peers->suffixes[i])
        );
      }
      result = pong;
    } else {
      result = "ERR DISCOVERY";
    }
  } else {
    result = Run(request.command);
  }
  char reply[sizeof(pong) + 12]{};
  const int size{std::snprintf(
    reply, sizeof(reply), "%.*s %s\r\n", static_cast<int>(tag.size()),
    tag.data(), result
  )};
  if (size <= 0 || size >= static_cast<int>(sizeof(reply)) ||
      usb_serial_jtag_write_bytes(reply, size, pdMS_TO_TICKS(500)) != size) {
    ESP_LOGE(kTag, "USB reply failed");
  }
}

}  // namespace

extern "C" void app_main() {
  ESP_ERROR_CHECK(nvs_flash_init());
  radio::Init();

  usb_serial_jtag_driver_config_t config{};
  config.tx_buffer_size = 512;
  config.rx_buffer_size = 512;
  ESP_ERROR_CHECK(usb_serial_jtag_driver_install(&config));

  ESP_LOGI(kTag, "Ready. Use ping or ping all over native USB.");
  controller::serial::Reader reader;
  while (true) {
    char c{};
    if (usb_serial_jtag_read_bytes(&c, 1, portMAX_DELAY) != 1) {
      ESP_LOGE(kTag, "USB read failed. Reset S3.");
      return;
    }
    if (const auto request{reader.Push(c)}) {
      Handle(*request);
    }
  }
}
