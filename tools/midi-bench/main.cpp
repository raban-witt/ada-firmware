// Temporary replacement for main.cpp in the isolated benchmark build only.
#include <esp_err.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <tusb.h>
#include "controller/hardware.hpp"
#include "controller/midi.hpp"
#include "wire.hpp"

namespace {
using namespace bench;
using controller::UsbMidi;
using controller::midi::WaitMode;

bool writePacket(const Packet& p) {
  return tud_midi_packet_write(p.data());
}

// Only the first write of the trigger is timed. Never retry a trigger.
void sendOutsideMeasurement(const Packet& p) {
  for (int i = 0; i < 10 && !writePacket(p); ++i) {
    vTaskDelay(1);
  }
}

int measure(Probe probe) {
  const Packet on{9, kTrigger, trigger(probe.token), 100};
  const auto start = esp_timer_get_time();
  if (!writePacket(on)) return kTxError;
  while (esp_timer_get_time() - start < kTimeout) {
    const auto p = UsbMidi::Read();
    if (!p) {
      UsbMidi::Wait(WaitMode::OneTick);
      continue;
    }
    const auto elapsed = esp_timer_get_time() - start;
    if (!probe.relevant(*p)) continue;
    if (elapsed >= kTimeout) return kTimeout;
    if ((*p)[2] != probe.note()) return kWrongNote;
    return static_cast<int>(elapsed);
  }
  return kTimeout;
}
}  // namespace

extern "C" void app_main() {
  ESP_ERROR_CHECK(UsbMidi::Init());
  for (;;) {
    const auto p = UsbMidi::Read();
    if (!p) {
      UsbMidi::Wait(WaitMode::Blocking);
      continue;
    }
    const auto [header, status, code, token] = *p;
    if ((header & 15) != 11 || status != kControl || token > 127) continue;
    if (code == kLearn) {
      // No CC report in MIDI Map mode: only teach the note.
      if (writePacket({9, kTrigger, trigger(token), 100})) {
        vTaskDelay(pdMS_TO_TICKS(100));
        sendOutsideMeasurement({8, 0x8F, trigger(token), 0});
      }
      continue;
    }
    if (code < kEcho || code > kPing) continue;
    int result = kReady;
    if (code != kPing) {
      result = measure({code, token});
      sendOutsideMeasurement({8, 0x8F, trigger(token), 0});
    }
    for (const auto& frame : report(token, result)) sendOutsideMeasurement(frame);
  }
}
