#pragma once

#include <cstdint>
#include <expected>
#include <span>

#include <esp_err.h>

#include "controller/midi.hpp"
#include "controller/radio.hpp"
#include "controller/serial.hpp"
#include "espnow/types.hpp"
#include "timing/time.hpp"

namespace controller {

class EspNow {
 public:
  EspNow() = delete;

  [[nodiscard]] static esp_err_t Init() noexcept;
  [[nodiscard]] static bool AddPeer(const espnow::MacAddress& address);
  [[nodiscard]] static bool RemovePeer(const espnow::MacAddress& address);
  [[nodiscard]] static std::expected<void, SendError>
  Send(const espnow::MacAddress& address, espnow::PayloadView data);
  [[nodiscard]] static bool Receive(Reply& reply) noexcept;
  static void ClearOverflow() noexcept;
  [[nodiscard]] static bool Overflowed() noexcept;
  static void WaitForReplies();
};

class UsbSerial {
 public:
  UsbSerial() = delete;

  [[nodiscard]] static esp_err_t Init() noexcept;
  [[nodiscard]] static int
  Read(std::span<std::uint8_t> bytes, serial::ReadMode mode);
  static void Write(std::span<const std::uint8_t> reply);
};

class UsbMidi {
 public:
  UsbMidi() = delete;

  [[nodiscard]] static esp_err_t Init() noexcept;
  static void Wait(midi::WaitMode mode) noexcept;
  [[nodiscard]] static std::optional<midi::Packet> Read() noexcept;
  [[nodiscard]] static bool Write(const midi::Packet& packet) noexcept;
};

struct ControllerPolicy {
  using Radio = controller::Radio<EspNow>;
  using Serial = UsbSerial;
  using Midi = UsbMidi;

  [[nodiscard]] static timing::LocalTime Now() noexcept {
    return timing::Now();
  }
};

}  // namespace controller
