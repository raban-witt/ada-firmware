#include "controller/radio.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <span>
#include <variant>

#include <esp_check.h>
#include <esp_err.h>
#include <esp_log.h>
#include <esp_netif.h>
#include <esp_now.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "espnow.hpp"
#include "protocol/get.hpp"
#include "protocol/go.hpp"
#include "protocol/header.hpp"
#include "protocol/packet.hpp"
#include "queue.hpp"

namespace controller {
namespace {

constexpr char kTag[]{"Radio"};
constexpr auto kSendTimeout{pdMS_TO_TICKS(1000)};
constexpr auto kDiscoveryTimeout{pdMS_TO_TICKS(600)};

esp_raii::Queue<Reply, kReplyDepth> reply_queue;
esp_raii::Queue<bool, 1> send_queue;

std::atomic<bool> overflow{};

void OnSent(const esp_now_send_info_t*, esp_now_send_status_t status) noexcept {
  (void)send_queue.Send(status == ESP_NOW_SEND_SUCCESS);
}

void OnReceive(
  const esp_now_recv_info_t* info,
  const std::uint8_t* data,
  int length
) noexcept {
  const auto received_at{timing::Now()};

  if (!info || !info->src_addr || !data ||
      length != static_cast<int>(protocol::kHeaderLength)) {
    return;
  }

  const auto header{
    protocol::DecodeHeader(protocol::HeaderView{data, protocol::kHeaderLength})
  };

  if (!header || !protocol::IsResponse(header->command_id)) {
    return;
  }

  espnow::MacAddress source{};
  std::copy_n(info->src_addr, source.size(), source.begin());

  if (!reply_queue.Send(
        {source, header->packet_id, header->command_id, received_at}
      )) {
    overflow.store(true);
  }
}

}  // namespace

template <protocol::Command T>
SendResult Radio::Transmit(const Address& address, const T& command) {
  static_assert(protocol::kPacketLength<T> <= espnow::kMaxPayloadSize);

  const auto id{++last_packet_id_};
  std::array<std::uint8_t, protocol::kPacketLength<T>> buffer{};
  const auto size{
    protocol::EncodePacket(buffer, id, protocol::kNoGroup, command)
  };
  if (const auto result{esp_now_send(address.data(), buffer.data(), size)};
      result != ESP_OK) {
    ESP_LOGE(kTag, "Cannot send packet: %s", esp_err_to_name(result));
    return std::unexpected{SendError::Retryable};
  }

  bool success{};
  if (!send_queue.Receive(success, kSendTimeout)) {
    // A late callback cannot be assigned to a subsequent command.
    state_ = State::Fault;
    ESP_LOGE(kTag, "Missing send callback. Reset S3.");
    return std::unexpected{SendError::Fault};
  }

  if (!success) {
    ESP_LOGE(kTag, "Transmission failed");
    return std::unexpected{SendError::Retryable};
  }

  return id;
}

esp_err_t Radio::Initialize() noexcept {
  ESP_RETURN_ON_ERROR(reply_queue.Init(), kTag, "Reply queue init failed");
  ESP_RETURN_ON_ERROR(send_queue.Init(), kTag, "Send queue init failed");
  ESP_RETURN_ON_ERROR(esp_netif_init(), kTag, "Network init failed");
  ESP_RETURN_ON_ERROR(espnow::InitWifi(), kTag, "Wi-Fi setup failed");
  ESP_RETURN_ON_ERROR(espnow::InitEspNow(), kTag, "ESP-NOW setup failed");
  ESP_RETURN_ON_ERROR(
    esp_now_register_send_cb(OnSent), kTag, "Send callback registration failed"
  );
  return esp_now_register_recv_cb(OnReceive);
}

bool Radio::Receive(Reply& reply) noexcept {
  return reply_queue.Receive(reply, 0);
}

SendResult Radio::Send(const protocol::Prepare& prepare) {
  if (!HasTarget(Target::Single)) {
    return std::unexpected{SendError::Fault};
  }
  return Transmit(peer_address_, prepare);
}

bool Radio::BroadcastGo(protocol::CueKey key) {
  if (!HasTarget(Target::Single)) {
    return false;
  }
  const protocol::Go go{key};
  const auto first{Transmit(espnow::kBroadcastMac, go)};
  if (!first && first.error() == SendError::Fault) {
    return false;
  }
  // Always send the redundant GO, even if the first one succeeded.
  const auto second{Transmit(espnow::kBroadcastMac, go)};
  return first || second;
}

bool Radio::Send(Target target, const protocol::LightCommand& command) {
  if (!HasTarget(target)) {
    return false;
  }
  const auto& address{
    target == Target::All ? espnow::kBroadcastMac : peer_address_
  };
  return std::visit(
    [this, &address](const auto& value) {
      return Transmit(address, value).has_value();
    },
    command
  );
}

std::optional<Discovery> Radio::Discover(Target target) {
  if (state_ == State::Fault) {
    ESP_LOGE(kTag, "Reset S3 before retrying");
    return {};
  }
  if (state_ == State::Single) {
    if (esp_now_del_peer(peer_address_.data()) != ESP_OK) {
      state_ = State::Fault;
      ESP_LOGE(kTag, "Cannot remove peer. Reset S3.");
      return {};
    }
  }
  state_ = State::Idle;
  Reply reply{};
  for (std::size_t i{}; i < kReplyDepth && Receive(reply); ++i) {
    // Drop replies left over from an earlier discovery.
  }
  overflow.store(false);
  const auto ping{Transmit(espnow::kBroadcastMac, protocol::Ping{})};
  if (!ping) {
    return {};
  }
  vTaskDelay(kDiscoveryTimeout);
  Discovery result{};
  std::array<Address, kReplyDepth> sources{};
  for (std::size_t i{}; i < kReplyDepth && Receive(reply); ++i) {
    if (reply.packet_id != *ping ||
        reply.status != protocol::CommandId::ResponseOk) {
      continue;
    }
    const auto seen{std::span{sources}.first(result.count)};
    if (std::ranges::find(seen, reply.source) != seen.end()) {
      continue;
    }
    const auto& mac{reply.source};
    sources[result.count] = mac;
    result.suffixes[result.count++] =
      (std::uint32_t{mac[3]} << 16) | (std::uint32_t{mac[4]} << 8) | mac[5];
  }
  if (overflow.load()) {
    ESP_LOGW(kTag, "Reply queue overflow. No target selected.");
    return {};
  }
  if (result.count == 0) {
    ESP_LOGW(kTag, "No PING reply. Light commands locked.");
    return {};
  }
  if (target == Target::All) {
    // The broadcast peer is registered at startup. Replies are diagnostic.
    state_ = State::All;
    return result;
  }
  if (result.count != 1) {
    ESP_LOGW(kTag, "Multiple receivers. No target selected.");
    return {};
  }
  peer_address_ = sources.front();
  esp_now_peer_info_t peer{};
  peer.ifidx = WIFI_IF_STA;
  std::ranges::copy(peer_address_, peer.peer_addr);
  if (esp_now_add_peer(&peer) != ESP_OK) {
    ESP_LOGE(kTag, "Cannot register target");
    return {};
  }
  state_ = State::Single;
  return result;
}

}  // namespace controller
