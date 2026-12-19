#include "espnow.hpp"
#include "groups.hpp"
#include "maintenance.hpp"
#include "ota.hpp"
#include "protocol.hpp"
#include "queue.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <cstdlib>
#include <optional>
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
constexpr char kTag[]{"Receiver"};

constexpr auto kPowerCycleWindow{pdMS_TO_TICKS(3000)};

enum class MaintenanceReason {
  PowerCycle,
  StorageFailure,
};

constexpr char kMaintenancePassword[]{"REPLACE_WITH_PASSWORD"};

groups::Membership membership;

esp_raii::Queue<espnow::ReceivedPacket, 8> rx_queue;
TaskHandle_t application_task{nullptr};

void HandleReceivedPacket(const esp_now_recv_info_t *info,
                          const std::uint8_t *data, int len) noexcept {
  if (!data || len < static_cast<int>(protocol::kHeaderLength)) {
    return;
  }

  const auto group_id{protocol::ExtractGroupId(
      std::span<const std::uint8_t, protocol::kHeaderLength>{
          data, protocol::kHeaderLength})};

  if (group_id != protocol::kNoGroup && !membership.contains(group_id)) {
    return;
  }

  espnow::ReceivedPacket packet{};

  if (!espnow::CopyReceivedPacket(info, data, len, packet)) {
    return;
  }

  [[maybe_unused]] const bool sent{rx_queue.Send(packet)};
  assert(sent);
}

void HandleSentPacket(const esp_now_send_info_t *,
                      esp_now_send_status_t status) noexcept {
  [[maybe_unused]] const auto result{
      xTaskNotify(application_task, static_cast<std::uint32_t>(status),
                  eSetValueWithoutOverwrite)};

  assert(result == pdPASS);
}

void SendResponse(espnow::MacAddressView source, protocol::PacketId id,
                  protocol::CommandId status) {
  if (!esp_now_is_peer_exist(source.data())) {
    esp_now_peer_info_t peer{};
    peer.channel = 0;
    peer.ifidx = WIFI_IF_STA;
    peer.encrypt = false;
    std::ranges::copy(source, peer.peer_addr);

    const auto result{esp_now_add_peer(&peer)};
    if (result != ESP_OK) {
      ESP_LOGE(kTag, "Cannot add peer: %s", esp_err_to_name(result));
      return;
    }
  }

  const auto response{protocol::EncodeResponse(id, status)};
  const auto result{espnow::SendAndWait(source, response)};
  if (result != ESP_OK) {
    ESP_LOGE(kTag, "Send failed: %s", esp_err_to_name(result));
  }
}

void ProcessReceivedPacket(const espnow::ReceivedPacket &packet) {
  using protocol::CommandId;

  const auto bytes{packet.payload()};
  if (bytes.size() < protocol::kHeaderLength) {
    return;
  }

  const auto header{
      protocol::DecodeHeader(bytes.first<protocol::kHeaderLength>())};
  if (!header) {
    return;
  }

  const auto payload{bytes.subspan<protocol::kHeaderLength>()};
  const auto id{header->packet_id};

  switch (header->command_id) {
  case CommandId::PING:
    SendResponse(packet.source, id,
                 protocol::Ping::Decode(payload)
                     ? CommandId::RESPONSE_OK
                     : CommandId::RESPONSE_INVALID_PAYLOAD);
    break;

  case CommandId::LIGHT_SET: {
    const auto command{protocol::LightSet::Decode(payload)};
    if (!command) {
      SendResponse(packet.source, id, CommandId::RESPONSE_INVALID_PAYLOAD);
      return;
    }

    ESP_LOGI(kTag, "LIGHT SET received (id=%u, mask=0x%02X)",
             static_cast<unsigned>(id), static_cast<unsigned>(command->mask));
    break;
  }

  case CommandId::GET_STATE:
  case CommandId::GET_CONFIG:
  case CommandId::GET_INFO:
  case CommandId::LIGHT_FADE:
    SendResponse(packet.source, id, CommandId::RESPONSE_UNSUPPORTED);
    break;

  default:
    break;
  }
}

void ApplicationTask(void *) {
  espnow::ReceivedPacket packet{};

  while (true) {
    if (!rx_queue.Receive(packet)) {
      continue;
    }

    ProcessReceivedPacket(packet);
  }
}

void StartNormalOperation() {
  ESP_LOGI(kTag, "Starting normal operation");

  ESP_ERROR_CHECK(membership.Load());

  ESP_ERROR_CHECK(esp_netif_init());

  espnow::InitWifi();
  espnow::InitEspNow();

  rx_queue.Init();

  ESP_ERROR_CHECK(esp_now_register_send_cb(HandleSentPacket));

  if (xTaskCreatePinnedToCore(ApplicationTask, "ApplicationTask", 4096, nullptr,
                              6, &application_task, 0) != pdPASS) {
    std::abort();
  }

  ESP_ERROR_CHECK(esp_now_register_recv_cb(HandleReceivedPacket));

  ESP_ERROR_CHECK(ota::ConfirmFirmware());
}

void StartMaintenance(MaintenanceReason reason) {
  ESP_LOGI(kTag, "Starting maintenance mode");

  if (const auto result{maintenance::Start(kMaintenancePassword)};
      result != ESP_OK) {
    ESP_LOGE(kTag, "Maintenance startup failed: %s", esp_err_to_name(result));
    return;
  }

  if (reason == MaintenanceReason::StorageFailure) {
    ESP_LOGW(kTag, "Skipping firmware confirmation");
    return;
  }

  if (const auto result{ota::ConfirmFirmware()}; result != ESP_OK) {
    ESP_LOGE(kTag, "Firmware confirmation failed: %s", esp_err_to_name(result));
  }
}

std::optional<MaintenanceReason> DetermineMaintenanceReason() {
  if (const auto result{nvs_flash_init()}; result != ESP_OK) {
    ESP_LOGE(kTag, "NVS initialization failed: %s", esp_err_to_name(result));

    return MaintenanceReason::StorageFailure;
  }

  const auto result{maintenance::RegisterPowerCycle()};

  if (!result) {
    ESP_LOGE(kTag, "Power cycle registration failed: %s",
             esp_err_to_name(result.error()));

    return MaintenanceReason::StorageFailure;
  }

  if (*result) {
    return MaintenanceReason::PowerCycle;
  }

  return std::nullopt;
}

} // namespace

extern "C" void app_main() {
  auto start_tick{xTaskGetTickCount()};

  ESP_LOGI(kTag, "Application starting");

  if (const auto reason{DetermineMaintenanceReason()}) {
    StartMaintenance(*reason);
    return;
  }

  StartNormalOperation();

  xTaskDelayUntil(&start_tick, kPowerCycleWindow);

  if (const auto result{maintenance::ResetPowerCycleCount()};
      result != ESP_OK) {
    ESP_LOGE(kTag, "Failed to reset power cycle count: %s",
             esp_err_to_name(result));
  }
}
