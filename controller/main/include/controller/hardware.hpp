#pragma once

#include <cstdint>
#include <expected>
#include <span>

#include <esp_err.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "controller/radio.hpp"
#include "espnow/types.hpp"
#include "timing/time.hpp"

namespace controller {

class EspNow {
 public:
  EspNow() = delete;

  [[nodiscard]] static esp_err_t Init() noexcept;
  [[nodiscard]] static bool AddPeer(const espnow::MacAddress& address);
  [[nodiscard]] static bool RemovePeer(const espnow::MacAddress& address);
  [[nodiscard]] static std::expected<void, SendError> Send(
    const espnow::MacAddress& address, espnow::PayloadView data
  );
  [[nodiscard]] static bool Receive(Reply& reply) noexcept;
  static void ClearOverflow() noexcept;
  [[nodiscard]] static bool Overflowed() noexcept;
  static void WaitForReplies();
};

class UsbSerial {
 public:
  UsbSerial() = delete;

  [[nodiscard]] static esp_err_t Init() noexcept;
  [[nodiscard]] static int Read(std::span<std::uint8_t> bytes, bool pending);
  static void Write(std::span<const std::uint8_t> reply);
};

struct ControllerPolicy {
  using Radio = controller::Radio<EspNow>;
  using Serial = UsbSerial;

  [[nodiscard]] static timing::LocalTime Now() noexcept {
    return timing::Now();
  }

  static void DelayMs(std::uint32_t ms) noexcept {
    vTaskDelay(pdMS_TO_TICKS(ms));
  }
};

}  // namespace controller
