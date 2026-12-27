#pragma once

#include <chrono>
#include <optional>

#include "controller/reply.hpp"
#include "espnow/types.hpp"
#include "timing/time.hpp"

namespace controller {

enum class PreparationState {
  Idle,
  Preparing,
  Ready,
  Unconfirmed,
  Failed
};

// One receiver, one outstanding packet at a time.
class Preparation {
 public:
  static constexpr unsigned kMaxAttempts{3};
  static constexpr auto kAckTimeout{std::chrono::milliseconds{50}};

  constexpr Preparation() = default;

  explicit constexpr Preparation(espnow::MacAddress target) noexcept
    : target_{target}, state_{PreparationState::Preparing} {}

  [[nodiscard]] PreparationState state() const noexcept {
    return state_;
  }

  [[nodiscard]] unsigned attempts() const noexcept { return attempts_; }

  [[nodiscard]] std::optional<timing::Duration> latency() const noexcept {
    if (state_ != PreparationState::Ready) {
      return std::nullopt;
    }
    return latency_;
  }

  [[nodiscard]] const espnow::MacAddress& target() const noexcept {
    return target_;
  }

  // The radio serializes sends. ACKs arriving during TX are queued.
  void Sent(protocol::PacketId id, timing::LocalTime now) noexcept {
    pending_packet_id_ = id;
    deadline_ = now + kAckTimeout;
  }

  void HandleReply(const Reply& reply) noexcept {
    if (state_ != PreparationState::Preparing || reply.source != target_ ||
        pending_packet_id_ != reply.packet_id ||
        reply.received_at < first_attempt_ || reply.received_at >= deadline_ ||
        !protocol::IsResponse(reply.status)) {
      return;
    }
    if (reply.status != protocol::CommandId::ResponseOk) {
      state_ = PreparationState::Failed;
      return;
    }
    latency_ = reply.received_at - first_attempt_;
    state_ = PreparationState::Ready;
  }

  // Count each send request, including immediate local failures.
  [[nodiscard]] bool TryStartAttempt(timing::LocalTime now) noexcept {
    if (state_ != PreparationState::Preparing ||
        (pending_packet_id_ && now < deadline_)) {
      return false;
    }
    pending_packet_id_.reset();
    if (attempts_ >= kMaxAttempts) {
      state_ = PreparationState::Unconfirmed;
      return false;
    }
    if (attempts_ == 0) {
      first_attempt_ = now;
    }
    ++attempts_;
    return true;
  }

  void Fail() noexcept { state_ = PreparationState::Failed; }

 private:
  espnow::MacAddress target_{};
  PreparationState state_{PreparationState::Idle};
  unsigned attempts_{};
  std::optional<protocol::PacketId> pending_packet_id_;
  timing::LocalTime first_attempt_{};
  timing::LocalTime deadline_{};
  timing::Duration latency_{};
};

}  // namespace controller
