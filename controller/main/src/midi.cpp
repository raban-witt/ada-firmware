#include "controller/midi.hpp"

#include <cstdint>
#include <iterator>

#include <class/midi/midi_device.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <tinyusb.h>
#include <tinyusb_default_config.h>
#include <tusb.h>

#include "controller/hardware.hpp"

namespace controller {

namespace {
constexpr char kLanguageId[]{0x09, 0x04};  // US-English

constinit const char*
  kStrings[]{kLanguageId, "ADA", "ADA Controller", "000001", "ADA MIDI"};

constexpr std::uint16_t kTotalLength{TUD_CONFIG_DESC_LEN + TUD_MIDI_DESC_LEN};

constexpr std::uint8_t kConfiguration[]{
  // Configuration number, interface count, string index, length, attributes,
  // power (mA).
  TUD_CONFIG_DESCRIPTOR(1, 2, 0, kTotalLength, 0, 500),

  // Interface number, string index, OUT endpoint, IN endpoint, packet size.
  TUD_MIDI_DESCRIPTOR(0, 4, 0x01, 0x81, 64),
};

static_assert(std::size(kConfiguration) == kTotalLength);

TaskHandle_t receiver_task{};

}  // namespace

extern "C" void tud_midi_rx_cb(std::uint8_t) {
  xTaskNotifyGive(receiver_task);
}

esp_err_t UsbMidi::Init() noexcept {
  receiver_task = xTaskGetCurrentTaskHandle();

  tinyusb_config_t config{TINYUSB_DEFAULT_CONFIG()};
  config.descriptor.string = kStrings;
  config.descriptor.string_count = std::size(kStrings);
  config.descriptor.full_speed_config = kConfiguration;

  return tinyusb_driver_install(&config);
}

void UsbMidi::Wait(midi::WaitMode mode) noexcept {
  switch (mode) {
    case midi::WaitMode::Blocking:
      ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
      break;

    case midi::WaitMode::OneTick:
      ulTaskNotifyTake(pdTRUE, 1);
      break;

    case midi::WaitMode::NonBlocking:
      break;
  }
}
std::optional<midi::Packet> UsbMidi::Read() noexcept {
  midi::Packet packet{};
  if (!tud_midi_packet_read(packet.data())) {
    return std::nullopt;
  }
  return packet;
}

bool UsbMidi::Write(const midi::Packet& packet) noexcept {
  return tud_midi_packet_write(packet.data());
}

}  // namespace controller
