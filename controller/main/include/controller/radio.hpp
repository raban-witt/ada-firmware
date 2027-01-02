#pragma once

#include <algorithm>
#include <array>
#include <cassert>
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
#include "light/parameter.hpp"
#include "light/update.hpp"
#include "protocol/cue_key.hpp"
#include "protocol/direct.hpp"
#include "protocol/go.hpp"
#include "protocol/header.hpp"
#include "protocol/packet.hpp"
#include "protocol/ping.hpp"
#include "protocol/prepare.hpp"

namespace controller {

enum class SendError {
  Invalid,  // Reject this command without retrying.
  Retryable,
  Fault
};

using SendResult = std::expected<protocol::PacketId, SendError>;

inline constexpr std::size_t kReplyDepth{8};

enum class Target {
  Single,
  All
};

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
  { T::Send(address, payload) } -> std::same_as<std::expected<void, SendError>>;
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

  [[nodiscard]] static SendResult Send(
    const espnow::MacAddress& address,
    std::uint8_t group_id,
    const light::Update& update
  ) {
    if (update.mask() == light::Parameter::None ||
        !IsValidTarget(address, group_id)) {
      return std::unexpected{SendError::Invalid};
    }

    return Transmit(address, protocol::Direct{update}, group_id);
  }

  [[nodiscard]] static SendResult
  Send(const espnow::MacAddress& address, const protocol::Prepare& prepare) {
    return Transmit(
      espnow::kBroadcastMac,
      espnow::AddressedPrepare{address, prepare}
    );
  }

  [[nodiscard]] static std::expected<void, SendError> BroadcastGo(
    protocol::CueKey key
  ) {
    const protocol::Go go{key};
    constexpr unsigned kGoCopies{3};

    bool sent{};

    for (unsigned i{}; i < kGoCopies; ++i) {
      const auto result{Transmit(espnow::kBroadcastMac, go)};

      if (result) {
        sent = true;
      } else if (result.error() != SendError::Retryable) {
        return std::unexpected{result.error()};
      }
    }

    if (!sent) {
      return std::unexpected{SendError::Retryable};
    }

    return {};
  }

  [[nodiscard]] static bool Receive(Reply& reply) noexcept {
    return IsOperational() && Transport::Receive(reply);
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

  template <protocol::Command T>
  [[nodiscard]] static SendResult Transmit(
    const espnow::MacAddress& address,
    const T& command,
    std::uint8_t group_id = protocol::kNoGroup
  ) {
    if (!IsOperational()) {
      return std::unexpected{SendError::Fault};
    }

    const auto id{static_cast<protocol::PacketId>(last_packet_id_ + 1)};
    std::array<std::uint8_t, espnow::kMaxPayloadSize> packet{};
    const auto size{protocol::EncodePacket(packet, id, group_id, command)};

    if (!size) {
      return std::unexpected{SendError::Invalid};
    }

    // Reject invalid commands before switching peers or consuming an ID.
    if (address != espnow::kBroadcastMac) {
      if (const auto peer{EnsurePeer(address)}; !peer) {
        return std::unexpected{peer.error()};
      }
    }

    last_packet_id_ = id;

    const auto result{Transport::Send(address, std::span{packet}.first(*size))};

    if (!result) {
      if (result.error() == SendError::Fault) {
        state_ = State::Fault;
      }

      return std::unexpected{result.error()};
    }

    return id;
  }

  // The permanent broadcast peer is independent of this one unicast slot.
  [[nodiscard]] static std::expected<void, SendError> EnsurePeer(
    const espnow::MacAddress& address
  ) {
    assert(espnow::IsUnicast(address));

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

  inline static State state_{State::Uninitialized};
  inline static std::optional<espnow::MacAddress> active_peer_;
  inline static protocol::PacketId last_packet_id_{0xAC00};
};

}  // namespace controller
