#include "application.hpp"

#include <algorithm>
#include <atomic>
#include <cassert>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <span>

#include <esp_check.h>
#include <esp_log.h>
#include <esp_netif.h>
#include <esp_now.h>
#include <freertos/FreeRTOS.h>
#include <freertos/idf_additions.h>
#include <freertos/task.h>

#include "cue_slot.hpp"
#include "espnow.hpp"
#include "groups/membership.hpp"
#include "groups/storage.hpp"
#include "light/update.hpp"
#include "output.hpp"
#include "protocol.hpp"
#include "queue.hpp"
#include "timing/time.hpp"

namespace application {
namespace {

constexpr char kTag[]{"Application"};

struct Reception {
  espnow::ReceivedPacket packet;
  timing::LocalTime received_at;
};

groups::Membership membership;

esp_raii::Queue<Reception, 8> rx_queue;
TaskHandle_t application_task{nullptr};

std::atomic<std::uint32_t> rx_overflows{};

void HandleReceivedPacket(
  const esp_now_recv_info_t* info,
  const std::uint8_t* data,
  int len
) noexcept {
  // Local callback entry, before filtering, copying and queueing.
  const auto received_at{timing::Now()};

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

  Reception reception{.packet = {}, .received_at = received_at};

  if (!espnow::CopyReceivedPacket(info, data, len, reception.packet)) {
    return;
  }

  if (!rx_queue.Send(reception, 0)) {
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
#if defined(ADA_RECEIVER_ATHOM)
    peer.ifidx = WIFI_IF_AP;
#else
    peer.ifidx = WIFI_IF_STA;
#endif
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

[[nodiscard]] light::Update ToUpdate(
  const protocol::LightSet& command
) noexcept {
  light::Update update{};
  update.Set(command.mask, command.state);
  return update;
}

[[nodiscard]] light::Update ToUpdate(
  const protocol::LightFadeTo& command
) noexcept {
  light::Update update{};
  update.To(command.mask, command.to, command.duration, command.easing);
  return update;
}

[[nodiscard]] light::Update ToUpdate(
  const protocol::LightFadeFromTo& command
) noexcept {
  light::Update update{};
  update.FromTo(
    command.mask,
    command.from,
    command.to,
    command.duration,
    command.easing
  );
  return update;
}

template <protocol::Command T>
void HandleOutputCommand(
  const Reception& reception,
  protocol::PacketId id,
  std::span<const std::uint8_t> payload
) {
  const auto command{T::Decode(payload)};

  if (!command) {
    SendResponse(
      reception.packet.source,
      id,
      protocol::CommandId::ResponseInvalidPayload
    );
    return;
  }

  if (!output::Submit({
        .update = ToUpdate(*command),
        .received_at = reception.received_at,
      })) {
    ESP_LOGW(kTag, "Output queue full, dropped update");
  }
}

// Owned exclusively by ApplicationTask. A reboot releases the binding.
receiver::CueSlot cue_slot;
std::optional<espnow::MacAddress> cue_controller;

void HandlePrepare(
  const espnow::ReceivedPacket& packet,
  const protocol::HeaderDescriptor& header,
  std::span<const std::uint8_t> payload
) {
  using protocol::CommandId;
  // Never send a burst of responses to a broadcast or multicast Prepare.
  if ((packet.destination.front() & 1u) != 0) {
    return;
  }

  const auto reply{[&packet, &header](CommandId status) {
    SendResponse(packet.source, header.packet_id, status);
  }};
  if (header.group_id != protocol::kNoGroup) {
    reply(CommandId::ResponseUnsupported);
    return;
  }

  const auto command{protocol::Prepare::Decode(payload)};
  if (!command) {
    reply(CommandId::ResponseInvalidPayload);
    return;
  }
  if (cue_controller && *cue_controller != packet.source) {
    reply(CommandId::ResponseConflict);
    return;
  }

  const auto result{cue_slot.Prepare(command->key, command->update)};
  if (result == receiver::PrepareResult::Conflict) {
    reply(CommandId::ResponseConflict);
    return;
  }
  cue_controller = packet.source;
  reply(CommandId::ResponseOk);
}

void HandleGo(
  const Reception& reception,
  std::span<const std::uint8_t> payload
) {
  if (!cue_controller || *cue_controller != reception.packet.source) {
    return;
  }
  const auto command{protocol::Go::Decode(payload)};
  if (!command) {
    return;
  }
  const auto* update{cue_slot.Find(command->key)};
  if (!update) {
    return;
  }

  if (output::Submit({*update, reception.received_at})) {
    cue_slot.Consume(command->key);
  } else {
    ESP_LOGW(kTag, "Output queue full, retained prepared cue");
  }
}

void ProcessReceivedPacket(const Reception& reception) {
  using protocol::CommandId;

  const auto& packet{reception.packet};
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

    case CommandId::LightSet:
      HandleOutputCommand<protocol::LightSet>(reception, id, payload);
      break;

    case CommandId::LightFadeTo:
      HandleOutputCommand<protocol::LightFadeTo>(reception, id, payload);
      break;

    case CommandId::LightFadeFromTo:
      HandleOutputCommand<protocol::LightFadeFromTo>(reception, id, payload);
      break;

    case CommandId::Prepare:
      HandlePrepare(packet, *header, payload);
      break;

    case CommandId::Go:
      HandleGo(reception, payload);
      break;

    case CommandId::GetState:
    case CommandId::GetConfig:
    case CommandId::GetInfo:
      SendResponse(packet.source, id, CommandId::ResponseUnsupported);
      break;

    default:
      break;
  }
}

void ApplicationTask(void*) {
  constexpr auto report_interval{pdMS_TO_TICKS(1000)};

  Reception reception{};

  std::uint32_t reported_overflows{};
  auto last_report{xTaskGetTickCount() - report_interval};

  while (true) {
    if (!rx_queue.Receive(reception)) {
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

    ProcessReceivedPacket(reception);
  }
}

}  // namespace

esp_err_t Start() {
  const auto result{groups::storage::Load()};

  if (!result) {
    return result.error();
  }

  membership = *result;

#if defined(ADA_RECEIVER_ATHOM)
  // The maintenance AP already owns the event loop and channel 1.
  // Replies use unicast peers added on demand by SendResponse().
  ESP_RETURN_ON_ERROR(esp_now_init(), kTag, "ESP-NOW init failed");
#else
  ESP_RETURN_ON_ERROR(esp_netif_init(), kTag, "Network init failed");
  ESP_RETURN_ON_ERROR(espnow::InitWifi(), kTag, "Wi-Fi setup failed");
  ESP_RETURN_ON_ERROR(espnow::InitEspNow(), kTag, "ESP-NOW setup failed");
#endif

  ESP_RETURN_ON_ERROR(rx_queue.Init(), kTag, "RX queue init failed");

  ESP_RETURN_ON_ERROR(
    esp_now_register_send_cb(HandleSentPacket), kTag, "Send callback setup failed"
  );

  if (xTaskCreatePinnedToCore(
        ApplicationTask,
        "ApplicationTask",
        4096,
        nullptr,
        6,
        &application_task,
        0
      ) != pdPASS) {
    return ESP_ERR_NO_MEM;
  }

  return esp_now_register_recv_cb(HandleReceivedPacket);
}

}  // namespace application
