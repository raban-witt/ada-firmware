#include "application.hpp"

#include <algorithm>
#include <atomic>
#include <cassert>
#include <cstdint>
#include <cstdlib>
#include <span>

#include <esp_log.h>
#include <esp_netif.h>
#include <esp_now.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/idf_additions.h>
#include <freertos/task.h>

#include "espnow.hpp"
#include "groups.hpp"
#include "light/engine.hpp"
#include "light_pwm.hpp"
#include "protocol.hpp"
#include "queue.hpp"

namespace application {
namespace {

constexpr char kTag[]{"Application"};

using LightDriver = light_pwm::Driver<light_pwm::RgbwPins{
  .red = GPIO_NUM_4,
  .green = GPIO_NUM_5,
  .blue = GPIO_NUM_6,
  .white = GPIO_NUM_7,
}>;

groups::Membership membership;

esp_raii::Queue<espnow::ReceivedPacket, 8> rx_queue;
TaskHandle_t application_task{nullptr};

std::atomic<std::uint32_t> rx_overflows{};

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

  if (group_id != protocol::kNoGroup && !membership.Contains(group_id)) {
    return;
  }

  espnow::ReceivedPacket packet{};

  if (!espnow::CopyReceivedPacket(info, data, len, packet)) {
    return;
  }

  if (!rx_queue.Send(packet, 0)) {
    rx_overflows.fetch_add(1, std::memory_order_relaxed);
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

[[nodiscard]] esp_err_t SendAndWait(
  espnow::MacAddressView destination,
  espnow::PayloadView payload
) noexcept {
  const auto result{
    esp_now_send(destination.data(), payload.data(), payload.size())
  };

  if (result != ESP_OK) {
    return result;
  }

  std::uint32_t status{};

  if (xTaskNotifyWait(0, 0, &status, portMAX_DELAY) != pdTRUE) {
    std::abort();
  }

  return status == ESP_NOW_SEND_SUCCESS ? ESP_OK : ESP_FAIL;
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
  const auto result{SendAndWait(source, response)};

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
    case CommandId::Ping:
      SendResponse(
        packet.source,
        id,
        protocol::Ping::Decode(payload) ? CommandId::ResponseOk
                                        : CommandId::ResponseInvalidPayload
      );
      break;

    case CommandId::LightSet: {
      const auto command{protocol::LightSet::Decode(payload)};

      if (!command) {
        SendResponse(packet.source, id, CommandId::ResponseInvalidPayload);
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

    case CommandId::GetState:
    case CommandId::GetConfig:
    case CommandId::GetInfo:
    case CommandId::LightFadeTo:
    case CommandId::LightFadeFromTo:
      SendResponse(packet.source, id, CommandId::ResponseUnsupported);
      break;

    default:
      break;
  }
}

void ApplicationTask(void*) {
  constexpr auto report_interval{pdMS_TO_TICKS(1000)};

  espnow::ReceivedPacket packet{};
  light::Engine engine{};

  std::uint32_t reported_overflows{};
  auto last_report{xTaskGetTickCount() - report_interval};

  while (true) {
    if (!rx_queue.Receive(packet)) {
      continue;
    }

    const auto overflows{rx_overflows.load(std::memory_order_relaxed)};

    if (overflows != reported_overflows) {
      const auto now{xTaskGetTickCount()};

      if (now - last_report >= report_interval) {
        ESP_LOGW(
          kTag,
          "RX queue overflow: %u packets dropped (total: %u)",
          static_cast<unsigned>(overflows - reported_overflows),
          static_cast<unsigned>(overflows)
        );

        reported_overflows = overflows;
        last_report = now;
      }
    }

    ProcessReceivedPacket(engine, packet);
  }
}

}  // namespace

esp_err_t InitPwm() {
  return LightDriver::Init();
}

void Start() {
  ESP_ERROR_CHECK(membership.Load());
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
}

}  // namespace application
