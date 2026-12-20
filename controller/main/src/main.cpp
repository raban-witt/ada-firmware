#include "espnow.hpp"
#include "protocol.hpp"
#include "queue.hpp"

#include <cstdint>
#include <cstdlib>
#include <span>
#include <utility>

#include <esp_err.h>
#include <esp_log.h>
#include <esp_netif.h>
#include <esp_now.h>
#include <freertos/FreeRTOS.h>
#include <freertos/idf_additions.h>
#include <freertos/task.h>
#include <nvs_flash.h>

namespace {

constexpr char kTag[]{"Controller"};

constexpr protocol::PacketId kPingId{0xABCD};
constexpr protocol::PacketId kLightSetId{0xABCE};

constexpr protocol::LightSet kTestLight{
    .mask = light::Parameter::All,
    .state =
        {
            .red = 65535,
            .green = 0,
            .blue = 0,
            .white = 0,
            .temperature = 3000,
            .brightness = 8192,
        },
};

constexpr UBaseType_t kRxDepth{8};

TaskHandle_t application_task{nullptr};
esp_raii::Queue<espnow::ReceivedPacket, kRxDepth> rx_queue;

enum class Event : std::uint32_t {
  RxReady = 1u << 0,
  TxSuccess = 1u << 1,
  TxFailed = 1u << 2,
  RxOverflow = 1u << 3,
};

void Notify(Event event) noexcept {
  xTaskNotify(application_task, std::to_underlying(event), eSetBits);
}

[[nodiscard]] constexpr bool HasEvent(std::uint32_t events,
                                      Event event) noexcept {
  return (events & std::to_underlying(event)) != 0;
}

void HandleSentPacket(const esp_now_send_info_t *,
                      esp_now_send_status_t status) noexcept {
  Notify(status == ESP_NOW_SEND_SUCCESS ? Event::TxSuccess : Event::TxFailed);
}

void HandleReceivedPacket(const esp_now_recv_info_t *info,
                          const std::uint8_t *data, int len) noexcept {
  espnow::ReceivedPacket packet{};

  if (!espnow::CopyReceivedPacket(info, data, len, packet)) {
    return;
  }

  Notify(rx_queue.Send(packet, 0) ? Event::RxReady : Event::RxOverflow);
}

// Only ApplicationTask accesses this object. Callbacks just set event bits.
class Sender {
public:
  template <protocol::Command T>
  [[nodiscard]] esp_err_t Broadcast(protocol::PacketId id, std::uint8_t group,
                                    const T &command) noexcept {
    if (pending_) {
      return ESP_ERR_INVALID_STATE;
    }

    packet_.size = protocol::EncodePacket(packet_.data, id, group, command);

    const auto result{esp_now_send(packet_.destination.data(),
                                   packet_.data.data(), packet_.size)};

    pending_ = (result == ESP_OK);

    return result;
  }

  void Complete(bool success) noexcept {
    if (!pending_) {
      ESP_LOGW(kTag, "Unexpected send callback");
      return;
    }

    pending_ = false;

    if (!success) {
      ESP_LOGW(kTag, "ESP-NOW transmission failed");
    }
  }

  [[nodiscard]] bool pending() const noexcept { return pending_; }

private:
  espnow::OutgoingPacket packet_{.destination = espnow::kBroadcastMac};
  bool pending_{false};
};

void ProcessReceivedPacket(const espnow::ReceivedPacket &packet) {
  const auto bytes{packet.payload()};

  if (bytes.size() != protocol::kHeaderLength) {
    return;
  }

  const auto header{
      protocol::DecodeHeader(bytes.first<protocol::kHeaderLength>())};

  if (!header || !protocol::IsResponse(header->command_id) ||
      (header->packet_id != kPingId && header->packet_id != kLightSetId)) {
    return;
  }

  ESP_LOGI(kTag, "Response received (ID: %u, status: 0x%02X)",
           static_cast<unsigned>(header->packet_id),
           static_cast<unsigned>(header->command_id));
}

void ApplicationTask(void *) {
  Sender sender;
  espnow::ReceivedPacket received{};

  application_task = xTaskGetCurrentTaskHandle();

  ESP_ERROR_CHECK(esp_now_register_send_cb(HandleSentPacket));
  ESP_ERROR_CHECK(esp_now_register_recv_cb(HandleReceivedPacket));

  vTaskDelay(pdMS_TO_TICKS(500));

  const auto result{
      sender.Broadcast(kPingId, protocol::kNoGroup, protocol::Ping{})};

  if (result != ESP_OK) {
    ESP_LOGE(kTag, "Cannot start PING: %s", esp_err_to_name(result));
  }

  bool send_test_light{result == ESP_OK};

  while (true) {
    std::uint32_t events{};

    if (xTaskNotifyWait(0, UINT32_MAX, &events, portMAX_DELAY) != pdTRUE) {
      continue;
    }

    const bool failed{HasEvent(events, Event::TxFailed)};

    if (failed || HasEvent(events, Event::TxSuccess)) {
      sender.Complete(!failed);

      if (std::exchange(send_test_light, false) && !failed) {
        const auto status{
            sender.Broadcast(kLightSetId, protocol::kNoGroup, kTestLight)};

        if (status != ESP_OK) {
          ESP_LOGE(kTag, "Cannot start LIGHT_SET: %s", esp_err_to_name(status));
        } else {
          ESP_LOGI(kTag, "LIGHT_SET submitted (ID: %u)",
                   static_cast<unsigned>(kLightSetId));
        }
      }
    }

    if (HasEvent(events, Event::RxOverflow)) {
      ESP_LOGW(kTag, "RX queue full, dropped one or more packets");
    }

    if (HasEvent(events, Event::RxReady)) {
      for (UBaseType_t i{}; i < kRxDepth && rx_queue.Receive(received, 0);
           ++i) {
        ProcessReceivedPacket(received);
      }
    }
  }
}

} // namespace

extern "C" void app_main() {
  ESP_LOGI(kTag, "Application starting");

  ESP_ERROR_CHECK(nvs_flash_init());
  ESP_ERROR_CHECK(esp_netif_init());

  espnow::InitWifi();
  espnow::InitEspNow();

  rx_queue.Init();

  if (xTaskCreatePinnedToCore(ApplicationTask, "ApplicationTask", 4096, nullptr,
                              6, nullptr, 1) != pdPASS) {
    std::abort();
  }
}
