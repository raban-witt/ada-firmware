#include "application.hpp"

#include <algorithm>
#include <atomic>
#include <cassert>
#include <cstdint>
#include <chrono>
#include <expected>
#include <optional>
#include <span>

#include <esp_check.h>
#include <esp_log.h>
#include <esp_netif.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/idf_additions.h>
#include <freertos/task.h>

#include "cue_slot.hpp"
#include "espnow.hpp"
#include "espnow/addressed_prepare.hpp"
#include "groups/membership.hpp"
#include "groups/storage.hpp"
#include "output.hpp"
#include "protocol.hpp"
#include "queue.hpp"
#include "reply_sender.hpp"
#include "stats_store.hpp"
#include "timing/time.hpp"

namespace application {
namespace {

constexpr char kTag[]{"Application"};

using receiver::ReplyError;
using receiver::ReplyResult;

receiver::ReplySender reply_sender;

using receiver::Stats;
using receiver::StatsStore;

struct Reception {
  espnow::ReceivedPacket packet;
  timing::LocalTime received_at;
};

#if defined(ADA_RECEIVER_ATHOM)
constexpr auto kInterface{WIFI_IF_AP};
#else
constexpr auto kInterface{WIFI_IF_STA};
#endif

espnow::MacAddress local_address{};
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

  const auto header{protocol::DecodeHeader(
    protocol::HeaderView{data, protocol::kHeaderLength}
  )};
  if (!header || (header->group_id != protocol::kNoGroup &&
                  !membership.Contains(header->group_id))) {
    return;
  }

  Reception reception{.packet = {}, .received_at = received_at};

  if (!espnow::CopyReceivedPacket(info, data, len, reception.packet)) {
    return;
  }

  const auto& packet{reception.packet};
  const bool prepare{header->command_id == protocol::CommandId::AddressedPrepare};
  if (prepare &&
      !espnow::AddressedPrepare::IsFor(
        packet.destination, packet.payload().subspan<protocol::kHeaderLength>(),
        local_address
      )) {
    return;
  }

