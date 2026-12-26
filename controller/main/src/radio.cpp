#include "controller/radio.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <span>
#include <variant>

#include <esp_err.h>
#include <esp_log.h>
#include <esp_netif.h>
#include <esp_now.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "espnow.hpp"
#include "protocol.hpp"
#include "queue.hpp"

namespace controller::radio {
namespace {

constexpr char kTag[]{"Radio"};
using Address = espnow::MacAddress;

struct Reply {
  Address source;
  protocol::PacketId id;
};

esp_raii::Queue<Reply, kReplyDepth> replies;
esp_raii::Queue<bool, 1> sent;

enum class State { Idle, Single, All, Fault };

Address peer_address{};
State state{State::Idle};
protocol::PacketId packet_id{0xAC00};
std::atomic<bool> overflow{};

void OnSent(const esp_now_send_info_t*, esp_now_send_status_t status) noexcept {
  (void)sent.Send(status == ESP_NOW_SEND_SUCCESS);
}

void OnReceive(
  const esp_now_recv_info_t* info, const std::uint8_t* data, int length
) noexcept {
  espnow::ReceivedPacket packet{};
  if (!espnow::CopyReceivedPacket(info, data, length, packet) ||
      packet.size != protocol::kHeaderLength) {
    return;
  }
  const auto header{
    protocol::DecodeHeader(packet.payload().first<protocol::kHeaderLength>())
  };
  if (header && header->command_id == protocol::CommandId::ResponseOk) {
    if (!replies.Send({packet.source, header->packet_id})) {
      overflow.store(true);
    }
  }
}

template <protocol::Command T>
[[nodiscard]] bool Transmit(const Address& address, const T& command) {
  std::array<std::uint8_t, espnow::kMaxPayloadSize> buffer{};
  const auto size{
    protocol::EncodePacket(buffer, ++packet_id, protocol::kNoGroup, command)
  };
  if (esp_now_send(address.data(), buffer.data(), size) != ESP_OK) {
    ESP_LOGE(kTag, "Cannot send packet");
    return false;
  }
  bool ok{};
  if (!sent.Receive(ok, pdMS_TO_TICKS(1000))) {
    // A late callback cannot be assigned to a subsequent command.
    state = State::Fault;
    ESP_LOGE(kTag, "Missing send callback. Reset S3.");
    return false;
  }
  if (!ok) {
    ESP_LOGE(kTag, "Transmission failed");
  }
  return ok;
}

}  // namespace

void Init() {
  ESP_ERROR_CHECK(esp_netif_init());
  espnow::InitWifi();
  espnow::InitEspNow();
  replies.Init();
  sent.Init();
  ESP_ERROR_CHECK(esp_now_register_send_cb(OnSent));
  ESP_ERROR_CHECK(esp_now_register_recv_cb(OnReceive));
}

bool HasTarget(Target target) noexcept {
  return state == (target == Target::All ? State::All : State::Single);
}

bool Send(Target target, const protocol::LightCommand& command) {
  if (!HasTarget(target)) {
    return false;
  }
  const auto& address{
    target == Target::All ? espnow::kBroadcastMac : peer_address
  };
  return std::visit(
    [&address](const auto& value) { return Transmit(address, value); }, command
  );
}

std::optional<Discovery> Discover(Target target) {
  if (state == State::Fault) {
    ESP_LOGE(kTag, "Reset S3 before retrying");
    return {};
  }
  if (state == State::Single) {
    if (esp_now_del_peer(peer_address.data()) != ESP_OK) {
      state = State::Fault;
      ESP_LOGE(kTag, "Cannot remove peer. Reset S3.");
      return {};
    }
  }
  state = State::Idle;
  Reply reply{};
  for (unsigned i{}; i < kReplyDepth && replies.Receive(reply, 0); ++i) {
    // Drop replies left over from an earlier discovery.
  }
  overflow.store(false);
  if (!Transmit(espnow::kBroadcastMac, protocol::Ping{})) {
    return {};
  }
  vTaskDelay(pdMS_TO_TICKS(600));
  Discovery result{};
  std::array<Address, kReplyDepth> sources{};
  for (unsigned i{}; i < kReplyDepth && replies.Receive(reply, 0); ++i) {
    if (reply.id != packet_id) {
      continue;
    }
    const auto seen{std::span{sources}.first(result.count)};
    if (std::ranges::find(seen, reply.source) != seen.end()) {
      continue;
    }
    const auto& mac{reply.source};
    sources[result.count] = mac;
    result.suffixes[result.count++] = (std::uint32_t{mac[3]} << 16) |
                                      (std::uint32_t{mac[4]} << 8) | mac[5];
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
    state = State::All;
    return result;
  }
  if (result.count != 1) {
    ESP_LOGW(kTag, "Multiple receivers. No target selected.");
    return {};
  }
  peer_address = sources.front();
  esp_now_peer_info_t peer{};
  peer.ifidx = WIFI_IF_STA;
  std::ranges::copy(peer_address, peer.peer_addr);
  if (esp_now_add_peer(&peer) != ESP_OK) {
    ESP_LOGE(kTag, "Cannot register target");
    return {};
  }
  state = State::Single;
  return result;
}

}  // namespace controller::radio
