#include "espnow.hpp"
#include "protocol.hpp"
#include "queue.hpp"

#include <cassert>
#include <cstdint>
#include <cstdlib>
#include <span>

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

TaskHandle_t send_task{nullptr};

enum class EventType : std::uint8_t {
  RECEIVED_PACKET,
};

struct Event {
  EventType type{};
  espnow::ReceivedPacket packet{};
};

esp_raii::Queue<Event, 8> event_queue;
esp_raii::Queue<espnow::OutgoingPacket, 8> tx_queue;

void HandleSentPacket(const esp_now_send_info_t *,
                      esp_now_send_status_t status) noexcept {
  [[maybe_unused]] const auto result{
      xTaskNotify(send_task, static_cast<std::uint32_t>(status),
                  eSetValueWithoutOverwrite)};

  assert(result == pdPASS);
}

void SendTask(void *) {
  espnow::OutgoingPacket packet{};

  while (true) {
    if (!tx_queue.Receive(packet)) {
      continue;
    }

    assert(packet.size > 0 && packet.size <= packet.data.size());

    const auto result{
        espnow::SendAndWait(packet.destination, packet.payload())};

    if (result != ESP_OK) {
      // TODO: Implement retry policy.
      ESP_LOGE(kTag, "Send failed: %s", esp_err_to_name(result));
    }
  }
}

void HandleReceivedPacket(const esp_now_recv_info_t *info,
                          const std::uint8_t *data, int len) noexcept {
  Event event{
      .type = EventType::RECEIVED_PACKET,
  };

  if (!espnow::CopyReceivedPacket(info, data, len, event.packet)) {
    return;
  }

  [[maybe_unused]] const bool sent{event_queue.Send(event)};
  assert(sent);
}

constexpr protocol::PacketId kPingId{0xABCD};

void ProcessReceivedPacket(const espnow::ReceivedPacket &packet) {
  const auto bytes{packet.payload()};
  if (bytes.size() != protocol::kHeaderLength) {
    return;
  }

  const auto header{
      protocol::DecodeHeader(bytes.first<protocol::kHeaderLength>())};
  if (!header || header->packet_id != kPingId ||
      !protocol::IsResponse(header->command_id)) {
    return;
  }

  ESP_LOGI(kTag, "Response received (ID: %u, status: 0x%02X)",
           static_cast<unsigned>(header->packet_id),
           static_cast<unsigned>(header->command_id));
}

void ApplicationTask(void *) {
  vTaskDelay(pdMS_TO_TICKS(500));

  Event event{};

  espnow::OutgoingPacket packet{
      .destination = espnow::kBroadcastMac,
  };

  packet.size = protocol::EncodePacket(packet.data, kPingId, protocol::kNoGroup,
                                       protocol::Ping{});

  [[maybe_unused]] const bool sent{tx_queue.Send(packet)};
  assert(sent);

  while (true) {
    if (!event_queue.Receive(event)) {
      continue;
    }

    switch (event.type) {
    case EventType::RECEIVED_PACKET:
      ProcessReceivedPacket(event.packet);
      break;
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

  event_queue.Init();
  tx_queue.Init();

  if (xTaskCreatePinnedToCore(SendTask, "SendTask", 4096, nullptr, 5,
                              &send_task, 0) != pdPASS) {
    std::abort();
  }

  ESP_ERROR_CHECK(esp_now_register_send_cb(HandleSentPacket));
  ESP_ERROR_CHECK(esp_now_register_recv_cb(HandleReceivedPacket));

  if (xTaskCreatePinnedToCore(ApplicationTask, "ApplicationTask", 4096, nullptr,
                              6, nullptr, 1) != pdPASS) {
    std::abort();
  }
}
