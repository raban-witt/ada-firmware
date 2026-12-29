#include <cstdint>
#include <optional>

#include <esp_err.h>
#include <esp_log.h>
#include <nvs_flash.h>

#include "controller/direct.hpp"
#include "controller/hardware.hpp"
#include "controller/mapping.hpp"
#include "controller/midi.hpp"
#include "espnow/types.hpp"
#include "light/update.hpp"
#include "protocol/header.hpp"

namespace {

constexpr char kTag[]{"Controller"};

constexpr espnow::MacAddress kAthom{0x10, 0x00, 0x3B, 0xDB, 0x82, 0xC9};

using Policy = controller::ControllerPolicy;

namespace midi = controller::midi;

using controller::kCueChannelIndex;
using controller::kSignalChannelIndex;
using Policy = controller::ControllerPolicy;

void SendUpdate(const light::Update& update) {
  const controller::Direct command{
    .address = kAthom,
    .group_id = protocol::kNoGroup,
    .update = update
  };

  if (!Policy::Radio::Send(command)) {
    ESP_LOGW(kTag, "Cannot send light update");
  }
}
}  // namespace

extern "C" void app_main() {
  using controller::UsbMidi;

  ESP_ERROR_CHECK(nvs_flash_init());

  if (const auto result{Policy::Radio::Init()}; result != ESP_OK) {
    ESP_LOGE(kTag, "Radio init failed: %s", esp_err_to_name(result));
    return;
  }

  if (const auto result{UsbMidi::Init()}; result != ESP_OK) {
    ESP_LOGE(kTag, "USB MIDI init failed: %s", esp_err_to_name(result));
    return;
  }

  ESP_LOGI(kTag, "MIDI controller ready.");

  bool mic_sync{};

  while (true) {
    UsbMidi::Wait();

    std::optional<std::uint16_t> pitch_bend;

    while (const auto packet{UsbMidi::Read()}) {
      if (const auto note{midi::DecodeNoteOn<kCueChannelIndex>(*packet)}) {
        if (const auto update{controller::PresetFor(*note)}) {
          mic_sync = *note == controller::kMicSyncNote;
          pitch_bend.reset();
          SendUpdate(*update);
        }

        continue;
      }

      if (!mic_sync) {
        continue;
      }

      if (const auto value{
            midi::DecodePitchBend<kSignalChannelIndex>(*packet)
          }) {
        pitch_bend = *value;
      }
    }

    if (pitch_bend) {
      SendUpdate(controller::BrightnessUpdate(*pitch_bend));
    }
  }
}
