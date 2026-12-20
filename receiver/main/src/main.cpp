#include "espnow.hpp"
#include "groups.hpp"
#include "light/engine.hpp"
#include "light/state.hpp"
#include "light_pwm.hpp"
#include "maintenance.hpp"
#include "ota.hpp"
#include "protocol.hpp"
#include "queue.hpp"

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <span>

#include <esp_err.h>
#include <esp_log.h>
#include <esp_netif.h>
#include <esp_now.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/idf_additions.h>
#include <freertos/task.h>
#include <nvs_flash.h>

namespace {
constexpr char kTag[]{"Receiver"};

using LightDriver = light_pwm::Driver<light_pwm::RgbwPins{
  .red = GPIO_NUM_4,
  .green = GPIO_NUM_5,
  .blue = GPIO_NUM_6,
  .white = GPIO_NUM_7,
}>;

constexpr auto kPowerCycleWindow{pdMS_TO_TICKS(3000)};

enum class MaintenanceReason {
  PowerCycle,
  StorageFailure,
  HardwareFailure,
};

constexpr char kMaintenancePassword[]{"REPLACE_WITH_PASSWORD"};

groups::Membership membership;

esp_raii::Queue<espnow::ReceivedPacket, 8> rx_queue;
TaskHandle_t application_task{nullptr};

void HandleReceivedPacket(
  const esp_now_recv_info_t* info,
  const std::uint8_t* data,
  int len
) noexcept {
  if (!data || len < static_cast<int>(protocol::kHeaderLength)) {
    return;
  }

  const auto group_id{protocol::ExtractGroupId(
    std::span<const std::uint8_t, protocol::kHeaderLength>{
      data,
      protocol::kHeaderLength
    }
  )};

  if (group_id != protocol::kNoGroup && !membership.contains(group_id)) {
    return;
  }

  espnow::ReceivedPacket packet{};

  if (!espnow::CopyReceivedPacket(info, data, len, packet)) {
    return;
  }

  if (!rx_queue.Send(packet)) {
    return;
  }
}

void HandleSentPacket(
  const esp_now_send_info_t*,
  esp_now_send_status_t status
) noexcept {
  [[maybe_unused]] const auto result{xTaskNotify(
    application_task,
    static_cast<std::uint32_t>(status),
    eSetValueWithoutOverwrite
  )};

  assert(result == pdPASS);
}

void SendResponse(
  espnow::MacAddressView source,
  protocol::PacketId id,
  protocol::CommandId status
) {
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

void ProcessReceivedPacket(
  light::Engine& engine,
  const espnow::ReceivedPacket& packet
) {
  using protocol::CommandId;

  const auto bytes{packet.payload()};

  if (bytes.size() < protocol::kHeaderLength) {
    return;
  }

  const auto header{
    protocol::DecodeHeader(bytes.first<protocol::kHeaderLength>())
  };

  if (!header) {
    return;
  }

  const auto payload{bytes.subspan<protocol::kHeaderLength>()};
  const auto id{header->packet_id};

  switch (header->command_id) {
    case CommandId::PING:
      SendResponse(
        packet.source,
        id,
        protocol::Ping::Decode(payload) ? CommandId::RESPONSE_OK
                                        : CommandId::RESPONSE_INVALID_PAYLOAD
      );
      break;

    case CommandId::LIGHT_SET: {
      const auto command{protocol::LightSet::Decode(payload)};

      if (!command) {
        SendResponse(packet.source, id, CommandId::RESPONSE_INVALID_PAYLOAD);
        return;
      }

      engine.Set(command->mask, command->state);

      const auto state{engine.StateAt(esp_timer_get_time())};

      if (const auto result{LightDriver::Write(state)}; result != ESP_OK) {
        ESP_LOGE(kTag, "PWM update failed: %s", esp_err_to_name(result));
        return;
      }

      ESP_LOGI(
        kTag,
        "R=%u G=%u B=%u W=%u T=%u K BRI=%u",
        static_cast<unsigned>(state.red),
        static_cast<unsigned>(state.green),
        static_cast<unsigned>(state.blue),
        static_cast<unsigned>(state.white),
        static_cast<unsigned>(state.temperature),
        static_cast<unsigned>(state.brightness)
      );

      break;
    }

    case CommandId::GET_STATE:
    case CommandId::GET_CONFIG:
    case CommandId::GET_INFO:
    case CommandId::LIGHT_FADE_TO:
    case CommandId::LIGHT_FADE_FROM_TO:
      SendResponse(packet.source, id, CommandId::RESPONSE_UNSUPPORTED);
      break;

    default:
      break;
  }
}

void ApplicationTask(void*) {
  espnow::ReceivedPacket packet{};
  light::Engine engine{};

  while (true) {
    if (!rx_queue.Receive(packet)) {
      continue;
    }

    ProcessReceivedPacket(engine, packet);
  }
}

void StartNormalOperation() {
  ESP_LOGI(kTag, "Starting normal operation");

  ESP_ERROR_CHECK(esp_netif_init());

  espnow::InitWifi();
  espnow::InitEspNow();

  rx_queue.Init();

  ESP_ERROR_CHECK(esp_now_register_send_cb(HandleSentPacket));

  if (xTaskCreatePinnedToCore(
        ApplicationTask,
        "ApplicationTask",
        4096,
        nullptr,
        6,
        &application_task,
        0
      ) != pdPASS) {
    std::abort();
  }

  ESP_ERROR_CHECK(esp_now_register_recv_cb(HandleReceivedPacket));

  ESP_ERROR_CHECK(ota::ConfirmFirmware());
}

std::optional<MaintenanceReason> InitializeReceiver() {
  const auto pwm_result{LightDriver::Init()};

  if (pwm_result != ESP_OK) {
    ESP_LOGE(
      kTag,
      "PWM initialization failed: %s",
      esp_err_to_name(pwm_result)
    );
  }

  if (const auto result{nvs_flash_init()}; result != ESP_OK) {
    ESP_LOGE(kTag, "NVS initialization failed: %s", esp_err_to_name(result));

    return MaintenanceReason::StorageFailure;
  }

  if (pwm_result != ESP_OK) {
    return MaintenanceReason::HardwareFailure;
  }

  const auto result{maintenance::RegisterPowerCycle()};

  if (!result) {
    ESP_LOGE(
      kTag,
      "Power cycle registration failed: %s",
      esp_err_to_name(result.error())
    );

    return MaintenanceReason::StorageFailure;
  }

  if (*result) {
    return MaintenanceReason::PowerCycle;
  }

  if (const auto result{membership.Load()}; result != ESP_OK) {
    ESP_LOGE(kTag, "Failed to load groups: %s", esp_err_to_name(result));

    return MaintenanceReason::StorageFailure;
  }

  return std::nullopt;
}

void StartMaintenance(MaintenanceReason reason) {
  ESP_LOGI(kTag, "Starting maintenance mode");

  if (const auto result{maintenance::Start(kMaintenancePassword)};
      result != ESP_OK) {
    ESP_LOGE(kTag, "Maintenance startup failed: %s", esp_err_to_name(result));
    return;
  }

  if (reason != MaintenanceReason::PowerCycle) {
    ESP_LOGW(kTag, "Skipping firmware confirmation");
    return;
  }

  if (const auto result{ota::ConfirmFirmware()}; result != ESP_OK) {
    ESP_LOGE(kTag, "Firmware confirmation failed: %s", esp_err_to_name(result));
  }
}

}  // namespace

extern "C" void app_main() {
  auto start_tick{xTaskGetTickCount()};

  ESP_LOGI(kTag, "Application starting");

  if (const auto maintenance_reason{InitializeReceiver()}) {
    StartMaintenance(*maintenance_reason);
    return;
  }

  StartNormalOperation();

  xTaskDelayUntil(&start_tick, kPowerCycleWindow);

  if (const auto result{maintenance::ResetPowerCycleCount()};
      result != ESP_OK) {
    ESP_LOGE(
      kTag,
      "Failed to reset power cycle count: %s",
      esp_err_to_name(result)
    );
  }
}
