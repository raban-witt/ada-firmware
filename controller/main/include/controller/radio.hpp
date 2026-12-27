#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>

#include <esp_err.h>

#include "controller/reply.hpp"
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

// One initialized instance per boot, used by a single task.
class Radio {
 private:
  struct ConstructionKey {
    explicit ConstructionKey() = default;
  };

 public:
  // One attempt per boot, even if hardware initialization fails partway.
  [[nodiscard]] static std::expected<Radio, esp_err_t> Create() noexcept;

  // Allow expected to construct Radio in place without exposing the key.
  explicit Radio(ConstructionKey) noexcept {}

  Radio(const Radio&) = delete;
  Radio& operator=(const Radio&) = delete;
  Radio(Radio&&) = delete;
  Radio& operator=(Radio&&) = delete;

  // Each discovery replaces the previous selection.
  [[nodiscard]] std::optional<Discovery> Discover(Target target);

  [[nodiscard]] bool HasTarget(Target target) const noexcept {
    return state_ == (target == Target::All ? State::All : State::Single);
  }

  // Valid only while HasTarget(Target::Single) is true.
  [[nodiscard]] Address selected_peer() const noexcept {
    return peer_address_;
  }

  [[nodiscard]] bool Receive(Reply& reply) noexcept;
  [[nodiscard]] SendResult Send(const protocol::Prepare& prepare);
  [[nodiscard]] bool Send(Target target, const protocol::LightCommand& command);
  [[nodiscard]] bool BroadcastGo(protocol::CueKey key);

 private:
  [[nodiscard]] static esp_err_t Initialize() noexcept;

  enum class State {
    Idle,
    Single,
    All,
    Fault
  };

  template <protocol::Command T>
  [[nodiscard]] SendResult Transmit(const Address& address, const T& command);

  Address peer_address_{};
  State state_{State::Idle};
  protocol::PacketId last_packet_id_{0xAC00};
};

}  // namespace controller
