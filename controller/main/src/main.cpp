
#include "espnow.hpp"
#include "protocol.hpp"
#include "queue.hpp"

#include <array>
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
constexpr std::array<std::uint8_t, 7> kTestGroups{0, 1, 5, 7, 42, 254, 255};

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

void ProcessReceivedPacket(const espnow::ReceivedPacket &packet) {
  const auto payload{packet.payload()};

  if (payload.size() < protocol::kHeaderLength + 1) {
    ESP_LOGW(kTag, "Packet too short");
    return;
  }

  const auto header{
      protocol::DecodeHeader(payload.first<protocol::kHeaderLength>())};

  if (!header) {
    ESP_LOGW(kTag, "Invalid header");
    return;
  }

  if (header->packet_type != protocol::PacketType::RESPONSE) {
    return;
  }

  const auto response{
      protocol::DecodeResponseHeader(payload[protocol::kHeaderLength])};

  if (!response) {
    ESP_LOGW(kTag, "Invalid response header");
    return;
  }

  ESP_LOGI(kTag, "Response received (ID: %u, group: %u, type: %u, code: %u)",
           static_cast<unsigned>(header->packet_id),
           static_cast<unsigned>(header->group_id),
           static_cast<unsigned>(response->request_type),
           static_cast<unsigned>(response->response_code));
}

/* void ApplicationTask(void *) {
  vTaskDelay(pdMS_TO_TICKS(500));

  Event event{};

  const protocol::HeaderDescriptor header{
      .packet_id = 0,
      .packet_type = protocol::PacketType::GET,
  };

  espnow::OutgoingPacket packet{
      .destination = espnow::kBroadcastMac,
      .size = protocol::kHeaderLength + 1,
  };

  protocol::EncodeHeader(
      header, std::span{packet.data}.first<protocol::kHeaderLength>());

  packet.data[protocol::kHeaderLength] =
      protocol::EncodeGetHeader(protocol::GetType::PING);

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
} */

void ApplicationTask(void *) {
  vTaskDelay(pdMS_TO_TICKS(2000));

  Event event{};
  std::uint8_t packet_id{0};

  for (const auto group_id : kTestGroups) {
    const protocol::HeaderDescriptor header{
        .packet_id = packet_id,
        .packet_type = protocol::PacketType::GET,
        .group_id = group_id,
    };

    espnow::OutgoingPacket packet{
        .destination = espnow::kBroadcastMac,
        .size = protocol::kHeaderLength + 1,
    };

    protocol::EncodeHeader(
        header, std::span{packet.data}.first<protocol::kHeaderLength>());

    packet.data[protocol::kHeaderLength] =
        protocol::EncodeGetHeader(protocol::GetType::PING);

    ESP_LOGI(kTag, "Sending PING (ID: %u, group: %u)",
             static_cast<unsigned>(packet_id), static_cast<unsigned>(group_id));

    [[maybe_unused]] const bool sent{tx_queue.Send(packet)};
    assert(sent);

    vTaskDelay(pdMS_TO_TICKS(1000));

    while (event_queue.Receive(event, 0)) {
      ProcessReceivedPacket(event.packet);
    }

    ++packet_id;
  }

  ESP_LOGI(kTag, "Group filter test sequence completed");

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