  const bool go{header->command_id == protocol::CommandId::Go};
  if (prepare) {
    std::optional<std::int8_t> dbm;
    if (info->rx_ctrl) {
      dbm = static_cast<std::int8_t>(info->rx_ctrl->rssi);
    }
    StatsStore::Update([&](Stats& stats) {
      receiver::RecordReception(stats.prepare, dbm);
    });
  } else if (go) {
    StatsStore::Update([](Stats& stats) { ++stats.go.received; });
  }
  if (!rx_queue.Send(reception, 0)) {
    if (prepare || go) {
      StatsStore::Update([&](Stats& stats) {
        if (prepare) {
          ++stats.prepare.queue_dropped;
        } else {
          ++stats.go.queue_dropped;
        }
      });
    }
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

[[nodiscard]] ReplyResult WaitForCallback(std::chrono::milliseconds timeout) noexcept {
  std::uint32_t status{};
  if (xTaskNotifyWait(0, 0, &status, pdMS_TO_TICKS(timeout.count())) != pdTRUE) {
    return std::unexpected{ReplyError::Timeout};
  }
  if (status != ESP_NOW_SEND_SUCCESS) {
    return std::unexpected{ReplyError::Delivery};
  }
  return {};
}

ReplyResult SubmitResponse(
  espnow::MacAddressView source,
  protocol::PacketId id,
  protocol::CommandId status
) noexcept {
  if (!esp_now_is_peer_exist(source.data())) {
    esp_now_peer_info_t peer{};
    peer.channel = 0;
    peer.ifidx = kInterface;
    peer.encrypt = false;

    std::ranges::copy(source, peer.peer_addr);

    const auto result{esp_now_add_peer(&peer)};

    if (result != ESP_OK) {
      ESP_LOGE(kTag, "Cannot add peer: %s", esp_err_to_name(result));
      return std::unexpected{ReplyError::Peer};
    }
  }

  const auto response{protocol::EncodeResponse(id, status)};
  const auto result{esp_now_send(source.data(), response.data(), response.size())};
  if (result != ESP_OK) {
    ESP_LOGE(kTag, "Send failed: %s", esp_err_to_name(result));
    return std::unexpected{ReplyError::Send};
  }
  return {};
}

ReplyResult SendResponse(
  espnow::MacAddressView source,
  protocol::PacketId id,
  protocol::CommandId status
) {
  const auto result{reply_sender.Send(
    [&] { return SubmitResponse(source, id, status); }, WaitForCallback
  )};
  if (result == std::unexpected{ReplyError::Timeout}) {
    ESP_LOGE(kTag, "Send callback missing. Replies suspended until callback or reset");
  } else if (result == std::unexpected{ReplyError::Delivery}) {
    ESP_LOGE(kTag, "Response delivery failed");
  }
  return result;
}

void HandleOutputCommand(
  const Reception& reception,
  protocol::PacketId id,
  espnow::PayloadView payload
) {
  const auto command{protocol::LightUpdate::Decode(payload)};

  if (!command) {
    SendResponse(
      reception.packet.source,
      id,
      protocol::CommandId::ResponseInvalidPayload
    );
    return;
  }

  if (!output::Submit({
        .update = command->update,
        .received_at = reception.received_at,
      })) {
    ESP_LOGW(kTag, "Output queue full, dropped update");
  }
}

// Owned exclusively by ApplicationTask. A reboot releases the binding.
receiver::CueSlot cue_slot;
std::optional<espnow::MacAddress> cue_controller;

void HandlePrepare(
  const Reception& reception,
  const protocol::HeaderDescriptor& header,
  espnow::PayloadView payload
) {
  using protocol::CommandId;
  using receiver::PrepareResult;
  const auto started{timing::Now()};
  const auto& packet{reception.packet};
  // HandleReceivedPacket already checked the broadcast and target MAC.
  const auto reply{[&](CommandId status, PrepareResult result = PrepareResult::Conflict) {
    const auto processed{timing::Now()};
    StatsStore::Update([&](Stats& stats) {
      receiver::RecordPrepare(
        stats.prepare, result, started - reception.received_at, processed - started
      );
    });

    const auto sending{timing::Now()};
    const auto outcome{SendResponse(packet.source, header.packet_id, status)};
    const auto elapsed{timing::Now() - sending};
    StatsStore::Update([&](Stats& stats) {
      receiver::RecordReply(stats.prepare, outcome, elapsed);
    });
  }};
  if (header.group_id != protocol::kNoGroup) {
    reply(CommandId::ResponseUnsupported);
    return;
  }

  const auto command{espnow::AddressedPrepare::Decode(payload)};
  if (!command) {
    reply(CommandId::ResponseInvalidPayload);
    return;
  }
  if (cue_controller && *cue_controller != packet.source) {
    reply(CommandId::ResponseConflict);
    return;
  }

  const auto& prepare{command->prepare};
  const auto result{cue_slot.Prepare(prepare.key, prepare.update)};
  if (result == receiver::PrepareResult::Conflict) {
    reply(CommandId::ResponseConflict);
    return;
  }
  cue_controller = packet.source;
  reply(CommandId::ResponseOk, result);
}

void HandleGo(
  const Reception& reception,
  espnow::PayloadView payload
) {
  const auto command{protocol::Go::Decode(payload)};
  if (!command || (cue_controller && *cue_controller != reception.packet.source)) {
    StatsStore::Update([](Stats& stats) { ++stats.go.rejected; });
    return;
  }
  // With no accepted Prepare the slot is empty, even for a valid GO.
  const auto result{receiver::DispatchGo(
    cue_slot, command->key, [&](const light::Update& update) {
      return output::Submit({update, reception.received_at, command->key});
    }
  )};
  if (!result) {
    StatsStore::Update([&](Stats& stats) {
      receiver::RecordGoError(stats.go, result.error());
    });
    if (result.error() == receiver::GoError::OutputFull) {
      ESP_LOGW(kTag, "Output queue full, retained prepared cue");
    }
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

    case CommandId::LightUpdate:
      HandleOutputCommand(reception, id, payload);
      break;

    case CommandId::AddressedPrepare:
      HandlePrepare(reception, *header, payload);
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
  // The maintenance AP already owns the event loop and sets the ESP-NOW channel.
  // Replies use unicast peers added on demand by SendResponse().
  ESP_RETURN_ON_ERROR(esp_now_init(), kTag, "ESP-NOW init failed");
#else
  ESP_RETURN_ON_ERROR(esp_netif_init(), kTag, "Network init failed");
  ESP_RETURN_ON_ERROR(espnow::InitWifi(), kTag, "Wi-Fi setup failed");
  ESP_RETURN_ON_ERROR(espnow::InitEspNow(), kTag, "ESP-NOW setup failed");
#endif

  ESP_RETURN_ON_ERROR(
    esp_wifi_get_mac(kInterface, local_address.data()), kTag, "Cannot read receiver MAC"
  );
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
