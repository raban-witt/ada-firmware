#pragma once

#include <algorithm>
#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>

#include <esp_err.h>

#include "controller/direct.hpp"
#include "controller/reply.hpp"
#include "espnow/addressed_prepare.hpp"
#include "espnow/types.hpp"
#include "protocol/get.hpp"
#include "protocol/go.hpp"
#include "protocol/light_update.hpp"
#include "protocol/packet.hpp"
#include "protocol/prepare.hpp"

namespace controller {

enum class Target {
  Single,
  All
};

enum class SendError {
  Retryable,
  Fault
};

using SendResult = std::expected<protocol::PacketId, SendError>;

inline constexpr std::size_t kReplyDepth{8};

struct Discovery {
  std::array<espnow::MacAddress, kReplyDepth> addresses{};
  std::size_t count{};
};

template <typename T>
concept RadioTransport = requires(
  const espnow::MacAddress& address,
  espnow::PayloadView payload,
  Reply& reply
) {
  { T::Init() } -> std::same_as<esp_err_t>;
  { T::AddPeer(address) } -> std::same_as<bool>;
  { T::RemovePeer(address) } -> std::same_as<bool>;
  { T::Send(address, payload) }
    -> std::same_as<std::expected<void, SendError>>;
  { T::Receive(reply) } -> std::same_as<bool>;
  { T::ClearOverflow() } -> std::same_as<void>;
  { T::Overflowed() } -> std::same_as<bool>;
  { T::WaitForReplies() } -> std::same_as<void>;
};

// One caller per transport. A failed initialization requires a reboot.
template <RadioTransport Transport>
class Radio {
 public:
  Radio() = delete;

  [[nodiscard]] static esp_err_t Init() noexcept {
    if (state_ != State::Uninitialized) {
      return ESP_ERR_INVALID_STATE;
    }
    const auto result{Transport::Init()};
    state_ = result == ESP_OK ? State::Ready : State::Fault;
    return result;
  }

  [[nodiscard]] static bool Receive(Reply& reply) noexcept {
    return IsOperational() && Transport::Receive(reply);
  }

  [[nodiscard]] static SendResult Send(
    const espnow::MacAddress& address, const protocol::Prepare& prepare
  ) {
    if (!IsOperational() || !espnow::IsUnicast(address)) {
      return std::unexpected{SendError::Fault};
    }
    return Transmit(espnow::kBroadcastMac, espnow::AddressedPrepare{address, prepare});
  }

  [[nodiscard]] static std::expected<void, SendError> BroadcastGo(
    protocol::CueKey key
  ) {
    if (!IsOperational()) {
      return std::unexpected{SendError::Fault};
    }
    const protocol::Go go{key};
    const auto first{Transmit(espnow::kBroadcastMac, go)};
    if (!first && first.error() == SendError::Fault) {
      return std::unexpected{SendError::Fault};
    }
    // A fatal error takes precedence even if the first GO was sent.
    const auto second{Transmit(espnow::kBroadcastMac, go)};
    if (!second && (!first || second.error() == SendError::Fault)) {
      return std::unexpected{second.error()};
    }
    return {};
  }

  [[nodiscard]] static SendResult Send(const Direct& command) {
    if (!IsOperational() || !IsValid(command)) {
      return std::unexpected{SendError::Fault};
    }
    if (command.address != espnow::kBroadcastMac) {
      if (const auto peer{EnsurePeer(command.address)}; !peer) {
        return std::unexpected{peer.error()};
      }
    }
    return Transmit(
      command.address, protocol::LightUpdate{command.update}, command.group_id
    );
  }

  [[nodiscard]] static std::optional<Discovery> Discover(Target target) {
    if (!IsOperational()) {
      return {};
    }
    Reply reply{};
    for (std::size_t i{}; i < kReplyDepth && Receive(reply); ++i) {
      // Drop replies left over from an earlier discovery.
    }
    Transport::ClearOverflow();
    const auto ping{Transmit(espnow::kBroadcastMac, protocol::Ping{})};
    if (!ping) {
      return {};
    }
    Transport::WaitForReplies();
    Discovery result{};
    for (std::size_t i{}; i < kReplyDepth && Receive(reply); ++i) {
      if (reply.packet_id != *ping ||
          reply.status != protocol::CommandId::ResponseOk) {
        continue;
      }
      const auto seen{std::span{result.addresses}.first(result.count)};
      if (std::ranges::find(seen, reply.source) != seen.end()) {
        continue;
      }
      result.addresses[result.count++] = reply.source;
    }
    if (Transport::Overflowed() || result.count == 0) {
      return {};
    }
    if (target == Target::Single &&
        (result.count != 1 || !espnow::IsUnicast(result.addresses.front()))) {
      return {};
    }
    return result;
  }

 private:
  enum class State {
    Uninitialized,
    Ready,
    Fault
  };

  [[nodiscard]] static bool IsOperational() noexcept {
    return state_ == State::Ready;
  }

  // The permanent broadcast peer is independent of this one unicast slot.
  [[nodiscard]] static std::expected<void, SendError> EnsurePeer(
    const espnow::MacAddress& address
  ) {
    if (!IsOperational() || !espnow::IsUnicast(address)) {
      return std::unexpected{SendError::Fault};
    }
    if (active_peer_ == address) {
      return {};
    }
    if (active_peer_) {
      if (!Transport::RemovePeer(*active_peer_)) {
        // The driver state is uncertain. Never risk adding a second peer.
        state_ = State::Fault;
        return std::unexpected{SendError::Fault};
      }
      active_peer_.reset();
    }
    if (!Transport::AddPeer(address)) {
      return std::unexpected{SendError::Retryable};
    }
    active_peer_ = address;
    return {};
  }

  template <protocol::Command T>
  [[nodiscard]] static SendResult Transmit(
    const espnow::MacAddress& address,
    const T& command,
    std::uint8_t group_id = protocol::kNoGroup
  ) {
    static_assert(protocol::kMaxPacketLength<T> <= espnow::kMaxPayloadSize);

    const auto id{++last_packet_id_};
    std::array<std::uint8_t, protocol::kMaxPacketLength<T>> packet{};
    const auto size{
      protocol::EncodePacket(packet, id, group_id, command)
    };
    if (size == 0) {
      return std::unexpected{SendError::Fault};
    }
    const auto result{Transport::Send(address, std::span{packet}.first(size))};
    if (!result) {
      if (result.error() == SendError::Fault) {
        state_ = State::Fault;
      }
      return std::unexpected{result.error()};
    }
    return id;
  }

  inline static std::optional<espnow::MacAddress> active_peer_;
  inline static State state_{State::Uninitialized};
  inline static protocol::PacketId last_packet_id_{0xAC00};
};

}  // namespace controller
