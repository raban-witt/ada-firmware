#pragma once

#include <algorithm>
#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <variant>

#include <esp_err.h>

#include "controller/reply.hpp"
#include "espnow/types.hpp"
#include "protocol/get.hpp"
#include "protocol/go.hpp"
#include "protocol/light_command.hpp"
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
  std::array<std::uint32_t, kReplyDepth> suffixes{};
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
    state_ = result == ESP_OK ? State::Idle : State::Fault;
    return result;
  }

  [[nodiscard]] static bool HasTarget(Target target) noexcept {
    return state_ == (target == Target::All ? State::All : State::Single);
  }

  // Valid only while HasTarget(Target::Single) is true.
  [[nodiscard]] static espnow::MacAddress selected_peer() noexcept {
    return selected_peer_;
  }

  [[nodiscard]] static bool Receive(Reply& reply) noexcept {
    return IsOperational() && Transport::Receive(reply);
  }

  [[nodiscard]] static SendResult Send(
    const espnow::MacAddress& address, const protocol::Prepare& prepare
  ) {
    if (const auto peer{EnsurePeer(address)}; !peer) {
      return std::unexpected{peer.error()};
    }
    return Transmit(address, prepare);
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

  [[nodiscard]] static bool Send(
    Target target, const protocol::LightCommand& command
  ) {
    if (!HasTarget(target)) {
      return false;
    }
    if (target == Target::Single && !EnsurePeer(selected_peer_)) {
      return false;
    }
    const auto& address{
      target == Target::All ? espnow::kBroadcastMac : selected_peer_
    };
    return std::visit(
      [&address](const auto& value) {
        return Transmit(address, value).has_value();
      },
      command
    );
  }

  [[nodiscard]] static std::optional<Discovery> Discover(Target target) {
    if (!IsOperational()) {
      return {};
    }
    // Discovery changes the manual selection only. Register peers on demand.
    state_ = State::Idle;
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
    std::array<espnow::MacAddress, kReplyDepth> sources{};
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
    if (Transport::Overflowed() || result.count == 0) {
      return {};
    }
    if (target == Target::All) {
      // The broadcast peer is registered at startup. Replies are diagnostic.
      state_ = State::All;
      return result;
    }
    if (result.count != 1 || !IsUnicast(sources.front())) {
      return {};
    }
    selected_peer_ = sources.front();
    state_ = State::Single;
    return result;
  }

 private:
  enum class State {
    Uninitialized,
    Idle,
    Single,
    All,
    Fault
  };

  [[nodiscard]] static bool IsOperational() noexcept {
    return state_ != State::Uninitialized && state_ != State::Fault;
  }

  [[nodiscard]] static constexpr bool IsUnicast(
    const espnow::MacAddress& address
  ) noexcept {
    return address != espnow::MacAddress{} && (address.front() & 1u) == 0;
  }

  // The permanent broadcast peer is independent of this one unicast slot.
  [[nodiscard]] static std::expected<void, SendError> EnsurePeer(
    const espnow::MacAddress& address
  ) {
    if (!IsOperational() || !IsUnicast(address)) {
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
    const espnow::MacAddress& address, const T& command
  ) {
    static_assert(protocol::kPacketLength<T> <= espnow::kMaxPayloadSize);

    const auto id{++last_packet_id_};
    std::array<std::uint8_t, protocol::kPacketLength<T>> packet{};
    const auto size{
      protocol::EncodePacket(packet, id, protocol::kNoGroup, command)
    };
    const auto result{Transport::Send(address, std::span{packet}.first(size))};
    if (!result) {
      if (result.error() == SendError::Fault) {
        state_ = State::Fault;
      }
      return std::unexpected{result.error()};
    }
    return id;
  }

  inline static espnow::MacAddress selected_peer_{};
  inline static std::optional<espnow::MacAddress> active_peer_;
  inline static State state_{State::Uninitialized};
  inline static protocol::PacketId last_packet_id_{0xAC00};
};

}  // namespace controller
